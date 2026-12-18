# K1007-007 — Contracts (Phase 1 design, before implementation)

Pure C++20 contracts for the K1007-007 slice: catalog eligibility/selection
(stages 1–2) and observed-orbit completion drafts (stage 3) with durable-
ready per-property provenance. No I/O in the computation core; no database,
no migrations, no persistence (assignment §1). Every contract below maps to
the binding K1007-006 design (generation-rules R-ELIG-*/R-CMP-*,
reference-frame-and-provenance §1–§4, schema-review §6.3/§6.4 proposed DDL).

## 1. Module layout (all pure, under `src/generation/`)

| file | nature | content |
|---|---|---|
| `config.hpp` | pure | `GenerationConfig` (versioned): algorithm version, epoch anchor E0, canonical ω=0 flag value, inclination-band policy, mu cross-check tolerance, Tperi quality fraction, mass plausibility bounds; `config_identity()` sha256 of the canonical config text |
| `rng.hpp` | pure | `splitmix64`, FNV-1a, subseed derivation per architecture-proposal §3.2; `draw_uniform_u64`; no global state |
| `orbital_math.hpp` | pure | Kepler III both directions, mu from (a,P), mu from parent mass, `frac`, angle normalization, BJD↔`epoch_game_us` conversion |
| `observations.hpp/.cpp` | pure adapter | normalized DTO over the K1007-004 snapshot/observation schema (reuses the tested `catalog` strict parse/normalize path) |
| `eligibility.hpp/.cpp` | pure | eligibility evaluation + deterministic selection stage |
| `completion.hpp/.cpp` | pure | R-CMP-* completion → `OrbitDraft` with per-element provenance |
| `canonical.hpp/.cpp` | pure | deterministic canonical text serialization of decisions/drafts (determinism contract, REQ-007-006) |

Production executables are **not** added (the admin CLI is a later phase,
roadmap G3); the new sources are compiled into the dedicated test targets
only, so `src/CMakeLists.txt`, the server, and the importer are untouched.

## 2. Input contract (REQ-007-002)

### 2.1 Value states

Every catalog-derived field is an `ObservedValue`:

```
state: Missing | Malformed | Observed      (input side)
       + Derived | Estimated | Generated    (computed side, in drafts)
```

- `Missing` — source cell empty (`value_status = 'not_reported'` from the
  K1007-004 normalization). **Never** interpreted as zero.
- `Malformed` — non-empty but rejected by the K1007-004 strict parser
  (out-of-bounds/malformed; property-level rejection). The original cell is
  preserved in the rejection record; the value is not used and not zeroed.
- `Observed` — reported NASA value, preserved verbatim with its **unit
  literal** (`solar_mass`, `day`, `AU`, `BJD`, `deg`, `earth_mass`, …),
  **uncertainty** (D-ERRSIGN σ, err1) where present, and **source key**
  (`hostname`/`pl_name` + `property_key` — the future FK target shape of
  `catalog_observations`).
- Derived/Estimated/Generated appear only on computed outputs (drafts),
  never on inputs. Estimated is defined by the four-way contract but is
  **never emitted by the current rules** (the superseded MU3 placeholder is
  prohibited; the enum value exists for future documented uses).

### 2.2 Adapter

`build_generation_inputs(snapshot, selection, unit_constants)` runs the
existing, tested pipeline (strict CSV/snapshot contract → deterministic
selection → strict normalization with bounds table) and maps the resulting
`ObservationRecord`s into:

- `HostInputs { hostname; ObservedValue st_mass; }`
- `PlanetInputs { pl_name; ObservedValue pl_orbper, pl_orbsmax,
  pl_orbeccen, pl_orbtper, pl_orbincl, pl_bmasse; }` (units: day, AU,
  —, BJD, deg, earth_mass)

The adapter is a mapping layer only; parsing policy stays with K1007-004
(`normalize.cpp` bounds table). Identity failures (duplicate `pl_name`,
non-ASCII identity) fail closed through the existing normalization path and
are surfaced as explicit adapter errors, never silently dropped.

### 2.3 Unit checks

Completion validates that each observed value carries its expected unit
literal before use; a unit mismatch is a **flagged rejection** (reason
`unexpected_unit`), never a silent reinterpretation (REQ-007-007).

## 3. Eligibility and selection contract (REQ-007-001)

### 3.1 Decision record (shape-compatible with the future
### `catalog_eligibility` table, schema-review §6.4)

```
EligibilityRecord {
  hostname            // system identity (future system_id binding point)
  decision            // Eligible | Excluded
  reason_code         // stable string, §3.3
  reason_detail       // human-readable, deterministic
  basis_keys          // ordered observation keys evaluated (canonical)
  basis_hash          // sha256 of the canonical basis text (CHAR(64) shape)
  policy_version      // versioned eligibility policy string
}
```

### 3.2 Rules (R-ELIG-01, conservative, documented)

A system is **eligible** iff its host-star mass is **directly observed**:
`st_mass` state `Observed`, finite, `> 0`, and inside the documented
plausibility window `[kMinPlausibleSolarMass, kMaxPlausibleSolarMass]`
(default `0.008 … 300` M☉ — conservative bounds spanning substellar →
early supergiant masses; a config constant, not a hardcoded magic number).

No derivation rule is currently documented in the approved design: the
Teff-based mass relation is a heuristic and is **not promoted** (R-ELIG-01;
OD-8/OQ-6 — promoting it would reintroduce the rejected placeholder). Any
future documented derivation rule extends the evaluator as an explicit,
versioned branch — it is **not** invented here. There is **no** 1 M☉
substitution anywhere (grep-enforced in tests).

### 3.3 Stable reason codes

| code | meaning |
|---|---|
| `host_mass_observed` | eligible: observed mass within plausibility window |
| `host_mass_unavailable` | excluded: st_mass Missing (not reported) |
| `host_mass_malformed` | excluded: st_mass rejected by strict parsing |
| `host_mass_out_of_range` | excluded: observed mass outside plausibility window |
| `host_mass_invalid` | excluded: observed mass non-finite or ≤ 0 |
| `duplicate_hostname` | excluded from selection: identity appears twice (never deleted) |
| `missing_hostname` | excluded from selection: empty identity |

Exclusion **never** deletes or modifies records (R-ELIG-02); the decision
record is the durable-ready output.

### 3.4 Selection stage

`select_eligible_systems(host_inputs, policy, seed)` →
`SelectionStageResult { decisions (canonical order), eligible (ordered
hostname list), planet_inputs }`:

- canonical order = hostname byte-ascending (stable sort; ties impossible —
  identities are unique after duplicate rejection);
- duplicates and missing identities produce explicit records (§3.3), the
  rest of the catalog continues;
- the function is parameterized by the input set — **no 101 constant**
  (future catalogs supported, R-ELIG-04);
- deterministic given (canonical inputs, policy version, seed): identical
  bytes on re-run and under input reordering (canonicalization sorts before
  evaluation; no unordered-container iteration in any output path).

## 4. Orbit draft contract (REQ-007-003/004/005)

### 4.1 `OrbitDraft`

One per eligible observed planet, state ∈ {`Completed`, `Uncompleted`,
`Blocked`}:

```
OrbitDraft {
  planet, system                 // identity
  state; reason                  // Uncompleted/Blocked carry reason codes
  // element values (SI/game units, canonical ranges enforced):
  semi_major_axis_m; eccentricity; inclination_deg;
  lon_asc_node_deg; arg_periapsis_deg; mean_anomaly_at_epoch_deg;
  epoch_game_us;                 // 0 by convention (R-CMP-EP1)
  mu_m3_s2; mu_source;           // derived_from_relative_orbit |
                                 // derived_from_parent_mass
  dominant_observation_key;      // R-CMP-REC first-present fixed order
  elements[8];                   // per-element provenance, one per element
  flags;                         // cross-check mismatch, low-quality Tperi,
                                 // normalized-value activations
  run_context;                   // algorithm version + config identity +
                                 // seed + subseed used (REQ-007-005)
}
```

`ElementProvenance` mirrors the proposed `orbit_element_provenance` DDL
(schema-review §6.3) exactly in shape: `element_key` (one of the eight
`orbits` element column names), `provenance_class` ∈ {observed, derived,
estimated, generated}, `source_observation_key` (required when observed),
`formula_id` (required when derived), `reference_frame` ∈ {sky,
system_plane, unspecified-completion, n/a}, `assumption_note`, optional
`uncertainty` + `uncertainty_kind`. Shape CHECKs (observed ⇒ source;
derived ⇒ formula; generated ⇒ neither) are enforced in the constructor
path — an invalid provenance record is a fail-closed bug, not silent data.

### 4.2 Rule mapping (generation-rules §2)

| element | observed path | gap path | generated path |
|---|---|---|---|
| a | `pl_orbsmax` verbatim (observed, AU→m) | R-CMP-A2: Kepler III from P + host mass (derived; formula `R-CMP-A2`) | — (R-CMP-A3 fail closed: `no_scale_element`) |
| P (not stored; used for mu/M0) | `pl_orbper` verbatim | R-CMP-P1: from a + host mass (derived, recorded) | — (R-CMP-P3 fail closed) |
| e | `pl_orbeccen` verbatim incl. reported 0 (observed) | R-CMP-E1: e=0 **generated** assumption + canonical ω=0 | — |
| i | `pl_orbincl` verbatim, frame **sky** (incl. 89.94°, incl. >90°) | R-CMP-I1: seeded band draw, frame **system_plane** | — |
| Ω | — (0/215 observed) | R-CMP-OM1: seeded uniform[0,360), frame `unspecified-completion`, class generated | — |
| ω | — | R-CMP-W1: seeded uniform, or canonical 0 when e is the generated assumption | — |
| M0 | — | R-CMP-M0-1: derived from Tperi under the §3 convention (formula `R-CMP-M0-1`); low-quality Tperi (σ > fraction·P) flagged | R-CMP-M0-2: seeded uniform, class generated |
| epoch | — | R-CMP-EP1: `epoch_game_us = 0` (convention; frame/time record) | — |
| mu | — | R-CMP-MU1 (a,P both observed): `4π²a³/P²`, `derived_from_relative_orbit`; cross-check vs G(M★+M_pl), mismatch > tolerance ⇒ **flag**, never modify | R-CMP-MU2 (host mass): `G·(M★+M_pl)`, `derived_from_parent_mass`; M_pl = reported M·sin i as-is (never inflated) |

Planet state bookkeeping (§2.5): `Completed` (full draft), `Uncompleted`
(fail-closed: no scale element), `Blocked` (unexpected data condition —
e.g., validation failure of the assembled draft), `Excluded` (system-level,
from the eligibility stage; the planet list carries the system decision).

### 4.3 Frames and time (reference-frame-and-provenance §1–§3)

- Observed `pl_orbincl` is a **sky-frame** observable, stored verbatim with
  frame `sky`; never reinterpreted as system-plane. The 6 snapshot values
  > 90° are preserved as reported.
- Generated inclinations use the **system_plane** frame with the config band
  policy (default: 90% within 0–5° of the plane; configurable remainder
  spread over moderate 5–40°, polar ~90°, retrograde > 90°; zero in any
  band valid — R02/R05). Observed sky-frame values take no part in the
  distribution.
- Ω/ω for observed-completion rows: frame `unspecified-completion` (not an
  observation of a sky-frame node); ascending-node convention per Murray &
  Dermott 1999.
- Circular convention: when e is the **generated** e=0 assumption, ω = 0
  canonical (config constant), note recorded; phase carried by Ω + M0.
  An **observed** reported e=0 keeps its ω as an unconstrained generated
  element (not forced).
- Time: `epoch_game_us = (t_BJD − E0) · 86 400 · 10⁶`, game time zero ⟺
  `t_BJD = E0` (config, default 2450000.0 BJD, owner-tunable — OQ-4).
  BJD treated as a plain day offset (documented assumption; timescale
  subtleties are a future assignment's problem). All drafts use
  `epoch_game_us = 0`. M0 derivation requires: Tperi `Observed` + finite +
  P available (observed or derived, recorded) + the §3 convention accepted;
  otherwise generated (period alone never sets phase).

### 4.4 Determinism and randomness (REQ-007-006)

- Engine per architecture-proposal §3.2: `std::mt19937_64` seeded by
  `subseed(system) = splitmix64(seed ^ splitmix64(FNV-1a(
  "k1007-gen-v1|" + generator_key + "|" + version + "|" + identity)))`;
  `subseed(body) = splitmix64(subseed(system) ^ body_index)`. Uniform draws
  convert the 64-bit output as `u = (x >> 11) · 2⁻⁵³` (fully specified,
  independent of distribution-implementation details).
- Every draw names its (stream, key) in the provenance/flags.
- No global RNG, no wall clock, no locale-sensitive formatting (canonical
  text uses `std::format` shortest-round-trip doubles), no unordered-
  container iteration in any persisted-output ordering, no hidden I/O.
- FP policy (architecture-proposal §3.3): `pow/cbrt` used only where the
  physical formula requires (Kepler III cube roots); determinism contract =
  bit-identical on the same platform/toolchain, semantically identical
  cross-platform. Recorded limitation, not hidden.
- Failure behavior: an invalid assembled draft ⇒ `Blocked` with reason; a
  normalization activation (R-STB-04 guard) is recorded in flags.

### 4.5 Canonical serialization

`canonical_text(eligibility | draft)` produces deterministic line-oriented
text (fixed field order, `std::format` doubles, escaped identity fields).
Byte-equivalence of canonical text across runs/reorderings is the testable
determinism contract (REQ-007-006) and the future store layer's write
contract.

## 5. Validation (REQ-007-007)

- Numeric finiteness and physical ranges on every input use and every
  assembled element; final drafts re-validated with the existing
  `orbit_rules::validate_orbit_elements` (R6 ranges) — reuse, not
  reimplementation.
- Conflicting NASA values (e.g., MU1 vs G(M★+M_pl) beyond tolerance):
  **flagged** in `flags`, values preserved (preservation outranks
  consistency; never overwritten to pass validation).
- Uncompletable ⇒ `Uncompleted`/`Blocked` with reason codes; no fabricated
  scale/mu/phase.
- Analytic screening statement: this slice performs **no** stability
  screening claims; where K_min-type criteria appear in future phases they
  remain necessary-condition filters, not N-body stability proofs
  (R-STB-06). Recorded here so consumers cannot over-read the drafts.

## 6. Mapping to K1007-006 design + deviations

| K1007-006 element | K1007-007 implementation | deviation |
|---|---|---|
| stage 2 eligibility (R-ELIG-01…04) | `eligibility.*` + `catalog_eligibility`-shaped records | none; derivation branch absent (documented in design too) |
| stage 3 completion (R-CMP-*) | `completion.*` → OrbitDraft | none; companion-dependent provisional path (R09 stage 4/6) not applicable — no companions in this slice |
| stage 4 companions, stage 5 bodies, stage 6/7 | **not implemented** (out of authorized scope) | by assignment §1 |
| proposed `orbit_element_provenance` DDL | in-memory `ElementProvenance` shape-identical | tables deliberately **not** created (assignment §1) |
| proposed `catalog_eligibility` DDL | in-memory `EligibilityRecord` shape-identical | same |
| `orbit_provenance` row ENUM (R-CMP-PROV) | coarse summary computed in draft (`catalog_derived`/`generated` resolution per R-CMP-PROV) for future store use | interim; per-element records are the durable-ready model |
| config v1 JSON + sha256 | `GenerationConfig` struct + `config_identity()` sha256 of canonical text | JSON (de)serialization deferred to the CLI phase (G3); identity hash present now |
| run report JSONL | out of scope (stage 6/7) | by assignment |

No material design decision is unresolved: every rule implemented here is
the owner-approved K1007-006 revised rule; the slice boundaries follow
implementation-roadmap G5. **No STOP required for Phase 1.**

## 7. Test architecture

- `tests/test_generation.cpp` → target `kepler_validation_generation`
  (always registered; no DB, no network, no environment): all unit cases
  of register R001–R022 incl. golden vectors (Kepler III round-trip,
  Earth–Sun mu, BJD↔epoch round-trip), eligibility cases, completion
  provenance/frame/phase cases, determinism (double-run + shuffled inputs),
  fail-closed cases. Compiles the pure `src/generation/` sources plus the
  reused `src/catalog/` parser/selection/normalize sources (same pattern as
  `kepler_validation_catalog`).
- `tests/test_snapshot_generation.cpp` → target
  `kepler_snapshot_generation_acceptance`, registered via a CMake script
  that decompresses the **committed** artifact
  `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` into the
  build tree (Git-ignored), verifies the uncompressed sha256 pin, then runs
  the binary: full pipeline over the real pinned snapshot → eligibility
  decisions (expect 99 eligible / 2 excluded with the 2 known hosts),
  completion drafts (expect 213 Completed / 0 Uncompleted / 0 Blocked),
  every draft passes R6 validation, mixed-provenance invariants, and
  double-run byte-identical canonical output. Offline, read-only, distinct
  evidence class from fixture tests and from any live-DB evidence (none is
  produced by this assignment).
- Both targets: explicit CTest timeouts; no `assert` for checks (all
  checks are explicit result inspections, Release-active).