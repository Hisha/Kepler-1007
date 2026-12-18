# K1007-006 — Implementation roadmap (REQ-006-012)

Phased plan for the future implementation assignment. **No phase is
authorized by K1007-006** — this roadmap is the proposal the owner approves
(or amends) before any implementation assignment is created. Conventions
follow `AGENTS.md` throughout: CMake ≥ 3.20, C++20,
`CMAKE_CXX_EXTENSIONS OFF`, CTest with explicit timeouts, Debug and Release,
negative CMake configuration check, no `assert` for Release checks, test
safety per AGENTS.md §8 (timeouts, bounded fault injection, no orphaned
processes), owner approval gates.

**Revision status (2026-12-15):** revised under the design-revision
assignment (REQ-006-R01…R12): G0 now records the resolved owner decisions;
the pipeline stages (architecture-proposal §2) map onto the gates; the
proposed migrations (schema-review §6) get an explicit owner-approval gate;
G5 names K1007-007's initial implementable slice without implementing it.

## G0 — Owner review of the revised design; config + migration freeze

- ~~Resolve OD-1 … OD-8~~ **Done 2026-12-15:** the owner supplied
  REQ-006-R01…R08 (progress register Part II §6) plus cross-cutting
  R09–R12. Residual owner questions are OQ-1…OQ-6 (progress Part II §8) —
  the implementation assignment starts only after these are answered or
  explicitly deferred by the owner.
- Freeze generation config v1 schema: all knobs in generation-rules §5.2
  (incl. inclination bands, companion draw bounds, E0, canonical ω=0)
  become config fields with the documented defaults.
- **Migration gate (new):** the proposed DML seed (schema-review §6.1) and
  DDL additions (§6.2–§6.4) require separate owner approval before any
  implementation phase may rely on them; DDL is a distinct owner-gated
  operation from DML (app user stays DML-only). Until approved, the design
  documents the interim behavior (run report + row ENUM; preview-only
  membership/eligibility).
- Gate: **owner approval** of the revised design + config v1 + any approved
  migrations. No code before this.

## G1 — Pure core (no DB)

- `src/generation/{config,rng,orbital_math,eligibility,completion,companion,planner}.hpp`
  per architecture-proposal §1 (stages 2–5 as pure functions), plus unit
  tests (testing strategy §8 items 1–2: eligibility rules incl. the 2 known
  mass-less hosts, companion determinism + screening bounds, BJD↔epoch
  conversion, inclination bands, caps 15/20/10/50).
- Input adapter reading the pinned snapshot cache + selection manifest +
  live-DB read models (read-only queries), identity-pinned (sha256 checks).
- Verification: CTest Debug + Release green; golden vectors; determinism
  double-run test; CHECK-range fuzz.
- Gate: code review + test evidence; no DB writes exist yet.

## G2 — Persistence layer (test DB)

- `generation/store.{hpp,cpp}`: run lifecycle + per-system atomic apply +
  resume queries (SDK Transaction; Unknown ⇒ halt; bounded deadlock retry;
  schema-review §4.2 code-change list), extended with writes for the
  approved new tables (belt_members / orbit_element_provenance /
  catalog_eligibility — only those the G0 gate approved).
- `generation/run_report.{hpp,cpp}`: JSONL report (complementary, not
  sole, provenance — R10).
- Integration tests on the test database (testing strategy §8 items 3, 6
  negative paths): mid-system fault injection ⇒ no partial rows; resume ⇒
  byte-identical completion; double-apply refused; completed-run immutable.
- Gate: owner approval before any live-database use.

## G3 — Admin CLI + live preview (dry-run)

- `tools/universe_generate.cpp` (preflight → eligibility + plan → preview
  default → `--apply`); CLI tests (testing strategy §8 item 4).
- **Live preview** against `kepler1007` (opt-in, read-only): preview
  artifact (proposed changes, exclusions with reason codes, warnings,
  scientific assumptions — R11) + run report produced; DB counts verified
  unchanged before/after; evidence recorded.
- Owner reviews the preview (per-system plans, the 2 eligibility exclusions,
  the 15 companion configurations, flags) before G4.
- Gate: **owner approval of the preview artifact.**

## G4 — Live apply + verification (owner-authorized persistence — R09 stage 7)

- `--apply` on `kepler1007` **only with explicit owner authorization**
  (DML-only app user; DDL only via the separately approved migration path).
- Verification: read-back counts (213 completed orbits + generated bodies +
  belts + asteroids + companions), provenance-shape spot checks,
  `orbit_rules` R1–R6 re-validation on the written state, run report
  archived as evidence; final-report style closeout for the implementation
  assignment.
- Rollback posture: deletion of generated content is a separate, explicitly
  authorized operation (`body_provenance origin='generated'` + run_id make
  it surgical); catalog rows are never touched.

## G5 — Handoff to K1007-007

- `universe_loader` extension (orbits + generated bodies) is **K1007-007
  scope**, listed here only as the consumption boundary: the generator's
  output contract is "orbits rows exist and satisfy R1–R6"; the loader reads
  them read-only.
- Server-startup no-regeneration test (architecture-proposal §6.3) lives in
  the server test suite and must stay green.

### K1007-007 initial implementable slice (proposed — not authorized here)

The smallest end-to-end slice consistent with the revised design, proposed
for the K1007-007 assignment (owner decides scope):

1. Config v1 + pure core for **stages 1–3 only** (inputs, eligibility,
   orbital completion for eligible single-star systems) — no companions,
   no belts/asteroids yet;
2. Dry-run/preview CLI against the live DB (read-only), producing the
   eligibility table + completion report for owner review;
3. Test suite per §8 items 1, 2, 4 (pure + planner + CLI), Debug and
   Release;
4. **No persistence** until a later phase with its own owner gate.

This slice exercises R01–R03, R08–R09, R11 (preview) without depending on
any unapproved migration; Approach B (R04) and companions (R07) follow once
their gates are approved.

## Dependencies and out-of-scope notes

- Depends on: K1007-003 schema (applied, immutable), K1007-004 catalog
  (imported, initialization-only contract preserved — the generator never
  writes catalog tables), K1007-005 server (untouched).
- Out of scope for every phase: NASA re-acquisition; server gameplay logic;
  orbital simulation changes; mining/depletion/respawn/warp/propagation
  (R04 defers them); Approach C mining-location tables. **[REVISED]**
  ~~stellar population generation (OD-7)~~ is now **in scope** as R07
  companion generation (stage 4); the migration DDL items are no longer
  "out of scope" but owner-gated (§6 of schema-review).
- Each phase produces its own `assignment.md` / `assignment-progress.md` /
  evidence under a new assignment directory; K1007-006 documents stay as
  delivered (completed assignments are not modified afterward — this
  revision is the authorized exception, executed under the revision
  assignment).
