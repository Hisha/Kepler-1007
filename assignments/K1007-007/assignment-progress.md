# K1007-007 — Assignment progress

Authorization: `assignments/K1007-007/assignment.md` (verbatim copy of the
owner-placed `assignments/K1007-007-assignment.md`; both sha256
`50191045…0647d`). Binding prior decisions: K1007-006 OD-1…OD-8 and
OQ-1…OQ-6 (registers in K1007-006 `assignment-progress.md` Part II §6/§8).

Statuses: PENDING → IMPLEMENTED → VERIFIED (execution evidence required);
FAILED / BLOCKED / OWNER-WAIVED as applicable. IMPLEMENTED ≠ VERIFIED.

## 1. Requirement register

| ID | Assignment § | Requirement / case | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|---|
| R001 | REQ-007-001 | Eligibility evaluator pure, explicit, separate from completion | unit test + code inspection | no I/O, no DB; decision records | pure `evaluate_eligibility(hosts, config)` in `src/generation/eligibility.cpp`; no I/O/DB; 1 record per input host | verification.md §5/§8; kepler_validation_generation | VERIFIED |
| R002 | REQ-007-001 | Host mass must be observed or defensibly derived under documented conservative rules; never 1 M☉ substitution | unit test (mass present/absent/Teff-only) | eligible iff defensible mass; no placeholder anywhere | observed in-window mass eligible; missing/zero/negative/wrong-unit excluded with stable codes; snapshot: exactly 2 excluded hosts (`2MASS J11011926-7732383`, `2MASS J16262785-2625152`), no drafts for them | verification.md §3/§6; both suites | VERIFIED |
| R003 | REQ-007-001 | Missing/inadequate inputs ⇒ explicit ineligible decision + stable reason codes; records never deleted | unit test | reason codes stable strings; no deletion path exists | 101 records for 101 hosts; codes `host_mass_unavailable`/`malformed`/`invalid`/`out_of_range`/`unexpected_unit`/`missing_hostname`/`duplicate_hostname` all asserted | verification.md §6; kepler_validation_generation | VERIFIED |
| R004 | REQ-007-001 | Deterministic selection: canonical input set + versioned policy + seed ⇒ identical output; order-independent | double-run + shuffled-input unit test | byte-identical canonical output | double-run + reversed-input canonical texts byte-identical (unit + real snapshot); policy_version recorded per decision | verification.md §4; both suites | VERIFIED |
| R005 | REQ-007-001 | No hardcoded 101 limit; duplicates, invalid inputs, missing IDs, stable sort handled explicitly | unit tests (dup/missing/invalid identities) | explicit rejection records, deterministic | no 101 constant in evaluator (system-count-agnostic); duplicate kept as explicit `duplicate_hostname` record; empty hostname ⇒ `missing_hostname`; hostname-ascending canonical order asserted | kepler_validation_generation | VERIFIED |
| R006 | REQ-007-002 | Offline input adapter/DTO over the actual pinned K1007-004 schema; preserves NASA values, units, source IDs, uncertainties | unit test on synthetic snapshot + snapshot acceptance | raw value+unit+uncertainty preserved | adapter preserves value+unit literal+D-ERRSIGN sigma+`scope:id:property` keys (0.048 AU ±0.002, 89.94 deg, 2.67 earth_mass, e=0 unitless all asserted); no network code in new modules | verification.md §3/§8; both suites | VERIFIED |
| R007 | REQ-007-002 | Distinguish missing / malformed / observed / derived / estimated / generated; absent ≠ zero | unit test (state per field) | explicit states; no zero-substitution | `ValueState` Missing/Malformed/Observed (+Derived/Estimated/Generated in provenance); empty cell ⇒ Missing never zero; out-of-bounds e ⇒ Malformed not zeroed | kepler_validation_generation | VERIFIED |
| R008 | REQ-007-002 | No fresh NASA data acquisition | inspection (no network code in new modules) | offline only | `src/generation/` contains no HTTP/network includes; tests use committed artifact + in-memory fixtures only | code inspection; verification.md §7 | VERIFIED |
| R009 | REQ-007-003 | Draft orbits for eligible observed planets; observed values preserved; gaps derived; only unconstrained elements generated | unit tests + snapshot acceptance | preserve > derive > generate | 213/213 drafts Completed; observed a/e/i verbatim; a-from-P via R-CMP-A2; mu via MU1/MU2; generated only for unconstrained Ω/ω/M0 (+e/i when absent); 0 R6 violations | verification.md §3; both suites | VERIFIED |
| R010 | REQ-007-003 | Missing e ⇒ generated assumption e=0 + canonical ω=0; observed e=0 preserved distinctly | unit test | provenance classes differ | missing e ⇒ Generated e=0 (no source/formula) + canonical ω=0; observed e=0 (Kepler-1007 b) ⇒ Observed with source key, ω still generated (not forced canonical) | kepler_validation_generation + snapshot acceptance | VERIFIED |
| R011 | REQ-007-003 | Period alone never determines phase; missing host mass fails eligibility (no placeholder) | unit test | M0 generated without anchor; no-mass ⇒ excluded | no Tperi ⇒ M0 Generated with "period alone never determines absolute phase" note; host-mass-missing on eligible list ⇒ Blocked; snapshot: 2 hosts excluded, 0 drafts | both suites; verification.md §3/§6 | VERIFIED |
| R012 | REQ-007-004 | Sky-frame vs system-plane inclination kept separate; 89.94° preserved verbatim, never polar | unit test (Kepler-1007-b-shaped fixture) | i=89.94 class observed frame sky | 89.94° observed/sky verbatim (fixture + real bytes); 6 observed i>90° preserved sky (146.7/116.3/141/111/164.5/95); 4 generated i>90° system_plane | verification.md §3; both suites | VERIFIED |
| R013 | REQ-007-004 | Ω unknown ⇒ generated, recorded; never fabricated observed | unit test | Ω class generated frame unspecified-completion | Ω always Generated + frame `unspecified-completion`, in [0,360); never Observed anywhere (213/213 drafts) | both suites | VERIFIED |
| R014 | REQ-007-004 | Epoch anchor configurable (default BJD 2450000.0), time scale + game-time-zero conversion defined; epoch/angle normalization | unit test (conversion round-trip; custom E0) | round-trip exact; config-driven | BJD↔epoch_game_us exact round-trip incl. 0.5/1.25-day cases; E0 configurable + NaN rejected; angle normalization asserted; all drafts epoch=0 (R-CMP-EP1) | verification.md §3/§5 | VERIFIED |
| R015 | REQ-007-004 | Tperi present ⇒ derived M0; absent/incompatible ⇒ deterministic generated phase; no invented Ω/ω/M0/epochs | unit tests (both paths) | classes derived/generated correctly | Tperi ⇒ Derived M0 (R-CMP-M0-1) exact value + propagated sigma + low-quality flag when sigma > fraction·P; absent ⇒ Generated; no invented values (Uncompleted/Blocked paths carry none) | kepler_validation_generation | VERIFIED |
| R016 | REQ-007-005 | Per-property provenance for every element + eligibility decision: class, source keys, frame, formula/assumption, uncertainty, generator version/seed context | unit test shape checks | all 8 elements carry records; mixed rows never wholly observed | 8 records/draft, all `valid_shape()`; run_context carries config identity + seed; eligibility records carry policy_version + basis hash; mixed classes asserted (observed+generated in one draft) | both suites | VERIFIED |
| R017 | REQ-007-005 | In-memory contract compatible with future `orbit_element_provenance` / `catalog_eligibility` (no tables created) | code inspection vs schema-review §6.3/§6.4 | element keys/classes/frames match DDL enums | vocabulary tokens (`observed/derived/estimated/generated`, `sky/system_plane/unspecified-completion/n/a`, `completed/uncompleted/blocked`) asserted against DDL enums; no migration/DDL added | kepler_validation_generation; verification.md §7 | VERIFIED |
| R018 | REQ-007-006 | Determinism: no global RNG/clock/locale/hidden I/O/unordered iteration in output order; explicit subseeds | code inspection + double-run byte-equivalence test | identical canonical bytes | explicit subseed derivation (system+body), no global RNG/clock; double-run + shuffled byte-identical (unit + snapshot); canonical hash pinned, -O0/-O2 identical; seed sensitivity asserted | verification.md §4; both suites | VERIFIED |
| R019 | REQ-007-007 | Validation: finiteness, physical ranges, units, parent relationships, mu, epoch, angles, inconsistent observations flagged not overwritten | unit tests (bad unit, malformed, out-of-range, mu cross-check flag) | fail closed or flag; observations untouched | wrong unit ⇒ Blocked (never reinterpreted); e≥1 ⇒ property-level rejection; mu cross-check mismatch ⇒ flag only, MU1 value preserved (fixture G asserts preservation); all 213 drafts pass R6 | verification.md §6; both suites | VERIFIED |
| R020 | REQ-007-007 | Uncompletable drafts rejected/flagged with reason codes; analytic screening ≠ N-body stability claim | unit test + documentation | explicit states/reasons; statement in contracts.md | no scale element ⇒ Uncompleted `no_scale_element` with empty provenance; Blocked paths carry reason codes; no-stability statement in contracts.md | kepler_validation_generation | VERIFIED |
| R021 | REQ-007-008 | Existing conventions; server/importer behavior unchanged; no premature abstraction | git diff inspection + existing suites green | only additive files | only `tests/CMakeLists.txt` modified (additive +61); no production `src/` file touched; 8 pre-existing tests green both configs | verification.md §7 | VERIFIED |
| R022 | REQ-007-009 | Permanent tests: observed vs generated e; 89.94°; unknown Ω; timing present/absent; zero/invalid/missing host mass; mixed provenance; shuffled determinism; duplicate IDs; bad units; malformed values; failure/skip reasons | unit test coverage audit | every listed case present | every listed case present in `tests/test_generation.cpp` (176 checks) — coverage audit in contracts.md §7 + final-report.md | kepler_validation_generation | VERIFIED |
| R023 | REQ-007-009 | Real pinned-snapshot offline read-only acceptance; fixture/snapshot/live-DB evidence distinguished; 213/2 hypotheses exercised not hardcoded | snapshot acceptance test | actual source outcome asserted | 60/60 checks over real bytes; 213/2 measured first (P-005 + §3 ground-truth run) then asserted; fixture vs snapshot evidence classes separated; no live-DB evidence produced | verification.md §3/§5; kepler_snapshot_generation_acceptance | VERIFIED |
| R024 | REQ-007-009 | Debug AND Release CTest green; Release not assert-dependent | ctest both configs | all tests pass | Debug 10/10 + Release 10/10; no `assert` in new tests (explicit record_check harness, Release-active; mutation check proves failure reporting) | verification.md §5/§6 | VERIFIED |
| R025 | REQ-007-010 | assignment-progress.md maintained; design-to-implementation mapping + deviations recorded | deliverable inspection | present and current | this file updated through Phase 5; mapping + deviations in contracts.md §6 | assignment-progress.md; contracts.md | VERIFIED |
| R026 | REQ-007-010 | final-report.md with commands, results, changed files, tests, limitations, unresolved decisions, next-slice proposal; then STOP | deliverable inspection | present; no commit/staging | final-report.md delivered; git status confirms nothing staged/committed | final-report.md; verification.md §7 | VERIFIED |
| R027 | §1 | No DB modification, migrations, new migration SQL/seed DML, NASA data changes, reimport, server startup change, persistence writes, `--apply`, companion/planet/moon/belt/asteroid generation, warp/propagation/N-body, staging/commit, completed-assignment edits | git status/diff audit + code inspection | violations = none | none: no DB contact (no SDK link in new targets), no migration files, artifact sha256 re-verified unchanged, decompressed copies only in Git-ignored build dirs, no staging/commit, completed assignments untouched | verification.md §7 | VERIFIED |
| R028 | §4 | Deliverables: assignment.md (verbatim), assignment-progress.md, contracts.md, evidence/preflight.md, evidence/verification.md, final-report.md | file existence + content audit | all present | all six present under `assignments/K1007-007/` (assignment.md sha256 matches owner copy `50191045…0647d`) | preflight.md; this file | VERIFIED |
| R029 | §5 | All existing tests still pass Debug + Release; no unauthorized changes; no open material design blocker | Phase 4 clean builds + CTest + git audit | green | 10/10 both configs; additive-only diff; no blockers open | verification.md §5/§7 | VERIFIED |

## 2. Phase log

1. **Phase 0 — Preflight (2026-12-15).** Read all authority documents
   (AGENTS.md, K1007-006 package incl. revision evidence, HishaFramework
   skill). Recorded git baseline (HEAD `616b770`, master, clean except
   owner-placed untracked assignment files), toolchain (GCC 15.2.0, CMake
   4.2.3, SDK 0.2.1-mariadb), baseline CTest 8/8 Debug + 8/8 Release, both
   snapshot sha256 pins, and source-fact verification of the 213/2
   hypotheses against the actual pinned snapshot (P-005). Copied the
   authorization verbatim into `assignments/K1007-007/assignment.md`.
   No stop condition. Evidence: `evidence/preflight.md`.
2. **Phase 1 — Contract design (2026-12-15).** `contracts.md` delivered
   before implementation: module layout (all pure under `src/generation/`,
   no production executable added), input DTO/value-state contract over the
   actual K1007-004 schema (Missing/Malformed/Observed; unit literals +
   D-ERRSIGN uncertainty + source keys preserved), eligibility decision
   record shape-compatible with the proposed `catalog_eligibility` DDL,
   stable reason codes, OrbitDraft + `ElementProvenance` shape-identical to
   the proposed `orbit_element_provenance` DDL, R-CMP-* rule mapping table,
   frames/time conventions, determinism/RNG/subseed specification, canonical
   serialization contract, validation contract (reuse of existing R6
   validator; flag-don't-overwrite policy), mapping/deviation table vs the
   K1007-006 design, and test architecture. No material design conflict →
   no STOP; proceeding to Phase 2.
3. **Phase 2 — Eligibility and selection (2026-12-15).** Implemented the
   pure core under `src/generation/` (11 files: `config.hpp`, `rng.hpp`,
   `orbital_math.hpp`, `observations.hpp/.cpp`, `eligibility.hpp/.cpp`,
   `completion.hpp/.cpp`, `canonical.hpp/.cpp`) per `contracts.md`:
   value-state input DTOs, stable eligibility reason codes with
   canonical-order decision records, no-placeholder rule, explicit subseed
   derivation, and the canonical serialization contract. No production
   executable added; new sources compile only into the new test targets.
   Reused (not reimplemented): `catalog` strict parse/normalize path,
   `db/orbit_rules` R6 validator, header-only `catalog/sha256.hpp`.
4. **Phase 3 — Orbital completion core + tests (2026-12-15).**
   `tests/test_generation.cpp` (target `kepler_validation_generation`,
   176 checks): golden vectors (FNV-1a published vectors, pinned
   splitmix64 vectors, Kepler III round-trips, Earth–Sun mu, BJD↔epoch
   incl. exact 0.5/1.25-day cases), config validation/identity, every
   eligibility reason code + duplicate/missing-identity cases, adapter
   state mapping over a synthetic snapshot, completion fixtures (Kepler-1007
   b observed-vs-generated e, 89.94° sky frame, unknown Ω, timing
   present/absent, R-CMP-A2/MU1/MU2/EP1/M0-1 paths, no-scale-element
   Uncompleted, bad-unit Blocked, mu cross-check flag-not-overwrite,
   low-quality Tperi flag, i>90° preservation), determinism (double-run +
   shuffled byte-identical, seed sensitivity), canonical/vocabulary
   contract. `tests/test_snapshot_generation.cpp` (target
   `kepler_snapshot_generation_acceptance`, 60 checks) +
   `tests/snapshot_generation_acceptance.cmake`: the committed K1007-004
   artifact pin verified (gz sha256/bytes via `cmake -E sha256sum`),
   decompressed into the Git-ignored build tree, uncompressed pin
   re-verified by the binary itself, then the full pipeline asserted from
   actual bytes (ground truth measured first — see
   `evidence/verification.md` §3). Both targets registered in
   `tests/CMakeLists.txt` (additive, +61 lines) with explicit TIMEOUT 60/300.
5. **Phase 4 — Verification (2026-12-15).** Clean Debug + Release configure/
   build (exit 0) and full CTest: **10/10 Debug + 10/10 Release passed**
   (the eight pre-existing tests still green). Direct runs:
   `kepler_validation_generation` 176/176, `kepler_snapshot_generation_acceptance`
   60/60. Determinism: double-run + shuffled byte-identical over the real
   snapshot; canonical sha256 evidence hashes pinned and measured identical
   at -O0 and -O2. Negative checks: corrupted snapshot input fails closed
   (exit 1, pin diagnostic); mutated-golden-vector harness check fails
   (exit 1, 175/176). Safety audit: `git status` additive-only, `git diff
   --check` clean, nothing staged/committed, NASA artifact sha256
   re-verified unchanged, no DB contact/migration/server change. Full
   record: `evidence/verification.md`.
6. **Phase 5 — Final report and STOP (2026-12-15).** `final-report.md`
   delivered: requirement coverage (all ten REQ-007-* VERIFIED with
   evidence pointers), complete changed-file list, actual commands and
   results, deviations (none material; `contracts.md` §6), limitations
   (same-platform hash pins, analytic screening only, no persistence by
   design, artifact-pin coupling), no unresolved material decisions, no
   blockers, and a precise G2 persistence-layer next-phase proposal for
   owner decision (not started). Register R001–R029 all VERIFIED. No
   staging, no commit, no migration, no DB write, no further generator
   work. **STOP for owner review** — terminal state recorded in
   `final-report.md` §0/§9: "K1007-007 INITIAL CORE DELIVERED — AWAITING
   OWNER REVIEW. NO PERSISTENCE AUTHORIZED."