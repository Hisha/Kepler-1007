# K1007-012 — Final report: reviewed orbital activation and simulation integration

**Project:** Kepler-1007 · **Assignment:** K1007-012 · **Date:** 2026-12-16
**Repository:** `~/git/Kepler-1007` · **HEAD:** `616b770` (master), **nothing
staged or committed** (owner policy).
**Toolchain:** CMake 4.2.3, GCC 15.2.0, MariaDB 11.8.6, HishaFramework SDK
0.2.1-mariadb (`/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`).
**Database:** local development `kepler1007` @ `127.0.0.1` — pre-LIVE,
disposable, rebuildable; the only database touched.

## 0. Executive verdict

**ACTIVATION ACCEPTANCE COMPLETE — STOP for final owner acceptance
(REQ-012-010).**

211 of the 213 stored orbital drafts were activated into `orbits` under
explicit, reproducible, owner-authorized decisions (D-012-08); the remaining 2
circumbinary candidates were deferred with a recorded blocker and no invented
binding. Every activated orbit has a reproducible approved decision, physically
valid elements, correct body/parent binding, and verified real-DB/server
integration — satisfying the assignment acceptance rule for **full activation
acceptance**, not merely a scientific STOP. All permanent tests are green in
Debug and Release; the clean-rebuild replay reproduces the activated state
byte-for-byte. No NASA observation, snapshot, warning, or provenance byte was
changed; no migration was added or edited; V001–V008 checksums are intact.

## 1. Final counts (REQ-012-010, reported separately)

The chain from stored drafts to activated orbits, with each stage counted
separately. Numbers are taken from the retained decisions artifact
(`evidence/activation-decisions-v1.json`, status **APPROVED**, sha256
`07d8e14d…`) and the live DB state.

| Stage | Count | Detail |
|---|---|---|
| Stored drafts (`orbit_solutions` lifecycle=`draft`) | **213** | all `selected_rung='P1_derived'`; no P2/P3 candidates exist in the current data |
| Classifier → `activatable` (scientifically eligible, EL-OK) | 190 | pass all element/µ/phase/frame/binding/provenance gates |
| Classifier → `review_required` | 23 | 21 warning-only + 2 circumbinary |
| Classifier → `deferred` / `rejected` / `excluded` | 0 / 0 / 0 | — |
| **Owner decision (D-012-08) → approve** | **211** | 190 activatable + 21 warning-only review_required (each with its documented caveat) |
| Owner decision → defer | 2 | BEBOP-4 AB b, 2MASS J01033563-5515561 AB b |
| Owner decision → reject | 0 | — |
| **Activated (`orbits` rows written)** | **211** | activation batch `401a041d…`, committed |
| **Deferred (no DB change)** | **2** | blocker `BIND-CIRCUMBINARY-INCOMPLETE`; remain draft, no orbit, no invented body/parent |
| **Rejected** | **0** | — |

Cross-tab of classification × decision (from the decisions artifact):
`activatable→approve: 190`, `review_required→approve: 21`,
`review_required→defer: 2`.

The **21 approved warning-only `review_required`** candidates, by reason code:

| Reason code | Count |
|---|---|
| WARN-W01-WITHIN-UNCERTAINTY | 8 |
| WARN-W01-MIXED-SOURCE | 7 |
| WARN-W01-UNRESOLVED | 3 |
| WARN-W01-BINARY-HOST | 2 |
| WARN-W06-LOW-QUALITY-TPERI | 1 |
| **total** | **21** |

Per the approved Hybrid C policy (K1007-009), warnings are **not** automatic
gameplay exclusion: these activated as warning-only `review_required` with
their caveats recorded, preserving the underlying NASA values and warnings
byte-identically.

## 2. Scientific gaps (actual, recorded — not papered over)

- **2 deferred circumbinary candidates** — BEBOP-4 AB b and 2MASS J01033563-5515561
  AB b. Blocker: `BIND-CIRCUMBINARY-INCOMPLETE` (a circumbinary orbit around an
  unresolved binary host has no single-star parent binding in the current
  schema/data). They remain `draft` with **no `orbits` row and no fabricated
  barycenter/parent**. Resolving them requires a completed circumbinary/binary
  host model — a genuine scientific gap, deliberately deferred rather than
  force-activated. Binary/barycenter support is preserved for future work.
- **W-01 mixed-source / unresolved-µ warnings** — 10 of the 21 approved
  warning-only candidates carry WARN-W01 (7 mixed-source, 3 unresolved). The
  three unresolved µ diagnostics and the mixed-source provenance are preserved
  verbatim; activation does not resolve or erase them.
- **W-06 low-quality tperi** — BD+15 2375 b activates warning-only with its
  low-quality periapsis-time caveat recorded.
- **No P2/P3 candidates in the current data** — all 213 drafts are `P1_derived`.
  P2 (approximate, config-disableable) and P3 (deferred) behaviors are therefore
  exercised by the permanent tests (`test_review`, `test_activation`), not by a
  live run. P3 never activates; P2 would require the OD-4 rung flag.
- **Period alone cannot determine absolute phase** — preserved (K1007-008
  audit); phase traceability is fail-closed in the classifier.

## 3. Schema changes

**None.** D-012-03 confirmed no new migration is required: the existing V004
(`orbit_solutions`), V005 (`orbit_element_provenance`), V006
(`orbit_scientific_warnings`), V007 (`catalog_eligibility`) and V008
(`orbit_apply_ledger`) tables already model the activation surface. V001–V008
checksums are intact (verified against the preflight pins, §6). **No V009 and
no asteroid/moon work was created** (verified: only V001–V008 present; no
asteroid/moon files anywhere in the tree).

## 4. Failures and corrections

- **None outstanding.** The final tree builds clean (Debug and Release, no
  warnings) and all 15 CTest suites pass in both configurations.
- **Found-and-fixed during development (transparency):** the permanent
  activation suite (entry 23) exposed a real **engine row-aliasing bug** in the
  gated transactional path, which was corrected before the live run. This is
  evidence the tests are meaningful, not a current defect.
- **Known prior caveat (K1007-011):** an explicit engine `ROLLBACK` can fail
  under certain connection errors; the connection-close rollback is relied on
  as a backstop. This is a pre-existing limitation, not introduced or worsened
  by K1007-012, and did not manifest in any K1007-012 run (all commits and
  rollbacks behaved as asserted).

## 5. Reconstruction results (REQ-012-008)

Three clean rebuilds of `kepler1007` — each dropping the database, re-applying
V001–V008, re-importing the pinned NASA snapshot, re-persisting the 213 drafts,
and **replaying the owner-authorized activation decisions** — all exit 0 (~11 s
each) and reproduce the full activated state deterministically:

| Artifact | Dimension | sha256 |
|---|---|---|
| natural-key scientific-content dump (run #2 = run #3) | 2,186,182 bytes, 15 sections | `6cdcb7d10c8f0d0214ea4cb28fd07a90203b389eccd8b5ddc6222a991d170d62` |
| `orbits` table (all element columns, 211 rows) | activated orbits | `ff8ddb0d159a34096a8a8f5efd39cb42f469daccb03919f85afa662b88909deb` |
| propagated positions at the uptime epoch (211 rows) | server consumption | `4160050b5630d211fc0457d924793fc2bffaf3d8402ae7c75624721aed0f1804` |

The `orbits` and positions digests are identical across **four** independent
captures (the manual Phase-4 activation and rebuild runs #1/#2/#3), so the
replay reproduces the manual activation bit-for-bit. The authoritative
comparison uses the project's natural-key, timestamp-excluded convention
(K1007-011 R063); raw `SELECT *` hashes differ across rebuilds only in
`created_at` wall-clock and surrogate auto-increment ids, which are explicitly
non-deterministic by that convention. Full method, per-section hashes and
reproduction steps: `evidence/rebuild-comparison.md`. **REQ-012-008: PASS.**

## 6. Verification summary (REQ-012-009)

All checks run on the final tree. Exact commands and observed results:

| Check | Command | Result |
|---|---|---|
| Debug build | `cmake --build build/debug -j"$(nproc)"` | exit 0, no warnings |
| Release build | `cmake --build build/release -j"$(nproc)"` | exit 0, no warnings |
| Debug CTest | `timeout --kill-after=5s 300s ctest --test-dir build/debug --output-on-failure` | **15/15 passed** (39.26 s) |
| Release CTest | `timeout --kill-after=5s 300s ctest --test-dir build/release --output-on-failure` | **15/15 passed** (5.41 s) |
| Classifier suite | `./build/release/tests/kepler_validation_review` | 109/109 |
| Activation suite | `./build/release/tests/kepler_validation_activation` | 242/242 |
| Server/propagation suite | `./build/release/tests/kepler_validation_server_orbits` | 192/192 |
| Whitespace | `git diff --check` | clean |
| Staged state | `git diff --cached --stat` | empty (nothing staged) |
| Migration hashes | `sha256sum migrations/*.sql` vs preflight pins | 8/8 match (V001–V008 intact) |
| NASA snapshot (CSV) | `sha256sum build/catalog-cache/pscomppars-k1007-004.csv` | `0ce2537e…`, 15,296,268 B — match pin |
| NASA snapshot (gzip) | `sha256sum assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` | `6a049dd7…`, 1,085,150 B — match pin |
| Credential scan | literal DB-password grep over committable files (excl. `.git/build/.local/sessions`) | **CLEAN** — no committable file contains the literal password |
| Scope audit | full `git status`; no V009/asteroid/moon; K1007-012 changes confined to authorized paths | see §7 |
| Real MariaDB integration | entry-26 acceptance + gated live scripts + 3 rebuilds | PASS (§4, §5) |

No test was weakened, no assertion removed, and no unexecuted test is labeled
PASS. The default suite is deterministic and independent of external services;
the real-MariaDB paths are opt-in/gated.

## 7. Scope audit (tracked + untracked)

The Git baseline is a minimal initial commit (`616b770`); the working tree
therefore contains cumulative, intentionally-uncommitted work from K1007-006
through K1007-012. Per-assignment attribution is recorded in each assignment's
`assignment-progress.md`. K1007-012's own footprint:

- **New sources:** `src/activation/` (engine, json, CLI tool — 5 files),
  `src/sim/kepler_propagation.{hpp,cpp}` (propagator),
  `src/verification/orbit_positions_tool.cpp` (positions vehicle).
- **New tests:** `tests/test_activation.cpp`, `tests/test_server_orbits.cpp`
  (plus the review/classifier suite from Phase 1).
- **Integration edits to shared files:** `src/sim/universe.hpp`
  (`OrbitInfo`/`set_orbit`/`counts.orbits`), `src/server/universe_loader.{hpp,cpp}`
  (SELECT-only orbits read path), `src/server/server_application.cpp`
  (`orbits=` summary), `src/CMakeLists.txt` + `tests/CMakeLists.txt` (new
  targets), `tests/rebuild-dev-db.sh` (stages 7–9 replay),
  `tests/live-db-comparison-dump.sh` (orbits section extension).
- **Assignment artifacts:** `assignments/K1007-012/` (this folder).

**Out-of-scope checks (all negative):** no NASA observation/snapshot change
(hashes match, §6); no new migration and no V009 (only V001–V008); no
asteroid/moon files; no second database; no unrelated server/gameplay changes
beyond the authorized orbits read path; nothing staged or committed.

## 8. Uptime convention

Game time is a linear BJD day offset with no leap-year convention, so 2 years
:= 730 days. The REQ-012-006 uptime case is 744 d + 23 min =
**64,282,980,000,000 µs**, used by the GOLD-* propagation fixtures and the
retained `positions-uptime.txt` artifact. Documented in
`evidence/simulation-tests.md` §4.

## 9. Deliverables checklist

| Deliverable (assignment.md §Deliverables) | Status |
|---|---|
| `assignment.md` (unchanged) | present |
| `assignment-progress.md` (granular register, entries 1–28) | present |
| `evidence/preflight.md` | present |
| `scientific-activation-policy.md` | present |
| `review-candidates.md` (owner-review package) | present |
| versioned `review-manifest-v1.json` (UNAPPROVED template) + `activation-decisions-v1.json` (APPROVED) | present |
| `activation-contract.md` (Phase-2 design of record) | present |
| `evidence/activation-tests.md` | present |
| `evidence/simulation-tests.md` | present |
| `evidence/rebuild-comparison.md` | present |
| `final-report.md` (this document) | present |

Retained evidence artifacts: `activation-decisions-v1.json`,
`review-manifest-v1.json`, `rebuild-run-{1,2,3}.log`,
`comparison-dump-run-{2,3}.txt`, `orbits-activated.tsv`,
`positions-uptime.txt`, `preflight.md`, `rebuild-comparison.md`,
`activation-tests.md`, `simulation-tests.md`.

## 10. Handoff (REQ-012-010)

- **Activated:** 211 orbits (batch `401a041d…`), each traceable to an
  approved decision, physically valid, correctly bound to a single-star parent.
- **Deferred:** 2 circumbinary candidates (`BIND-CIRCUMBINARY-INCOMPLETE`), no
  invented binding.
- **Rejected:** 0.
- **Scientific gaps:** §2. **Schema changes:** none (§3). **Failures:** none
  outstanding (§4). **Reconstruction:** byte-identical across 3 clean rebuilds
  (§5). **Verification:** all green (§6).

No new policy question is outstanding and no unrecoverable technical blocker
remains. Per the assignment acceptance rule and the owner directive D-012-07,
this assignment now **STOPs for final owner acceptance**. Asteroid/moon
generation (V009+) is out of scope and was not started.