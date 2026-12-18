# K1007-006 — Architecture proposal

Component decomposition, data flow, determinism, safety, SDK fit, and testing
strategy for the future deterministic universe generator (implementation is
**not** authorized by this assignment — this document is its design).

**Revision status (2026-12-15):** revised under
`K1007-006-design-revision-assignment.md` (owner decisions REQ-006-R01…R12).
Markers: **[REVISED]** = changed by the owner decisions; **[SUPERSEDED]** =
earlier position retained for history, explicitly replaced. Frame/time/
provenance semantics live in `reference-frame-and-provenance.md`; the
R01–R12 traceability matrix is in `final-report.md` §7.

## 1. Component decomposition

New code lives under `src/generation/` plus one admin tool; nothing in the
server path gains a generation entry point (REQ-006-009: the dedicated server
never auto-regenerates — structurally, it has no way to).

| component | nature | responsibility |
|---|---|---|
| `generation/config.hpp` | pure | versioned config struct (limits, K_min, probability tables, policy switches, E0 convention, tolerances, inclination-band frequencies, companion-generation knobs) + JSON (de)serialization + sha256 of the canonical JSON |
| `generation/rng.hpp` | pure | deterministic RNG wrappers: `splitmix64` mixing + `std::mt19937_64` streams; subseed derivation (§3.2); no global state |
| `generation/orbital_math.hpp` | pure | Kepler III, mu derivations, Hill/mutual-Hill radii, Domingos bound, Roche limit, T_eq/ice line, angle normalization — every formula in generation-rules §5 |
| `generation/eligibility.hpp` | pure | **[REVISED, R08/R09 stage 2]** catalog eligibility rules: host-mass availability or defensible derivation; per-system decision + reason codes + basis hash; deterministic, side-effect free |
| `generation/completion.hpp` | pure | rules R-CMP-* → per-planet `OrbitDraft` (all eight elements + mu + per-element provenance record + full input list); applies only to eligible systems |
| `generation/companion.hpp` | pure | **[REVISED, R07 stage 4]** missing stellar-component generation for multi-star systems: mass-ratio sampling, binary/hierarchical configuration, Holman–Wiegert stability screening; companions before any additional planets/moons/belts |
| `generation/planner.hpp` | pure | rules R-PLN/R-MOON/R-BELT/R-STB-* → `SystemPlan` (ordered list of proposed row writes: bodies, orbits, per-element provenance, field properties, belt membership) + per-system report; takes only (inputs, config, seed) |
| `generation/store.hpp/.cpp` | I/O | generator-owned transactional persistence: run lifecycle, per-system atomic apply, resume queries — reuses the K1007-003 §6.6 locking discipline (bounded deadlock retry ≤ 3), SDK Transaction |
| `generation/run_report.hpp` | I/O | structured JSONL run report (per-system, per-planet states, derivations with inputs + uncertainties, skips, flags, eligibility decisions, companion parameters) — complementary to, not a substitute for, durable DB provenance (R10) |
| `tools/universe_generate.cpp` | admin CLI | preflight → plan → dry-run/preview (default, read-only) → `--apply` (explicit, owner-authorized) → verify; exit codes; never invoked by the server |

Boundary rule: **everything that computes a persisted value is pure** (no
I/O, no clock, no unordered-container iteration, no platform-random). The
store layer only writes what the pure planner produced, byte-identically.

Reuse of existing code: `orbit_rules.hpp` validation (R1–R6) runs on every
plan before writing (fail closed); `game_constants` read path; SDK
`Database`/`DatabaseHost`/`MariaDB` closure (same as
`kepler1007-schema-migrate`). `UniverseStore::apply` is *not* reused for
writes (it lacks provenance/run/field-property paths and `BodyChange` lacks
luminosity/temperature/spectral_class — schema-review §4 row 5); the new
store methods follow its transactional patterns instead.

## 2. Data flow — the seven-stage pipeline (REQ-006-R09)

**[REVISED]** Selection and generation are now explicitly separate stages
(R09), replacing the single planner pass of the original design (conflict
C11). Stage order is a dependency order, not a suggestion:

```
stage 1  raw observational catalog
         pinned snapshot CSV (sha256-pinned) + live DB catalog_observations
         (read-only) + selection manifest
            |
stage 2  eligibility and deterministic selection        [R08]
         eligibility.hpp: host mass directly observed or defensibly derived
         under documented rules; per-system decision + reason codes;
         ineligible systems EXCLUDED from playable selection (records never
         deleted or modified). Replacement candidates for future imports:
         deterministic ranking over the full catalog (§2.1).
            |
stage 3  completion of missing observed-body orbital elements
         completion.hpp: R-CMP-* rules → OrbitDraft per observed planet
         (eligible systems only). Where companion dynamics (stage 4) affect
         an observed body's mu/Kepler-III inputs, stage 3 uses a PROVISIONAL
         inference (primary-mass approximation, flagged) and stage 6 re-
         validates/finalizes — the ordering avoids circular assumptions
         (R09 dependency rule).
            |
stage 4  missing companion-star generation and validation [R07]
         companion.hpp: for sy_snum >= 2 systems lacking secondary records,
         deterministic plausible components (mass ratio, separation,
         eccentricity draws) constrained by the observed primary, known
         planets, and stellar-evolution consistency; barycenter hierarchy;
         Holman–Wiegert stability screening of observed/generated planet
         orbits against the new binary. NO defensible stable configuration
         ⇒ flag/skip that system's generation (never falsify observations).
         Companions exist before stage 5 bodies.
            |
stage 5  additional planet/moon/belt/asteroid generation
         planner.hpp: R-PLN/R-MOON/R-BELT/R-STB-*; caps 15/20-per-planet/
         10/50 (R06); zero counts valid (R05); Approach B individual
         asteroid orbits (R04); moons/belts/asteroids anchored to the
         stage-4 hierarchy where one exists.
            |
stage 6  preview/validation (read-only)                  [R11]
         orbit_rules R1–R6 on every proposed orbit; Keplerian consistency,
         barycentric hierarchy, Hill/spacing/Roche checks, frame-transform
         checks, observed-data immutability audit; run report + preview
         artifact: proposed changes, exclusions, warnings, scientific
         assumptions. Dry-run is the DEFAULT and writes nothing.
            |
stage 7  separately owner-authorized persistence         [R09/R11]
         --apply only with explicit owner authorization: store layer,
         per-system transaction, run lifecycle, resume; Unknown ⇒ halt.
```

Observed, hybrid, and fully generated systems all flow through the same
stages under one contract: stage 1–2 are pure observation processing; stage
3 applies only where observations exist; stages 4–5 apply only where
generation is configured/needed; every persisted value carries its
per-property provenance class (§5, R10).

**Scalability (R09, architectural only).** Stages 2–6 are pure functions of
per-system inputs with no cross-system state except the eligibility table
append; systems are independent, so the pipeline parallelizes by system and
scales to large catalogs by construction (no shared mutable state, per-system
transactions, resumable runs). No benchmark is promised and no premature
optimization is designed here — that is a future-assignment measurement.

Inputs are identity-pinned before planning: snapshot sha256 (must equal the
K1007-004 recorded value), manifest sha256, canonical-config sha256, and a
digest of the `game_constants` rows used. All four + seed + algorithm
version are stored in `generation_runs.parameters` (json_valid CHECK) — the
DB itself records what produced what.

### 2.1 Replacement-candidate selection (R08, future catalogs)

The current 101-system snapshot is a baseline, not a permanent ceiling. For
a future catalog import, replacement candidates for excluded/missing slots
are chosen deterministically: rank eligible systems by a documented ordering
(completeness of observed orbital elements, then sy_pnum, then hostname
lexicographic — all fields already in the catalog), take the top N not
already selected; the ranking inputs and order are recorded in the run
report. No NASA re-acquisition occurs in this design.

## 3. Determinism architecture (REQ-006-009)

Contract: **same source data + config + algorithm version + seed ⇒ identical
persisted results.**

### 3.1 Input identity

The six inputs above are hashed into `generation_runs.parameters`. Any
change (new snapshot, tuned config, new seed, bumped algorithm version) is a
different run by construction — the `UNIQUE(generator_key, generator_version,
seed)` anchor plus the parameters hash make collisions impossible to confuse.

### 3.2 Randomness

- Engine: `std::mt19937_64` — fully specified by the C++ standard (period,
  seeding, output), no platform dependence in the engine itself.
- Mixing: `splitmix64` (fixed, published algorithm) for domain separation.
- Subseed derivation (no global RNG state):
  `subseed(system) = splitmix64(seed ^ splitmix64(FNV-1a("k1007-gen-v1|" +
  generator_key + "|" + version + "|" + system_identity)))`, and per-body
  `subseed(body) = splitmix64(subseed(system) ^ body_index)`.
  Every draw names its (stream, key) — generation-rules references
  "seeded stream" precisely.
- Iteration order: all collection walks are over sorted vectors (by
  system_id, body index, k) — no `unordered_map` iteration anywhere in the
  pure core.

### 3.3 Floating-point policy

- IEEE-754 `+ − × ÷` and `std::sqrt` are correctly rounded ⇒ bit-identical
  across platforms for the same operations.
- `pow/cbrt/sin/cos/log/exp` are **not** guaranteed bit-identical across
  libm implementations. Rule: persisted values may use them only where a
  physical formula requires (e.g., Kepler-III cube roots), and the
  **determinism contract is then: bit-identical on the same platform +
  toolchain + constants digest; semantically identical (within 1 ulp of the
  documented tolerance) cross-platform.** This is recorded in the run
  parameters and the final report — it is a documented limitation, not a
  hidden one. (Alternative considered: restrict the pure core to
  +−×÷/sqrt only by precomputing cube roots via Newton iteration on sqrt —
  rejected as unnecessary complexity for a same-platform-first game; the
  owner may revisit.)
- No wall-clock, no environment, no ASLR-dependent values enter any
  persisted computation; run timestamps live only in the report file and DB
  audit columns, never in computed values.

### 3.4 Algorithm versioning

`algorithm_version` is a code constant (semver string) bumped by any change
to a rule's output-affecting behavior. The run triple
`(generator_key='universe-populate', generator_version, seed)` plus the
config hash fully partitions the output space.

## 4. Asteroid belt approaches — comparison and recommendation (REQ-006-008)

| | **A: reference orbit + fixed offsets** | **B: individually propagated orbits** | **C: mining locations over broader debris** |
|---|---|---|---|
| Persistence | belt body + `orbits` row + `asteroid_field_properties` — **all today's schema** | each asteroid = `celestial_bodies` + `orbits` row; needs `asteroid` body_types seed (**DML**) + R1/limits code change | new mining-location concept — **DDL** (no table exists) |
| Asteroid representation | deterministic pure function of (belt orbit, seed, k); identity = (belt_id, k); individually addressable at runtime, not individually persisted | each asteroid a real persisted body with its own orbit | debris population procedural; mining locations persistent |
| Determinism | exact (pure function; same inputs ⇒ same offsets) | exact (seeded per-asteroid draws) | debris layer heaviest to pin down |
| DB cost (101 systems, ≤10 belts, ≤50 asteroids) | ≤ 1010 belt rows + ≤ 1010 field-property rows | up to ~50,500 extra bodies + orbits rows | belt rows + new table |
| K1007-007 simulation cost | belt = 1 Kepler orbit; asteroids analytic | 50× orbit propagation per belt | debris mostly non-simulated |
| Physics fidelity | offsets do not diverge/interact (no resonant spreading, no collisions) | true per-asteroid evolution possible (Kozai, resonant structure) | debris unphysical by design |
| Mining gameplay | designations over stable enumeration (C-lite) — no schema change | direct | native |
| Upgrade path | → B (promote offsets as initial conditions); → C (designate indices) | → C (add table) | — |

**~~Recommendation: Approach A~~ [SUPERSEDED 2026-12-15 by REQ-006-R04].**
The original rationale — that A was "the only approach that persists belts
with zero schema and zero rule-code change — the strongest REQ-006-010
compatibility" — was sound engineering for the *original* constraint set,
but the owner has chosen **Approach B** (conflict C01). The comparison table
above is retained as history; the verdict column below is the revised one.

**Decision: Approach B** (owner REQ-006-R04): each asteroid is a persistent
`celestial_bodies` row with its own `orbits` row; each belt is a persistent,
identifiable, warpable site with a defined reference orbit. Caps: 0–10 belts
per system, 0–50 asteroids per belt (R06). Mining, depletion, respawn, warp,
and propagation remain unimplemented (future assignments).

Concrete Approach B schema mapping (demonstrated, not assumed — the original
"zero schema change" framing is retracted, conflict C06):

| need | current schema | verdict | change |
|---|---|---|---|
| asteroid bodies | `celestial_bodies` is generic; `body_types` has **no `asteroid` row** (FK `fk_bodies_type` blocks insert) | **DML** | seed `INSERT INTO body_types ... ('asteroid', ...)` — new owner-gated seed migration (schema-review §6.1) |
| asteroid orbits | `orbits` generic; UNIQUE(body_id) fine | **OK** | none |
| parent/body relationships | `orbit_rules.hpp` R1 matrix has **no `asteroid` row**; asteroids orbit star or system barycenter (not the belt body — the belt is a membership site, not a dynamical parent; making the belt the parent would conflate membership with dynamics and break mu semantics, OQ-1c rejected) | **CODE** | extend R1: `asteroid → star / barycenter`; limits config-driven (R06) |
| belt membership (unambiguous as objects move) | no link table exists; designation conventions (`… belt-2/ast-07`) are parseable but fragile | **DDL proposed** | `belt_members` table (schema-review §6.2; OQ-1a) — owner approval required; until then the preview/report carries membership and the design states the interim convention |
| asteroid counts ≤ 50/belt | no schema constraint | **CODE** | planner enforces; `orbit_rules` limit check extended |

Proposed migrations/seed changes are listed exactly in `schema-review.md`
§6 for future approval; **nothing is executed by this assignment**.

## 5. Provenance, uncertainty, persistence mapping (REQ-006-004; **[REVISED]** by R10)

**[REVISED]** The original mapping treated the run-report file as the full
provenance record (D6). R10 forbids ephemeral logs as the sole durable
record: the durable, queryable per-property model is now part of the design
(`reference-frame-and-provenance.md` §4; proposed DDL in `schema-review.md`
§6.3, owner-gated — OQ-2). The run report is retained as the full-input
complement, never the only record.

| content | DB persistence | provenance record | uncertainty |
|---|---|---|---|
| observed values | `catalog_observations` (untouched) | `body_provenance origin='catalog'` (existing) | `uncertainty_double` / `uncertainty_kind` (existing) |
| completed orbit (mixed inputs) | `orbits` row | **[REVISED]** per-element classes observed/derived/estimated/generated via the proposed `orbit_element_provenance` table (schema-review §6.3); interim (pre-migration): `orbit_provenance` per R-CMP-PROV + `derived_from_observation_id` dominant link + run report. Mixed-source rows are never labeled wholly observed (R10) | input uncertainties preserved in observations; per-element derived uncertainty: proposed column in §6.3 (interim: run report only — documented limitation) |
| derived element (a, P, mu, M0) | inside the orbit row | **[REVISED]** element-level row: class `derived`, formula ID, source observations, reference frame where applicable | from the input observations' uncertainty columns |
| generated body (planet/moon/companion/asteroid) | `celestial_bodies` (quality `'generated'`) + `orbits` (`orbit_provenance='generated'`) | `body_provenance origin='generated'` + `generation_run_id` + `body_seed` (UNIQUE anchor); element-level classes `generated` under the proposed model | n/a (generated); generation metadata = config hash + seed + algorithm version in run parameters |
| generated belt + asteroids (Approach B) | belt body + orbit + `asteroid_field_properties`; each asteroid = body + orbit + membership row (§4) | same generated shape; membership unambiguous via `belt_members` (proposed) | n/a |
| eligibility exclusions | **[NEW, R08]** proposed `catalog_eligibility` table (schema-review §6.4): decision, reason codes, basis hash — queryable, not report-only | exclusion reason + provenance recorded | n/a |
| run as a whole | `generation_runs` (triple UNIQUE, parameters JSON, status lifecycle) | run report file (JSONL, owner-chosen location) — complementary only (R10) | — |

`body_provenance.notes` (VARCHAR 255) carries a short deterministic note per
body (policy IDs used, e.g., `"R-CMP-A2;R-CMP-MU1;R08-eligible"`); the report
file carries the full record. The DB never stores what cannot be reconstructed
from (inputs, config, seed) — everything in the DB is either observed,
derived-with-recorded-inputs, or reproducible.

## 6. Generator workflow and safety (REQ-006-009, REQ-006-011)

### 6.1 Workflow (admin CLI `kepler1007-universe-generate`) — aligned to the §2 pipeline

1. **Preflight (read-only):** schema_migrations = 3; live counts vs expected
   (101/316/7679/0/0/0); snapshot sha256 match; config validates; game
   constants present; DB reachable with DML privileges. Any mismatch ⇒ abort,
   no writes.
2. **Eligibility + plan (pure, stages 2–5):** build the eligibility table
   in memory; build all `SystemPlan`s; run `orbit_rules` R1–R6 validation on
   every proposed orbit; compute the run report model.
3. **Preview / dry-run (default mode):** write **nothing**; emit the preview
   artifact (per-system/per-planet states, proposed rows summary, checksums
   of the plan, **exclusions with reason codes, warnings, and scientific
   assumptions** — R11) plus the JSONL run report, for owner review.
   Dry-run is always safe and repeatable; the tool refuses to persist
   without an explicit owner-authorized `--apply`.
4. **Apply (`--apply`, explicit, owner-authorized — R09 stage 7 / R11):**
   create the `generation_runs` row (status `running`); then **per-system
   transaction**: insert bodies + orbits + body_provenance (+ proposed
   provenance/membership/eligibility rows when their migrations are
   approved) + field properties; commit; mark system done in the report.
   Systems are independent — one system's failure rolls back only that
   system (all-or-nothing per system ⇒ **no partial data, ever**).
5. **Verify:** read-back counts, provenance-shape checks (`ck_prov_*` are
   DB-enforced anyway), orbit count == completed-planet count + generated
   bodies; finalize run status `completed` (immutable thereafter, K1007-003
   §5.10) or `failed`/`abandoned`.

### 6.2 Transaction and failure semantics (SDK contract)

- SDK transactions are **single-level** with `CommitOutcome::Unknown` ⇒ the
  outcome is not retryable automatically (recipe: inspect-then-decide).
  Generator policy on Unknown: **halt the run** (status stays `running`),
  emit the report of exactly which system was in flight, require operator
  inspection (a resume re-checks per-system presence via
  `body_provenance.generation_run_id`).
- Deadlock handling: bounded retry ≤ 3 with the same locking discipline as
  K1007-003 §6.6 (deterministic backoff from the seeded stream is *not*
  used — retries use a fixed schedule; retry state never affects computed
  values).
- **Resume:** a run in `failed`/`abandoned`/`running`-halted state may be
  resumed with the same (key, version, seed): systems whose bodies already
  exist under this `run_id` are skipped (SELECT on
  `body_provenance WHERE generation_run_id = ?`); the remaining systems
  produce byte-identical rows because the pure planner is a function of
  (inputs, config, seed). A `completed` run refuses re-execution
  (immutability).
- **Idempotency anchors:** `uq_generation_run_triple` (no duplicate runs),
  `uq_prov_run_seed` (no duplicate generated bodies), completed-run
  immutability. Double-apply fails closed at the DB level, not just in code.

### 6.3 Safety boundaries

- Admin-only: the tool is a separate executable; the server binary contains
  no generation code path; `universe_loader` is untouched (K1007-005
  behavior preserved).
- No auto-generation at startup — structurally impossible (no entry point),
  verified by a test asserting the server startup path issues no INSERTs
  (existing K1007-005 test infrastructure extended).
- Dry-run is the default; `--apply` requires the explicit flag; the tool
  refuses `--apply` without a preflight PASS.
- All DB activity uses the app credential path (DML-only user) — DDL is
  never part of this tool.

## 7. SDK fit

Components: `Database`, `DatabaseHost`, `MariaDB` (documented closure; same
as existing tools). Transaction API per `hisha/database/Database.hpp` +
transactions recipe (verified in preflight R-006-00b). No new dependencies;
no SDK changes; no FetchContent/add_subdirectory of HishaFramework.

## 8. Testing strategy (for the future implementation assignment)

Following AGENTS.md conventions: CMake ≥ 3.20, C++20,
`CMAKE_CXX_EXTENSIONS OFF`, CTest with explicit timeouts, Debug **and**
Release, no `assert` for Release checks, negative CMake configuration check
(package discovery deliberately disabled ⇒ configure fails).

1. **Pure-core unit tests (no DB):** golden vectors for every formula
   (Kepler III round-trips, Hill radii, Domingos bound vs known values,
   Roche, T_eq solar self-consistency ≈ 2.7 AU, BJD↔`epoch_game_us`
   conversion round-trip); **eligibility rules** (the 2 known mass-less
   hosts ⇒ excluded with the right reason codes; a Teff-only host stays
   excluded — no implicit Teff→mass promotion); completion rules against
   the real 215-planet input set (expected: 213 completed, 2 excluded by
   eligibility, 0 uncompleted); **companion generation** determinism and
   Holman–Wiegert screening bounds; determinism double-run ⇒ byte-identical
   plans; CHECK-range invariants (R-STB-04) fuzzed over config space.
2. **Planner tests:** per-system plans for representative systems (1-planet,
   6-planet, multi-star with generated companions incl. one hierarchical
   triple, mass-less hosts excluded); limit enforcement (15/20-per-planet/
   10/50) and over-cap observed behavior; observed-never-deleted invariant;
   zero-planet/zero-moon/zero-belt validity; **Approach B** membership
   unambiguity (each asteroid maps to exactly one belt); frame-tag tests
   (observed sky-frame i preserved verbatim incl. the 6 values > 90°;
   generated system-plane draws within configured bands).
3. **Integration tests (test DB, `build/test-db` pattern):** apply one
   system ⇒ rows + provenance shapes correct; resume after injected
   mid-system failure ⇒ no partial rows (fault-injection hook with
   deterministic termination and bounded invocation count per AGENTS.md
   §8); double-apply refused; completed-run immutability enforced.
4. **CLI tests:** dry-run writes nothing (DB count unchanged); `--apply`
   without preflight refused; exit codes.
5. **Live dry-run (opt-in, read-only):** against `kepler1007` — plan +
   report only, DB counts unchanged before/after (evidence file).
6. **Live apply:** owner-gated, separate assignment phase (roadmap G4).
