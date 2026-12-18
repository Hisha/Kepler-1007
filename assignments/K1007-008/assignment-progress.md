# K1007-008 — Assignment progress and requirement register

**Authorization:** `assignments/K1007-008-assignment.md` (owner-placed), copied
verbatim to `assignments/K1007-008/assignment.md`. sha256 of both copies:
`4db109dd59641eaab4e4ba91b972a030f0e9fefa249cfefdff4f82b5e8c0ea48`.

Statuses: PENDING → IMPLEMENTED → VERIFIED (or FAILED / BLOCKED /
OWNER-WAIVED). IMPLEMENTED is not VERIFIED. No unexecuted check is marked
VERIFIED.

## 1. Requirement register

| ID | Assignment section | Requirement / case | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|---|
| R001 | §0 | Phase 0 preflight: record branch, HEAD, git status incl. untracked work, toolchain, SDK, protected-artifact hashes; preserve all K1007-006/007 untracked work | git/sha256 inspection | recorded; nothing pre-existing modified | branch master, HEAD 616b770; untracked K1007-006/007 + src/generation + tests intact; SDK 0.2.1-mariadb; GCC 15.2.0; CMake 4.2.3 | evidence/preflight.md | VERIFIED |
| R002 | REQ-008-001 | Reproduce K1007-007 Debug/Release CTest + snapshot acceptance BEFORE edits | ctest both configs | 10/10 each, exit 0 | Debug 10/10 (1.93 s), Release 10/10 (0.39 s), exit 0 both | evidence/preflight.md §3 | VERIFIED |
| R003 | REQ-008-001 | Verify pinned snapshot identity (gz + uncompressed sha256/bytes) | sha256sum | matches K1007-004 pins | gz 6a049dd7…3ea49e3 / 1085150 B; csv 0ce2537e…59f7f956a42c / 15296268 B — all match | evidence/preflight.md §2 | VERIFIED |
| R004 | §2 Phase 0 | Requirement register created before any edit | this file | register present pre-edit | created in Phase 0 before source edits | this file | VERIFIED |
| R005 | REQ-008-001 | Establish eligibility/draft counts from source (not assuming 213/2) | scratch probe over real snapshot bytes | measured independently | 213 drafts, all Completed; 0 Uncompleted/Blocked; mu1_applicable=180, mu2_selected=33, mu_mismatch=21, low_quality_tperi=1 | evidence/mu-inventory.csv (213 rows) | VERIFIED |
| R006 | REQ-008-001 | Reproduce and enumerate the 21 reported mu mismatch flags (or explain divergence) | scratch probe + per-planet inventory | 21 flags reproduced with per-planet detail | 21/21 reproduced exactly; enumerated per planet with rel-diff values in evidence/mu-classification.md | evidence/mu-inventory.csv + evidence/mu-classification.md | VERIFIED |
| R007 | REQ-008-001 | Per-planet diagnostic inventory: NASA host/planet IDs; observed a, P, stellar/planet mass; units; uncertainties; source IDs (reflinks); mu from relative-orbit inversion; mu from parent mass; absolute + relative difference; threshold + reason; selected mu + provenance | probe CSV/JSON over 213 drafts | complete inventory, all fields | 35-column inventory over all 213 drafts (incl. EXCLUDED host rows), all fields present | evidence/mu-inventory.csv | VERIFIED |
| R008 | REQ-008-002 | Audit formulas, unit conversions (AU, days, SI, Earth/Solar masses), two-body assumptions, rounding | code + document inspection | documented audit | formulas/units/rounding all correct; dimensional check passes; no defect found | scientific-audit.md §3 | VERIFIED |
| R009 | REQ-008-002 | Check whether observed a and P refer to the same orbit; whether mixed-source catalog parameters can be combined defensibly | snapshot reflink inspection + audit | documented finding per mismatch class | 7/21 mixed-source (incl. Kepler-1007 b: a=KOI table vs P=Morton 2016); 14/21 single-source; mixing not defensible as measurement — flagged not corrected | scientific-audit.md §4 + evidence/mu-classification.md | VERIFIED |
| R010 | REQ-008-002 | Document uncertainty propagation and whether the 10% threshold is statistically/physically justified; classify every mismatch (consistent-within-uncertainty / explainable catalog mismatch / unresolved / implementation defect) | audit + per-planet sigma analysis | every one of the 21 classified with calculation | 8 consistent / 7 mixed-source / 3 binary-host / 3 unresolved / 0 defects; σ propagation + 2σ test per planet; threshold assessed as conservative tripwire, no change | scientific-audit.md §5-6 + evidence/mu-classification.{md,json} | VERIFIED |
| R011 | REQ-008-002 | No silent input/threshold adjustment; any correction has documented physical rationale + before/after evidence + regression tests; stop for owner if materially unjustifiable | diff + audit review | corrections justified or none made with evidence | no corrections made or proposed; zero production-code changes in Phase 1 (git status: only assignments/K1007-008 additions); flags preserved verbatim | scientific-audit.md §7; git status | VERIFIED |
| R012 | REQ-008-003 | Audit `unspecified-completion` frame + generated Omega; specify right-handed frame, axes, reference plane, origin/parent, angle direction, epoch, element-to-state-vector convention | document + code audit | explicit contract documented | contract specified (right-handed 3-1-3, positive CCW angles, origin=parent, n=+360/P); no state-vector code exists — convention defined for preview/future | reference-frame-and-epoch.md §2-3 | VERIFIED |
| R013 | REQ-008-003 | Distinguish measured sky-plane inclination from mutual/system-plane inclination; preserve NASA inclinations; never reinterpret Kepler-1007 b 89.94° as near-polar | code audit + tests | frames strictly separate; verbatim preservation asserted | audit: frames strictly separate (Sky vs SystemPlane tags, completion.cpp:405-437); 89.94° verbatim; golden tests assert 89.94 observed-verbatim in system and planet modes (276/276 checks) | reference-frame-and-epoch.md §1.1; tests/test_orbit_preview.cpp; verification.md §5-6 | VERIFIED |
| R014 | REQ-008-003 | Define relationship between synthetic system plane and observer sky plane incl. what is unknown; no absolute-3D-orientation claims from incomplete NASA data | document | explicit unknowns stated | unknowns stated: no spin axis/disk/mutual-incl data, no Ω/ω columns (0/215); no conversion path exists or permitted | reference-frame-and-epoch.md §1.3 | VERIFIED |
| R015 | REQ-008-003 | Resolve incompatible existing DTO semantics via documented minimal correction + tests, not silent reinterpretation | code audit | either no incompatibility found (documented) or minimal fix + tests | 6 candidates checked — no incompatibility found; documented; no correction needed | reference-frame-and-epoch.md §5 | VERIFIED |
| R016 | REQ-008-004 | Audit BJD 2450000.0 anchor, time scale (TDB vs bare BJD), epoch_game_us conversion, mean-motion sign/units, Tperi handling, circular conventions, angle normalization, phase-when-absent | code + document audit | documented audit; timescale ambiguity flagged | full audit done; TDB/bare-BJD ambiguity flagged as benign documented convention (deferred per K1007-006 §3.1); 77/215 Tperi rows confirmed | reference-frame-and-epoch.md §4 | VERIFIED |
| R017 | REQ-008-004 | Golden examples + inverse/round-trip checks for the adopted time convention | permanent tests | round-trip + golden cases asserted | golden cases asserted in permanent tests: 11 Com b M0=6.170601157245557°, exact integer + quarter-day round-trips, 1e-9 bound; 276/276 checks pass Debug AND Release | reference-frame-and-epoch.md §6; tests/test_orbit_preview.cpp; verification.md §4-5 | VERIFIED |
| R018 | REQ-008-005 | Read-only preview CLI (`kepler1007-orbit-preview`) consuming only the pure core + locally pinned offline snapshot or explicit offline fixture | build + run | separate binary; no DB/network | separate binary built (clean Debug+Release); ldd shows only libc/libstdc++/libm/libgcc — zero DB/CURL/network linkage; `--snapshot` pin-verified, `--fixture` exercised | src/preview/; verification.md §7 | VERIFIED |
| R019 | REQ-008-005 | CLI: --help; explicit input/pin handling; system/planet selection or bounded batch; deterministic seed + documented config parameters; read-only default | subprocess tests | all options behave as documented | `--help` exit 0; input/pin handling exit 3 on missing/malformed/bad-pin input; `--system`/`--planet`/bounded summary all exercised as real subprocesses; seed default 20261215 + config_identity `e4e31729…` recorded; read-only (no write path exists) | verification.md §6; tests/test_orbit_preview.cpp | VERIFIED |
| R020 | REQ-008-005 | CLI reports exclusions, completed/uncompleted/blocked drafts, element provenance, mu discrepancies, frame/phase assumptions, validation warnings | subprocess output inspection | all report categories present | all categories present in output: 2 exclusions with host names + `host_mass_unavailable` reason; 213/213/0/0 draft states; per-element provenance (observed/generated/derived); 21 μ flags verbatim with values preserved; frame/phase assumptions + phase anchors (77/136/1); `low_quality_tperi` warning; normalization guard = 0 | evidence/preview-samples/; verification.md §6 | VERIFIED |
| R021 | REQ-008-005 | Fail closed with nonzero exit + actionable diagnostics: unknown options, missing files, bad pins, malformed input, ambiguous identifiers, invalid config, unsafe output paths; never silently skip | permanent subprocess negative tests | each case: exit != 0 + diagnostic on stderr | every negative case exercised as real subprocess with exit code + stderr diagnostic: unknown/incomplete options (2), missing/malformed/truncated/duplicate input + bad pin (3), ambiguous/rejected identifiers (2), invalid config (4), unsafe output paths (5); malformed property surfaces as `malformed` observed-input state — no silent skip anywhere | tests/test_orbit_preview.cpp; verification.md §5-6 | VERIFIED |
| R022 | REQ-008-006 | Human-readable text + machine-readable JSON/JSONL; versioned stable schema; sorted order; stable numeric formatting; canonical identity fields; explicit units; provenance; warning codes; config/algorithm/seed + snapshot hashes | schema definition + tests | schema documented and asserted | text + JSON renderers (JSON chosen from the assignment's "JSON or JSONL" option); schema `k1007-orbit-preview/1` with normative key order asserted (§4.3); shortest-round-trip doubles; explicit units; per-element provenance; warning codes; config_identity + seed + snapshot sha256 recorded | preview-contract.md §4; tests T3-T4 | VERIFIED |
| R023 | REQ-008-006 | Canonical payload excludes wall-clock timestamps, filesystem paths, nondeterministic metadata | test: two runs at different times/paths byte-identical | deterministic | two runs from different CWDs writing to different output paths produce byte-identical payloads (asserted in T4); no wall-clock or path values in payload; seed-independence also asserted in `--system` mode | tests/test_orbit_preview.cpp T4; verification.md §5 | VERIFIED |
| R024 | REQ-008-006 | stdout + optional explicitly named local output file; refuse overwrite unless explicitly requested; local artifacts only, never DB persistence | subprocess tests | overwrite refused by default; --force required | existing file refused (exit 5) without `--force`, replaced with it; directory/missing-parent/input-identical refusals asserted; failed run leaves no output file; all writes are local artifacts only — no persistence path exists | tests/test_orbit_preview.cpp T5; verification.md §5 | VERIFIED |
| R025 | REQ-008-006 | Document platform-dependent floating-point bit-identity limitations | documentation | documented | documented in preview-contract.md §8.1 (shortest-round-trip `std::format`; byte-identity guaranteed within a platform/toolchain, not across); echoed in final-report.md §8 and preview-samples README | preview-contract.md §8.1 | VERIFIED |
| R026 | REQ-008-007 | Representative cases from actual snapshot inspection: Kepler-1007 b; missing-e; observed circular; measured + missing periapsis timing; both host-mass exclusions; multi-planet systems; multi-star host (no companion generation); >=1 mu mismatch; no-mismatch control; malformed/duplicate IDs; wrong units; bad values; conflicting observations | tests + preview samples | every listed case exercised | every case exercised (contract §9 table): golden cases incl. both exclusions, HIP 41378 (6 planets), 11 Com/55 Cnc B (sy_snum=2, no companion bodies anywhere), observed-vs-generated e provenance, 21 μ mismatches pinned + no-mismatch controls; negative fixtures: non-ASCII hostname, duplicate pl_name (exit 3), malformed pl_orbper (property-level `malformed`), bad pin (exit 3); "wrong units" structurally impossible per K1007-004 fixed column mapping — nearest expressible negative paths exercised (contract §9 preamble) | tests/test_orbit_preview.cpp; evidence/preview-samples/; verification.md §5-6 | VERIFIED |
| R027 | REQ-008-008 | All K1007-007 regression tests + existing server/catalog tests retained and passing; baseline counts preserved or changes justified | full CTest Debug + Release | 10/10 baseline tests still green (+ new) | clean Debug 11/11 (39.80 s) and Release 11/11 (5.60 s); all ten baseline tests pass unchanged (only addition = new test #11); no baseline count changed | verification.md §4 | VERIFIED |
| R028 | REQ-008-008 | Permanent tests: CLI subprocess exit codes, stdout/stderr, JSON schema, deterministic reruns, shuffled-input order, file-overwrite refusal, invalid pins, mu/frame/phase golden cases; offline, read-only, Debug+Release, no assert-dependent checks | new test target(s) | registered in CTest both configs | `kepler_orbit_preview_acceptance` registered (test #11, TIMEOUT 300, pass needle `kepler_orbit_preview_acceptance: PASS`); 276/276 checks pass in both configs; all checks via record_check harness (active in Debug AND Release, no assert); offline + read-only; covers every contract §9 item incl. μ cross-check pinning for all 21 mismatched planets | tests/CMakeLists.txt; tests/orbit_preview_acceptance.cmake; verification.md §4-5 | VERIFIED |
| R029 | REQ-008-008 | No server behavior changes | git diff inspection + existing suites | no src/server or src/main changes | no src/server or src/main changes (git diff: only src/CMakeLists.txt +19 and tests/CMakeLists.txt +104, both additive); server tests #7/#8 pass identically to baseline | git diff; verification.md §8 | VERIFIED |
| R030 | REQ-008-009 | Per-planet mu discrepancy report with classification, calculations, exact source fields | scientific-audit.md + evidence CSV/JSON | complete | 21/21 planets: rel-diff, σ propagation, M_enc, reflinks, classification | scientific-audit.md §6 + evidence/mu-inventory.csv + mu-classification.{md,json} | VERIFIED |
| R031 | REQ-008-009 | Frame/epoch convention document with equations and examples; preview samples for selected real systems | reference-frame-and-epoch.md + evidence/preview-samples/ | present | frame doc present (§6 worked examples); 12 deterministic preview samples generated from the real snapshot with provenance README (commands, binary, pins, per-file purpose) | reference-frame-and-epoch.md; evidence/preview-samples/ | VERIFIED |
| R032 | REQ-008-009 | Cite scientific sources for nontrivial formulas/conventions; distinguish design conventions from measured facts | document review | citations present; classes distinguished | citations present in scientific-audit.md §7 (Morton 2016, Kepler-1007 KOI table, 3-1-3 convention, BJD/TDB conventions); design conventions explicitly classed vs measured facts throughout both documents | scientific-audit.md; reference-frame-and-epoch.md | VERIFIED |
| R033 | REQ-008-009 | Record actual commands, output hashes, test counts, changed-file inventory | evidence/verification.md | recorded | verification.md records environment, configure/build commands + exit codes, full CTest output both configs, subprocess acceptance table with golden values, file hashes + sha256 inventory, git status | evidence/verification.md | VERIFIED |
| R034 | REQ-008-010 | Final report: requirement coverage, mu findings, code changes + rationale, frame/epoch decisions, CLI usage + examples, Debug/Release results, limitations, unresolved scientific choices, next-slice proposal; STOP for owner review | final-report.md | delivered; STOP issued | final-report.md delivered with all required sections; STOP issued: "K1007-008 ORBITAL PREVIEW AND SCIENTIFIC AUDIT DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE AUTHORIZED." | final-report.md | VERIFIED |
| R035 | §0/§4 | Prohibitions honored: no DB INSERT/UPDATE/DELETE, no migrations, no schema/seed SQL, no live/test DB mutation, no NASA downloads, no modification of observations/pinned snapshot, no admin --apply or write-capable command, no persistence/store implementation, no companion/additional-body generation, no warp/mining/propagation engine, no server startup/runtime changes, no staging, no commits, no editing completed assignment docs | git status + diff + connection audit | none of the prohibited actions occurred | none occurred: no DB/network at any point; pinned artifact hashes re-verified unchanged; no migration/schema/seed SQL written; no companion generation; no server change (tests #1-#10 identical); nothing staged/committed; completed K1007-006/007 docs untouched | verification.md §2,§7,§8 | VERIFIED |
| R036 | §0 | Preserve all existing untracked K1007-006/K1007-007 work (full git status inspection, not scoped diff) | git status before/after | identical untracked set + this assignment's additions | git status matches baseline exactly plus this assignment's additions (src/preview/, tests/test_orbit_preview.cpp, tests/orbit_preview_acceptance.cmake, assignments/K1007-008/); all K1007-006/007 untracked work intact | verification.md §8 | VERIFIED |
| R037 | §3 | Deliverables under assignments/K1007-008/: assignment.md (verbatim), assignment-progress.md, scientific-audit.md, reference-frame-and-epoch.md, preview-contract.md, evidence/preflight.md, evidence/verification.md, evidence/preview-samples/, final-report.md | file presence check | all present | all present: assignment.md (verbatim, sha verified), assignment-progress.md, scientific-audit.md, reference-frame-and-epoch.md, preview-contract.md, evidence/preflight.md, evidence/verification.md, evidence/preview-samples/ (12 samples + README), final-report.md | this directory | VERIFIED |
| R038 | §4 | `git diff --check` clean; manual whitespace/final-newline checks for untracked files | git diff --check + inspection | clean | `git diff --check` clean; `grep -rn ' $'` over src/preview/, tests/test_orbit_preview.cpp, tests/orbit_preview_acceptance.cmake → no matches; assignment docs written with single final newline | verification.md §8 | VERIFIED |

## 2. Progress / decision log

### 2026-12-15 — Phase 0 preflight (complete)

- Authority read: root `AGENTS.md`; `.opencode/skills/hishaframework/SKILL.md`
  (loaded); assignment `assignments/K1007-008-assignment.md` (owner-placed;
  copied verbatim, sha256 identical).
- K1007-006 authorities read: `assignment-progress.md` (OD-1…OD-8, OQ-1…OQ-6
  registers), `reference-frame-and-provenance.md`, `generation-rules.md`
  (§2.2–2.4, §5), `architecture-proposal.md`, `schema-review.md` (grep-level
  for DDL/OQ mapping), `final-report.md` (via K1007-007 report cross-check).
- K1007-007 authorities read in full: `assignment.md`, `contracts.md`,
  `assignment-progress.md`, `final-report.md`, `evidence/preflight.md`,
  `evidence/verification.md`. Prior VERIFIED claims re-checked against the
  actual repository state (baseline re-run, pins re-verified) rather than
  trusted.
- Source inspected before any edit: `src/generation/` (all 11 files' headers;
  `completion.cpp`, `orbital_math.hpp`, `config.hpp` in full),
  `src/catalog/normalize.hpp`, `selection.hpp`, `csv_parser.hpp`,
  `snapshot.hpp`, `tests/CMakeLists.txt`, `tests/test_snapshot_generation.cpp`
  (pipeline + pinned constants), migrations list (read-only context).
- Repository baseline: branch `master`, HEAD `616b770` (unchanged since
  K1007-005); nothing staged; nothing committed; no stash.
  `git status --short` at start: `M tests/CMakeLists.txt` (K1007-007
  additive change, preserved) + untracked `assignments/K1007-006/`,
  `assignments/K1007-007-assignment.md`, `assignments/K1007-007/`,
  `assignments/K1007-008-assignment.md`, `src/generation/`,
  `tests/snapshot_generation_acceptance.cmake`, `tests/test_generation.cpp`,
  `tests/test_snapshot_generation.cpp` — all preserved untouched.
- Toolchain: g++ 15.2.0 (Ubuntu 15.2.0-16ubuntu1), CMake 4.2.3, 8 cores.
  SDK: HishaFramework 0.2.1-mariadb at
  `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb` (external
  `CMAKE_PREFIX_PATH`; not needed by the pure generation core).
- Pinned artifact re-verified (read-only): gz sha256
  `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`
  (1085150 B) and uncompressed sha256
  `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`
  (15296268 B) — match the committed `.sha256` sidecar and K1007-004 pins.
- Baseline executed BEFORE any edit:
  - `cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=…`
    + `cmake --build build/debug -j8`: exit 0.
  - `ctest --test-dir build/debug --output-on-failure`: **10/10 passed**,
    exit 0, 1.93 s.
  - Same for `build/release`: exit 0, **10/10 passed**, 0.39 s.
- The reported "21 mu mismatch flags" traced to K1007-007
  `evidence/verification.md` §3 (`flags total=22 mu_mismatch=21
  low_quality_tperi=1`) and pinned in
  `tests/test_snapshot_generation.cpp` (`kExpectedMuMismatchFlags = 21`).
  Phase 1 must reproduce and enumerate them per planet, not trust the count.
- No database accessed; no migration run; no network used.
- No conflicting instructions or material contract ambiguity found at
  preflight. **Proceeding to Phase 1.**

### 2026-12-15 — Phase 1 scientific audit (complete)

- Scratch probe `evidence/scripts/mu_inventory_probe.cpp` built OUTSIDE the
  repo tree against the unmodified pure core; replayed the exact K1007-007
  pipeline over the decompressed pinned snapshot (repo copy untouched).
  Result: `evidence/mu-inventory.csv` (sha256 19eddae4…6a1b4d), 215 rows =
  213 completed drafts + 2 EXCLUDED host rows (host mass not reported).
- Counts reproduced independently: 213 drafts / 0 blocked / 180 MU1 / 33 MU2
  / **21 mu_mismatch flags (exact match with K1007-007)** / 1 low_quality_tperi
  (BD+15 2375 b). Flagged rel-diffs span [0.1012, 3.4111].
- Classifier `evidence/scripts/classify_mu_mismatches.py` (mixed-source
  reflink test + reported-σ propagation, exact kg-quadrature for μ₂):
  8 consistent_within_uncertainty, 7 explainable_catalog_mismatch_mixed_sources,
  3 explainable_catalog_mismatch_binary_host (BD-14 3065 b, BEBOP-3 b,
  BEBOP-4 AB b — sy_snum>1 + M_enc excess), 3 unresolved (BD-10 3166 b
  3.2σ, Kepler-32 b 2.1σ, Kepler-32 c 13.8σ), 0 implementation defects.
  Outputs: `evidence/mu-classification.md` (14b429d2…19cc0),
  `evidence/mu-classification.json` (b1f8553f…8366).
- Two evidence-script corrections were made during Phase 1 (both in
  `evidence/scripts/` only, never production code): σ(μ₂) unit consistency
  (kg quadrature) and borderline/judgment rules replaced with strict
  2σ-band rules after an intermediate 2.1σ heuristic was rejected as
  arbitrary. Final numbers above are from the strict-rule version.
- `scientific-audit.md` written: formula/unit audit (all correct),
  same-orbit/mixed-source findings (7/21 mixed incl. Kepler-1007 b),
  threshold assessment (conservative tripwire, fit for record-only purpose),
  per-planet classification table, citations with fact/convention classes.
- **No production code changed; no input/threshold adjusted; no corrections
  proposed** (R011 VERIFIED). Register R005–R011, R030 updated to VERIFIED.
- No database accessed; no network used; pinned artifacts untouched.

### 2026-12-15 — Phase 2 frame/epoch audit + CLI contract (complete)

- `reference-frame-and-epoch.md` written (R012–R016): frame model audit
  (sky vs system-plane tags strictly separate; 89.94° never reinterpreted),
  explicit element contract made where the code leaves it implicit
  (right-handed 3-1-3, positive CCW angles, origin=parent, n=+360°/P
  deg/day, M(t)=normalize360(M0+n·(t−t_epoch)) — no element-to-state-vector
  conversion exists anywhere in `src/`, verified by grep), BJD anchor
  2450000.0 + TDB/bare-BJD timescale ambiguity flagged as benign documented
  convention (K1007-006 §3.1 deferral), 77/215 Tperi rows confirmed,
  observed-vs-generated e=0 provenance distinction, DTO semantics audit
  (6 candidates — no incompatibility, no correction made).
- Golden cases defined for Phase 3 tests (§6): time round-trip incl. exact
  integer cases; 11 Com b M0 = 6.170601157…° (Tperi=2454519.4, P=323.21);
  Kepler-1007 b element golden (i=89.94 sky observed verbatim, e=0
  observed, M0 generated, μ=7.2834028426e19 with rel-diff 0.2482 flag);
  normalization-guard zero-activation; BD+15 2375 b low_quality_tperi;
  validator negative ranges.
- `preview-contract.md` written (normative CLI contract): inputs + pin
  handling (§2, fixture target formula §2.2 corrected to "slot 0 + one
  slot per other class"), CLI surface + identifier resolution (§3, incl.
  symmetric eligibility-excluded-host preview), JSON schema
  `k1007-orbit-preview/1` with normative key order (§4.3), μ cross-check
  recompute under the exact core conditions (§4.4), determinism rules
  (§5), exit statuses 0/2/3/4/5 (§6), output-file safety (§7), documented
  limitations (§8), representative cases + permanent test plan (§9),
  build integration (§10).
- Full API reconnaissance for the implementation completed: csv_parser,
  selection (incl. fail-closed behavior — `rejections` populated, `systems`
  empty on every fail-closed return), observations adapter DTOs,
  eligibility, completion (mass/μ chains, flag formats, element assembly,
  R-STB-04 guard, R6 validation), config (+`config_identity()`),
  orbital_math, rng, sha256, canonical, tap_query (`kSnapshotColumns()`),
  seeded-constants pattern (test_snapshot_generation.cpp:144-163),
  subprocess test pattern (test_server_negative_startup.cpp), acceptance
  registration pattern (snapshot_generation_acceptance.cmake).
- `src/preview/preview.hpp` written (constants, options, exit codes,
  run_preview/check_output_target/write_output_file declarations). No
  production code outside `src/preview/` changed.
- No database accessed; no network used; pinned artifacts untouched.

### 2026-12-15 — Phase 3 implementation + permanent tests (complete)

- `src/preview/preview.cpp` + `preview_main.cpp` implemented on top of
  `preview.hpp`: option parsing (mutual exclusion, usage diagnostics),
  pin verification (gz + uncompressed sha256/bytes), pipeline wiring
  (parse → select → build_generation_inputs → evaluate_eligibility →
  complete_observed_orbits) over the pure core only, identifier
  resolution per contract §3 (unknown class ⇒ exit 2; selection rejection
  checked BEFORE fail-closed; beyond-budget ⇒ "not selected (budget)";
  selected-but-excluded host previews exit 0 with exclusion record + zero
  drafts), text + JSON renderers (schema `k1007-orbit-preview/1`,
  normative key order, shortest-round-trip doubles), output-file safety
  (refuse overwrite without `--force`, directory/missing-parent/
  input-identical refusals, failed run leaves no file).
- Seeded constants embedded offline (pattern from
  `tests/test_snapshot_generation.cpp:147-163`); seed default 20261215;
  μ tolerance 0.10; tperi quality fraction 0.5.
- CMake: `kepler1007-orbit-preview` target in `src/CMakeLists.txt`
  (+19 lines, additive) linking pure sources only — verified by `ldd`
  (only libc/libstdc++/libm/libgcc; zero mariadb/curl/mysql linkage).
- Smoke-verified against the real pinned snapshot: all golden values
  confirmed (101 selected / 218 rejections / 99 eligible / 2 excluded /
  213 completed / 21 μ mismatches / 1 low_quality_tperi / guard=0 /
  tperi_derived_m0=77 / μ sources 180+33).
- `tests/test_orbit_preview.cpp` (acceptance binary, argv `<snapshot.csv>
  <workdir>`): 276 checks covering every contract §9 item — negative exit
  codes + stderr diagnostics, --help, summary counts, JSON schema +
  ordering, determinism across CWD/output paths (+ seed independence in
  system mode), output safety, golden cases (Kepler-1007 b, 11 Com b,
  14 And b, 1RXS b, HIP 41378, 55 Cnc B, both exclusions), in-process μ
  cross-check pinning for all 21 mismatched planets (algorithm_version
  0.1.0 coupling documented), time round-trips (exact integer +
  quarter-day, 1e-9 bound), reversed-fixture byte-identity (input_sha256
  normalized — documented), non-ASCII fixture rejection, duplicate-ID
  exit 3, malformed-property `malformed` state. All checks via
  record_check harness — active in Debug AND Release, no assert.
- `tests/orbit_preview_acceptance.cmake` + `tests/CMakeLists.txt`
  registration (+104 lines, additive; pre-existing K1007-007 modification
  preserved): pin verify → decompress to `pscomppars-k1007-004-preview.csv`
  → run binary; CTest TIMEOUT 300; pass needle
  `kepler_orbit_preview_acceptance: PASS`.
- Direct run: 276/276 checks passed; idempotent on re-run in the same
  workdir; CTest registration passes (test #11).

### 2026-12-15 — Phase 4 verification (complete)

- Clean rebuild: `build/debug` and `build/release` deleted and recreated
  from scratch. First clean Debug attempt without
  `-DMariaDBConnectorC_ROOT` failed with the documented fail-closed
  diagnostic (expected; root CMakeLists.txt:13-16 documents the external
  supply). Canonical configure (connector root per K1007-002 evidence):
  exit 0 both configs; builds exit 0 both configs.
- Full CTest: **Debug 11/11 passed** (39.80 s), **Release 11/11 passed**
  (5.60 s). Baseline 10/10 preserved; only addition = test #11.
- Independent real-subprocess CLI acceptance (beyond CTest): help/summary/
  system/planet exit 0; no-input exit 2 with usage diagnostic; missing
  input exit 3 with input diagnostic; all summary + Kepler-1007 b golden
  values re-confirmed from actual output.
- Preview samples generated (Release binary, 12 payloads + README with
  commands/provenance) into `evidence/preview-samples/`.
- Protected artifact pins re-verified after all work: gz `6a049dd7…3ea49e3`
  / 1085150 B; decompressed `0ce2537e…59f7f956a42c` / 15296268 B — both
  match the K1007-004 sidecar.
- `git diff --check` clean; no trailing whitespace in new/modified files;
  git status = baseline + this assignment's additions only.
- Pure-boundary linkage check: `ldd` shows no DB/CURL/network dependency.
- Full record: `evidence/verification.md`.

### 2026-12-15 — Phase 5 report + STOP (complete)

- `final-report.md` written: requirement coverage (all R001–R038
  VERIFIED), μ findings (21/21 classified, 0 defects), code changes +
  rationale, frame/epoch decisions, CLI usage + examples, Debug/Release
  results, limitations, unresolved scientific choices (3 μ cases;
  mixed-source policy; binary-host record-only), next-slice proposal
  (owner-gated persistence work — NOT started).
- Register updated: R013 IMPLEMENTED→VERIFIED; R017–R038 PENDING→
  VERIFIED with recorded evidence. No requirement INCOMPLETE or BLOCKED.
- **STOP issued for owner review:** "K1007-008 ORBITAL PREVIEW AND
  SCIENTIFIC AUDIT DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE
  AUTHORIZED." No staging, no commit, no DB/network/migration/persistence
  at any point.
