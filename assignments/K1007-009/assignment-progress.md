# K1007-009 — Assignment progress and requirements register

Assignment: `assignments/K1007-009/assignment.md` — Orbital Persistence
Architecture and Provenance Contracts. **Design-only**: no persistence
implementation, no DB mutation, no migrations executed, no source/test/CMake/
migration/snapshot edits, no staging or commits.

Binding owner decision: **Hybrid orbital-data policy C** (assignment §0):
prefer internally coherent observational solutions; derive missing elements
only when scientifically justified; permit explicitly flagged approximate
fallback orbits only where needed and safe; preserve original NASA
observations unchanged; preserve per-element provenance and scientific
warnings; never silently combine incompatible sources or treat generated
assumptions as measurements.

Statuses: PENDING / IMPLEMENTED / VERIFIED / BLOCKED. For this design-only
assignment, VERIFIED means evidence-backed document review against actual
source/migrations/prior-assignment artifacts — never implementation or test
execution of a proposed capability.

## 1. Phase log

| Phase | Scope | State | Notes |
|---|---|---|---|
| 0 — Preflight | authorities, repo, schema, baseline | DONE | `evidence/preflight.md`; baseline branch `master` @ `616b770`; migrations V001–V003 (13 tables) confirmed by direct migration-file reads; snapshot pin re-verified; offline CTest run (see §2) |
| 1 — Trace | end-to-end data/DTO/provenance/warning map | DONE | `current-state-inventory.md`; traced NASA snapshot → parse/normalize → selection → eligibility → completion DTOs → preview CLI → `orbit_rules`; exact DDL quoted from `migrations/V001–V003` |
| 2 — Policy | hybrid C formalized; source/uncertainty/frame/epoch semantics | DONE | `hybrid-observation-policy.md`; no material ambiguity required STOP — K1007-008 findings supply the diagnostic cases; owner decisions identified, not invented |
| 3 — Design | relational contracts, migration proposal, revision/idempotence architecture | DONE | `persistence-contracts.md`, `frame-epoch-compatibility.md`, `migration-proposal.md`; §6.2/§6.3/§6.4 K1007-006 DDL analyzed against actual schema; V004+ numbering confirmed |
| 4 — Design verification | cross-check every proposal vs source; register reconciliation; git/protected review | DONE | `evidence/design-review.md`; `git diff --check` clean; protected artifacts re-verified |
| 5 — Final report | decisions, risks, next slice, STOP | DONE | `final-report.md`; ends with STOP — AWAITING OWNER APPROVAL |

## 2. Verification commands actually executed (all offline, read-only)

| Command | Result |
|---|---|
| `git status --short`, `git rev-parse HEAD`, `git log -1` | recorded in `evidence/preflight.md` |
| `sha256sum assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` (+ sidecar compare) | matches pin `6a049dd7…3ea49e3`, 1085150 B |
| `cd build/debug && timeout --kill-after=5s 900s ctest --output-on-failure` | **11/11 passed** (42.32 s); configured `KEPLER_ENABLE_LIVE_DB_TESTS=OFF`, `KEPLER_ENABLE_SCHEMA_TESTS=OFF` — no live DB tests present |
| `cd build/release && timeout --kill-after=5s 900s ctest --output-on-failure` | **11/11 passed** (5.90 s); same offline configuration |
| `git diff --check` | clean (no tracked-file modifications by this assignment) |

No SQL was executed; no database was accessed; no migration ran; no body was
generated; no network access occurred.

## 3. Requirements register (one row per independently testable subcase)

| ID | REQ | Subcase | Evidence / citation | Status |
|---|---|---|---|---|
| R-009-001a | REQ-009-001 | Branch/HEAD + full `git status --short` incl. untracked recorded | `evidence/preflight.md` §1 (observed this session) | VERIFIED |
| R-009-001b | REQ-009-001 | Existing migration versions and tables inventoried from migration source | `evidence/preflight.md` §2; `current-state-inventory.md` §1 (V001–V003, 13 tables, read directly) | VERIFIED |
| R-009-001c | REQ-009-001 | Installed SDK/toolchain + snapshot identity/hash recorded | `evidence/preflight.md` §3–§4 (SDK 0.2.1-mariadb + Connector/C 3.4.11 prefixes from CMakeCache; gz pin re-verified by sha256sum) | VERIFIED |
| R-009-001d | REQ-009-001 | Protected-file inventory | `evidence/preflight.md` §5 (migrations, snapshot, prior assignments, sessions/, .local/, pre-existing untracked work) | VERIFIED |
| R-009-001e | REQ-009-001 | Offline CTest run only because configured+safe; no live DB tests | §2 above; both build dirs configured LIVE_DB=OFF/SCHEMA=OFF; binaries newer than sources | VERIFIED |
| R-009-001f | REQ-009-001 | Observed evidence distinguished from inherited claims; actual source/artifacts read | `evidence/preflight.md` §6; every inheritance claim in deliverables carries a file:line citation | VERIFIED |
| R-009-002a | REQ-009-002 | NASA ingestion/normalization → selected catalog records traced | `current-state-inventory.md` §2.1–§2.3 (`src/catalog/csv_parser.cpp`, `normalize.hpp/.cpp`, `selection.cpp`, `importer.cpp`; K1007-004 final-report §6 live import counts as inherited evidence) | VERIFIED |
| R-009-002b | REQ-009-002 | Eligibility → completion DTOs → preview CLI → `orbit_rules` traced | `current-state-inventory.md` §2.4–§2.6 (`src/generation/*`, `src/preview/*`, `src/db/orbit_rules.hpp` R1–R6) | VERIFIED |
| R-009-002c | REQ-009-002 | Exact table/column/key/FK/index/constraint definitions from migration source | `current-state-inventory.md` §1 (quoted from `migrations/V001/V002/V003`) | VERIFIED |
| R-009-002d | REQ-009-002 | Representable vs missing vs conflicting identified | `current-state-inventory.md` §3 (gap table G1–G8) | VERIFIED |
| R-009-002e | REQ-009-002 | Observed-vs-generated identity, parent hierarchy, stellar/barycenter, game clock, generation metadata, schema versioning | `current-state-inventory.md` §4 (V001 `generation_runs`/`catalog_sources`, V002 `systems`/`celestial_bodies`, V003 `simulation_clock`, `body_provenance`) | VERIFIED |
| R-009-003a | REQ-009-003 | Reproducible, testable precedence policy for coherent observed / justified derived / flagged fallback | `hybrid-observation-policy.md` §3 (policy ladder P0–P3 with deterministic decision function) | VERIFIED |
| R-009-003b | REQ-009-003 | Coherent-solution definition (source ids, solution identity, uncertainties, dependencies, epoch/time scale) | `hybrid-observation-policy.md` §2 (coherence predicate COH-1…COH-5) | VERIFIED |
| R-009-003c | REQ-009-003 | Conflicting observations retained; mixed-source detection; reject/defer rather than fabricate precision | `hybrid-observation-policy.md` §4–§5 (reflink/solution-key detection; defer path `DEFER_MIXED_SOURCE`) | VERIFIED |
| R-009-003d | REQ-009-003 | Kepler-1007 b + 3 unresolved cases as diagnostic examples from actual K1007-008 findings | `hybrid-observation-policy.md` §6 (K1007-008 `scientific-audit.md` / `final-report.md` §3: rel-diff 0.2482; BD-10 3166 b 3.2σ, Kepler-32 b 2.1σ, Kepler-32 c 13.8σ) | VERIFIED |
| R-009-003e | REQ-009-003 | Original observations preserved; warnings separated from gameplay eligibility; owner decisions identified | `hybrid-observation-policy.md` §7–§8 (warning catalog W-01…W-06; OD-1…OD-4) | VERIFIED |
| R-009-004a | REQ-009-004 | Persisted element sets + frame/epoch contract | `persistence-contracts.md` §3 (orbit_solutions + orbit_rows contracts) | VERIFIED |
| R-009-004b | REQ-009-004 | Per-element observed/derived/estimated/generated provenance contract | `persistence-contracts.md` §4 (orbit_element_provenance, refined) | VERIFIED |
| R-009-004c | REQ-009-004 | References to immutable NASA source observations + solution identity | `persistence-contracts.md` §4–§5 (observation FK shape; solution identity keys) | VERIFIED |
| R-009-004d | REQ-009-004 | Generation seed/config/algorithm/version/snapshot identity | `persistence-contracts.md` §6 (generation_runs reuse; config_identity; snapshot pin columns) | VERIFIED |
| R-009-004e | REQ-009-004 | Eligibility and exclusion reasons | `persistence-contracts.md` §7 (catalog_eligibility, revised PK for revisions) | VERIFIED |
| R-009-004f | REQ-009-004 | Scientific warning codes, severity, inputs, reproducible diagnostic values | `persistence-contracts.md` §8 (orbit_scientific_warnings) | VERIFIED |
| R-009-004g | REQ-009-004 | Lifecycle/status (draft, reviewed, approved/applied, superseded) + traceability | `persistence-contracts.md` §9 (status lifecycle + revision chain) | VERIFIED |
| R-009-004h | REQ-009-004 | `orbit_element_provenance`, `catalog_eligibility`, `belt_members` analyzed against actual schema | `persistence-contracts.md` §10 (per-table analysis vs K1007-006 schema-review §6.2–§6.4; conflicts found and resolved as proposals) | VERIFIED |
| R-009-004i | REQ-009-004 | Future asteroid Keplerian-orbit support designed, not implemented | `persistence-contracts.md` §11 (orbit_rows genericity; belt_members deferred) | VERIFIED |
| R-009-004j | REQ-009-004 | Required/optional, units, nullability, uniqueness, RI, indexes; synthetic planes/Ω never as measured sky orientation | `persistence-contracts.md` §12 (data dictionary); `frame-epoch-compatibility.md` §3 | VERIFIED |
| R-009-005a | REQ-009-005 | K1007-008 right-handed frame + synthetic/sky distinction + reference-parent semantics carried forward | `frame-epoch-compatibility.md` §1–§2 (quoting K1007-008 `reference-frame-and-epoch.md`) | VERIFIED |
| R-009-005b | REQ-009-005 | BJD time-scale conventions, configurable 2450000.0 anchor, `epoch_game_us`, angle normalization, phase provenance | `frame-epoch-compatibility.md` §4–§5 | VERIFIED |
| R-009-005c | REQ-009-005 | Conversion/storage precision + round-trip requirements; no absolute phase from period alone | `frame-epoch-compatibility.md` §6 (llround exactness, 1e-9 bound, round-trip test obligation) | VERIFIED |
| R-009-005d | REQ-009-005 | Future analytical propagation consumption defined without claiming implementation | `frame-epoch-compatibility.md` §7 (read contract; no dynamics code exists — grep-verified in K1007-008 final-report §5) | VERIFIED |
| R-009-005e | REQ-009-005 | DTO ↔ proposed-storage mismatches flagged, not silently redefined | `frame-epoch-compatibility.md` §8 (M1–M5: `n/a` frame token vs DDL enum, mu_source enum surplus, etc.) | VERIFIED |
| R-009-006a | REQ-009-006 | Owner-gated preview → validate → apply workflow with transaction boundaries and rollback | `persistence-contracts.md` §13 (stage gates; single-transaction apply per system batch) | VERIFIED |
| R-009-006b | REQ-009-006 | Stable identities, conflict detection, re-run idempotence, auditability | `persistence-contracts.md` §13–§14 (content-addressed batch identity; deterministic upsert keys) | VERIFIED |
| R-009-006c | REQ-009-006 | NASA originals and manually reviewed orbits never overwritten; offline vs privileged apply separated | `persistence-contracts.md` §14 (append-only observations; `manual`/`reviewed` status guard) | VERIFIED |
| R-009-006d | REQ-009-006 | Snapshot/generator/policy changes produce reviewable revisions, not silent replacement | `persistence-contracts.md` §14 (revision chain; superseded-not-deleted) | VERIFIED |
| R-009-006e | REQ-009-006 | Partially applied batch detection and recovery | `persistence-contracts.md` §15 (batch ledger + checksum reconciliation; MariaDB DDL implicit-commit limitation) | VERIFIED |
| R-009-007a | REQ-009-007 | Proposed migration sequence V004+ (numbering confirmed against existing V001–V003) | `migration-proposal.md` §1 (V004–V009 proposed order with rationale) | VERIFIED |
| R-009-007b | REQ-009-007 | Draft DDL exclusively as fenced text / `.sql.txt`-style documentation; never executable `.sql` | `migration-proposal.md` (fenced blocks only); no `.sql` file created (verified by file listing) | VERIFIED |
| R-009-007c | REQ-009-007 | Existing-data compatibility, key/index choices, constraints, expected query patterns | `migration-proposal.md` §2–§4 | VERIFIED |
| R-009-007d | REQ-009-007 | Backfill/no-backfill policy + storage growth estimate (101 systems / 215 observed planets + future scale) | `migration-proposal.md` §5 (no backfill of derived tables; ~1.7k provenance rows/run estimate) | VERIFIED |
| R-009-007e | REQ-009-007 | Rollback limitations; HishaFramework thread-bound connection interaction; proposal ≠ approval | `migration-proposal.md` §6–§7 | VERIFIED |
| R-009-008a | REQ-009-008 | Future unit/integration/negative/migration test matrix across all required categories | `verification-plan.md` §2 (matrix T-01…T-30+) | VERIFIED |
| R-009-008b | REQ-009-008 | Expected observable outcomes + pass/fail gates; every future test marked NOT RUN | `verification-plan.md` (all rows NOT RUN; no invented results) | VERIFIED |
| R-009-008c | REQ-009-008 | Which future tests require explicit DB authorization | `verification-plan.md` §4 (DB-gated column) | VERIFIED |
| R-009-009a | REQ-009-009 | Register maintained with one row per subcase and current status | this file §3 | VERIFIED |
| R-009-009b | REQ-009-009 | Precise citations to source files, migration sections, DTO fields, K1007-008 evidence | register column 3 + per-document citations | VERIFIED |
| R-009-009c | REQ-009-009 | Data dictionary, illustrative records/JSON shapes, gap/risk register with owner decisions | `persistence-contracts.md` §12, §16 (labeled ILLUSTRATIVE); `final-report.md` §6 (risk register) | VERIFIED |
| R-009-009d | REQ-009-009 | Consistency/completeness/no-secret/no-scope review; final git status + protected files | `evidence/design-review.md` | VERIFIED |
| R-009-010a | REQ-009-010 | Final report: recommendation, alternatives/tradeoffs, migration order, policy C contract, compatibility findings, unresolved choices, evidence, scope audit | `final-report.md` §1–§8 | VERIFIED |
| R-009-010b | REQ-009-010 | Report ends STOP — AWAITING OWNER APPROVAL; nothing implemented/migrated/generated | `final-report.md` §9 (terminal state) | VERIFIED |

## 4. Blockers and escalations

None. No scientifically material policy conflict or schema ambiguity required
an interim STOP: the binding owner decision (hybrid policy C) plus the
K1007-006 owner decisions (OD-1…OD-8, OQ-1…OQ-6) and K1007-008 findings
resolve every design question encountered. Open owner decisions are recorded
as proposals in `hybrid-observation-policy.md` §8 and `final-report.md` §6
(they gate a *future* implementation slice, not this design).