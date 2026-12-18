# K1007-009 — Phase 4 design review (REQ-009-009)

Date: 2026-12-16. Design verification = evidence-backed document review of
this assignment's deliverables against actual source/migrations and prior
assignment artifacts. **No implementation, no SQL execution, no DB access.**

## 1. Deliverable completeness

All required deliverables exist under `assignments/K1007-009/` (observed via
directory listing this session):

| Required | File | Present |
|---|---|---|
| assignment.md (verbatim copy) | `assignment.md` | yes |
| assignment-progress.md | `assignment-progress.md` | yes (register §3, all rows VERIFIED; no BLOCKED) |
| evidence/preflight.md | `evidence/preflight.md` | yes |
| current-state-inventory.md | `current-state-inventory.md` | yes |
| hybrid-observation-policy.md | `hybrid-observation-policy.md` | yes |
| persistence-contracts.md | `persistence-contracts.md` | yes |
| frame-epoch-compatibility.md | `frame-epoch-compatibility.md` | yes |
| migration-proposal.md | `migration-proposal.md` | yes (fenced non-executed DDL only) |
| verification-plan.md | `verification-plan.md` | yes (all future tests NOT RUN) |
| evidence/design-review.md | this file | yes |
| final-report.md | `final-report.md` | written after this review; ends with STOP |

`find assignments/K1007-009 -name '*.sql' -o -name '*.sql.txt'` → **0
results** (observed): no executable or sql-shaped file exists; all DDL is
fenced text inside Markdown documents, per REQ-009-007.

## 2. Traceability matrix (requirement → design content → evidence basis)

| REQ | Design content | Evidence basis class |
|---|---|---|
| REQ-009-001 | `evidence/preflight.md` §1–§7 | **Observed this session** (git, sha256sum, CTest, cache reads) |
| REQ-009-002 | `current-state-inventory.md` §1–§4 | DDL **observed** (migration reads); flow **observed** (source reads); live row counts **inherited** and labeled |
| REQ-009-003 | `hybrid-observation-policy.md` §1–§8 | Policy defined here; every diagnostic value **inherited from K1007-008 artifacts** with citations (0.2482352921056694; 3.2σ/2.1σ/13.8σ; host names); no invented numbers |
| REQ-009-004 | `persistence-contracts.md` §1–§16 | Column/enum/shape checks **observed** against `completion.hpp`, `migrations/V001–V003`, K1007-006 §6.2–§6.4 |
| REQ-009-005 | `frame-epoch-compatibility.md` §1–§8 | Conventions quoted from K1007-008 `reference-frame-and-epoch.md`; code cites re-verified this session (`completion.hpp:39`, `kElementKeys` 46–51) |
| REQ-009-006 | `persistence-contracts.md` §13–§15 | Patterned on observed code: `importer.hpp` (INSERT-only, one transaction), `universe_store.hpp` (locking/retry), `migration_runner.hpp` (checksum, no auto-rollback) |
| REQ-009-007 | `migration-proposal.md` §1–§11 | Numbering **observed** (exactly V001–V003 exist); conventions copied from observed V001–V003 style |
| REQ-009-008 | `verification-plan.md` §1–§5 | All rows NOT RUN; DB-authorization column present; existing-test precedent labeled as baseline-only |
| REQ-009-009 | register + this file | see §3–§6 below |
| REQ-009-010 | `final-report.md` | recommendation, alternatives, order, STOP gate |

## 3. Proposed-DDL vs actual-source cross-checks (executed this session)

Each check below is a command actually run, with result:

1. **Element-key vocabulary parity.** `kElementKeys`
   (`src/generation/completion.hpp:46-51`) = {semi_major_axis_m,
   eccentricity, inclination_deg, lon_asc_node_deg, arg_periapsis_deg,
   mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2}. The V005
   `orbit_element_provenance.element_key` ENUM in
   `migration-proposal.md` §3 lists the same 8 tokens, same order
   (verified by reading both). The `orbits` V003 column names match the same
   8 tokens (inventory §1.3). **Consistent.**
2. **`mu_source` vocabulary parity.** V003 `orbits.mu_source` ENUM
   (`migrations/V003__provenance_and_clock.sql:56-58`):
   ('catalog_gm','derived_from_parent_mass','derived_from_relative_orbit',
   'generated','estimated'). Proposed V004 `orbit_solutions.mu_source`
   (`migration-proposal.md` §2) uses the identical 5 values, NULLable by
   design (draft rows may lack μ; shape CHECK `ck_sol_mu_shape` binds
   μ/mu_source nullability together). **Consistent**; no new vocabulary.
3. **Frame-token parity.** Actual DTO enum
   `ReferenceFrame { NotApplicable, Sky, SystemPlane, UnspecifiedCompletion }`
   at `src/generation/completion.hpp:39` (re-read this session). K1007-006
   §6.3 proposed ENUM lacks `n/a`; V005 proposal ENUM is
   ('n/a','sky','system_plane','unspecified-completion') — extended exactly
   to cover the DTO's `NotApplicable` (`n/a` token per K1007-008
   ref-frame §2). Mismatch M1 is flagged in
   `frame-epoch-compatibility.md` §8, not silently absorbed. **Consistent.**
4. **FK target existence.** Every FK in V004–V008 proposals targets a PK
   verified to exist in V001–V003: `generation_runs.run_id` (V001),
   `systems.system_id` / `celestial_bodies.body_id` (V002),
   `catalog_sources.source_id` (V001), `catalog_observations.observation_id`
   (V003), self-FK `orbit_solutions.solution_id` (proposed). **Consistent.**
5. **Range CHECK parity with validator.** Proposed `orbit_solutions` CHECKs
   (a>0; 0≤e<1; 0≤i≤180; angles [0,360); epoch≥0; μ>0) mirror the `orbits`
   V003 CHECKs and `orbit_rules` R6 (`src/db/orbit_rules.hpp`, read in
   earlier session; frame doc §2). No range was widened or narrowed.
6. **Shape CHECK parity with DTO constructor.** V005
   `ck_oep_observed`/`ck_oep_derived`/`ck_oep_generated` mirror
   `ElementProvenance` constructor-enforced checks
   (`completion.hpp:54-79`, observed): observed⇒source, derived⇒formula,
   generated/estimated⇒neither. The proposal relaxes observed⇒source to
   "id OR string key present" because the DTO carries a pre-binding string
   key — documented in `persistence-contracts.md` §4/§10.1, not silent.
7. **P3 nullability contract.** `ck_sol_p3_null` (no element values on
   deferred rows) and `ck_sol_complete` (scale+μ required otherwise)
   implement policy §3 P3 ("no fabricated scale/mu/phase") structurally;
   negative tests T-16/T-24 in `verification-plan.md` target them.
   **Consistent.**
8. **Numbering.** `migrations/` contains exactly V001–V003 (observed;
   preflight §2). Proposal starts at V004. **Consistent.**

## 4. Internal consistency review (cross-document)

- Rung names P0_observed/P1_derived/P2_fallback/P3_deferred are identical in
  `hybrid-observation-policy.md` §3, `persistence-contracts.md` §3/§12.1,
  and V004 DDL ENUM.
- Warning codes W-01…W-06 are identical in policy §7 and referenced
  consistently by the contracts (§8) and tests (T-02, T-27).
- Owner decisions OD-1…OD-4 (policy §8) + OD-5 (contracts §10.1/§16) are
  referenced by the same IDs in `final-report.md` §6 and verification gates
  (G-A); no orphan or duplicated IDs.
- Mismatches M1–M6 (`frame-epoch-compatibility.md` §8) each map to a
  resolution in `persistence-contracts.md` or an explicit out-of-scope note;
  none is left dangling.
- Gap IDs G1–G10 (`current-state-inventory.md` §3) each map to a proposed
  table/decision or an explicit "no change" rationale.
- The illustrative JSON in `persistence-contracts.md` §12.4 is labeled
  `_illustrative: true` and its a-value is explicitly marked a placeholder
  magnitude — not presented as measured data.

## 5. Actual commands executed in Phase 4 (all read-only/offline)

| Command | Result |
|---|---|
| `ls -la assignments/K1007-009/ assignments/K1007-009/evidence/` | all deliverables present; no stray files |
| `find assignments/K1007-009 -name '*.sql' -o -name '*.sql.txt'` | 0 results |
| `grep -n 'enum class ReferenceFrame' src/generation/completion.hpp` | line 39 confirmed (4 tokens incl. NotApplicable) |
| `sed -n` on `kElementKeys` | 8 tokens confirmed, lines 46–51 |
| `sed -n '54,60p' migrations/V003__provenance_and_clock.sql` | mu_source/orbit_provenance ENUMs confirmed |
| `grep -n reference_frame assignments/K1007-009/migration-proposal.md` | V005 ENUM includes `'n/a'`; strict sky-i CHECK present |
| `sha256sum assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` | `6a049dd7…3ea49e3` — pin unchanged |
| `git diff --stat -- migrations/ assignments/ src/ tests/` (excluding pre-existing CMake edits) | empty — no protected file touched |
| `git status --porcelain -- migrations/ assignments/K1007-004/artifacts/ sessions/ .local/` | empty — untouched |
| `git diff --check` | clean |
| `grep -rn 'KEPLER_DB_PASSWORD\|password=' assignments/K1007-009/` | no matches — no secret leakage |
| (Phase 0, recorded in preflight §6) `ctest` in `build/debug` and `build/release` | 11/11 passed each; offline configuration; no DB |

No SQL was executed; no database was contacted; no network request was made;
no build was re-run in Phase 4 (binaries already verified current in Phase 0).

## 6. Scope audit and final repository state

- **Files created by this assignment (exhaustive):** the 9 Markdown files
  listed in §1 plus `final-report.md` — all inside `assignments/K1007-009/`.
- **Files modified:** none (the two ` M` CMakeLists entries in git status are
  pre-existing K1007-007/008 work, present since the Phase 0 baseline; byte
  state unchanged — `git diff` on them was not touched by this session).
- **Protected inventory:** migrations V001–V003, NASA snapshot + sidecar,
  all prior assignment folders, `src/`, `tests/`, `sessions/`, `.local/` —
  verified untouched (§5 commands).
- **No scope expansion:** no production code, no migration files, no
  executable SQL, no DB access, no body generation, no server changes, no
  staging/commits. HEAD unchanged at `616b770` on `master`.
- **Register reconciliation:** all register rows (R-009-001a … R-009-010b)
  are VERIFIED with citations; zero BLOCKED/INCOMPLETE rows; the completion
  criterion "no implemented/tested DB capability is claimed" holds — every
  DB-touching test in `verification-plan.md` is NOT RUN.

## 7. Review conclusion

The design set is internally consistent, traceable to observed source, and
within scope. Residual items are explicitly owner decisions (OD-1…OD-5),
recorded in `final-report.md` §6 — none is a design defect or an
unresolved material ambiguity that would require an interim STOP.