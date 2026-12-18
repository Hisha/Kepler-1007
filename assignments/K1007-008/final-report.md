# K1007-008 — Final report: Read-Only Orbital Preview and Scientific Validation

**Project:** Kepler-1007 · **Assignment:** `assignments/K1007-008/assignment.md`
(owner-authorized, sha256 `4db109dd59641eaab4e4ba91b972a030f0e9fefa249cfefdff4f82b5e8c0ea48`)
**Date:** 2026-12-15 · **Baseline:** branch `master`, HEAD `616b770`, nothing
staged, nothing committed.

## 0. Terminal state

**K1007-008 ORBITAL PREVIEW AND SCIENTIFIC AUDIT DELIVERED — AWAITING OWNER
REVIEW. NO PERSISTENCE AUTHORIZED.**

## 1. What was delivered

1. **Scientific audit of all 21 reported μ cross-check mismatches**
   (`scientific-audit.md` + `evidence/mu-inventory.csv`,
   `evidence/mu-classification.{md,json}`): every flag independently
   reproduced from the pinned snapshot bytes, inventoried per planet with
   exact source fields, σ propagation, and a strict 2σ-band classification.
   **Zero implementation defects found**; no production behavior changed.
2. **Frame/epoch convention contract** (`reference-frame-and-epoch.md`):
   explicit right-handed 3-1-3 element convention, sky-vs-system-plane
   separation, BJD 2450000.0 anchor, phase/epoch equations with golden
   examples, documented timescale ambiguity.
3. **Read-only preview CLI contract** (`preview-contract.md`): normative
   CLI surface, JSON schema `k1007-orbit-preview/1`, determinism rules,
   exit statuses, output safety, and the §9 permanent test plan.
4. **Implementation** (`src/preview/preview.hpp`, `preview.cpp`,
   `preview_main.cpp`): `kepler1007-orbit-preview` binary linking **only
   the pure core** (verified: no DB/CURL/network linkage — `ldd` shows only
   libc/libstdc++/libm/libgcc).
5. **Permanent regression tests** (`tests/test_orbit_preview.cpp`,
   `tests/orbit_preview_acceptance.cmake`, CMake registration): 276/276
   checks, CTest test #11 in both configurations.
6. **Evidence and samples** (`evidence/preflight.md`,
   `evidence/verification.md`, `evidence/preview-samples/` with 12
   deterministic payloads + README), updated requirement register
   (`assignment-progress.md`).

## 2. Requirement coverage (REQ-008-001 … REQ-008-010)

Full register: `assignment-progress.md` §1 (R001–R038, every row VERIFIED
with recorded evidence). Summary:

| REQ | Subject | Status | Evidence |
|---|---|---|---|
| REQ-008-001 | Baseline + μ inventory reproduction | VERIFIED | `evidence/preflight.md`; 21/21 flags reproduced exactly (rel-diffs 0.1012–3.4111); 213 drafts / 180 MU1 / 33 MU2 / 1 low_quality_tperi confirmed from source |
| REQ-008-002 | Formula/unit/orbit audit; classification | VERIFIED | `scientific-audit.md` §3–§7: formulas, units, rounding all correct; 8 consistent / 7 mixed-source / 3 binary-host / 3 unresolved / **0 defects**; no threshold or input adjustments |
| REQ-008-003 | Frame audit + element convention | VERIFIED | `reference-frame-and-epoch.md` §1–§3, §5: sky/system frames strictly separate; 89.94° verbatim; 3-1-3 contract explicit; 6 DTO candidates audited, no incompatibility |
| REQ-008-004 | Epoch/time audit + golden cases | VERIFIED | `reference-frame-and-epoch.md` §4, §6; time round-trip tests (exact integer + quarter-day cases, 1e-9 bound); 11 Com b M0 golden |
| REQ-008-005 | Read-only CLI | VERIFIED | `src/preview/`; pure-boundary linkage check; verification.md §6–§7 |
| REQ-008-006 | Output schema, determinism, output safety | VERIFIED | contract §4–§8; tests T3–T5 (schema, byte-identical reruns across CWD/paths, overwrite refusal/--force) |
| REQ-008-007 | Representative cases | VERIFIED | contract §9 table; golden cases incl. both exclusions, multi-planet, observed-vs-generated e provenance, μ mismatch + control, conflicting-observation record; negative fixtures (non-ASCII, duplicate IDs, malformed values, bad pin) |
| REQ-008-008 | Regressions + permanent tests | VERIFIED | baseline 10/10 preserved + new test #11: **Debug 11/11, Release 11/11**; no server changes (tests #1–#10 identical) |
| REQ-008-009 | Traceability, evidence, limits | VERIFIED | register + audit + frame doc + samples + `evidence/verification.md` (commands, hashes, counts, file inventory) |
| REQ-008-010 | Final report + STOP | VERIFIED | this document; STOP issued below |

No requirement is INCOMPLETE or BLOCKED.

## 3. Findings on all 21 μ mismatches

Method (`scientific-audit.md` §5–§6, `evidence/mu-classification.md`):
for each flagged planet, μ from the relative-orbit inversion
(4π²a³/GP²-equivalent in the core's exact units) versus μ from the parent
mass was recomputed from the snapshot's reported values with their reported
uncertainties; strict 2σ-band classification (no judgment overrides).

| Class | Count | Planets |
|---|---|---|
| consistent_within_uncertainty | 8 | mismatch explained by reported uncertainties within the 2σ band |
| explainable_catalog_mismatch_mixed_sources | 7 | **Kepler-1007 b** (a from KOI table, P from Morton 2016 — rel-diff 0.2482), HIP 41378 d/e, + 4 others; a and P do not come from the same orbit solution, so the ratio is not a physical measurement |
| explainable_catalog_mismatch_binary_host | 3 | BD-14 3065 b (sy_snum=3, 12.5σ M_enc excess), BEBOP-3 b (sy_snum=2, 10.0σ), BEBOP-4 AB b (sy_snum=2, 2.6σ; planet names the AB component — circumbinary): `st_mass` is not the full central mass |
| unresolved | 3 | BD-10 3166 b (3.2σ; a reported with zero uncertainty), Kepler-32 b (2.1σ), Kepler-32 c (13.8σ) — reported sigmas cannot explain the tension; reconciling would require unreported ~7%/~18% uncertainties on a |
| implementation defect | **0** | — |

The 10% threshold was assessed as a **conservative tripwire**, fit for the
record-only purpose of this assignment; it was not changed. All flags are
preserved verbatim in CLI output (values preserved, no corrections).

## 4. Code changes and rationale

Complete inventory (hashes in `evidence/verification.md` §9):

- **New** `src/preview/preview.hpp` / `preview.cpp` / `preview_main.cpp`:
  the read-only CLI. Option parsing, pin verification, pipeline run over
  the pure core, identifier resolution, text/JSON renderers, output-file
  safety. Rationale: REQ-008-005/006 deliverable; pure-core boundary kept
  intact (no SDK, DB, CURL, or network dependency).
- **New** `tests/test_orbit_preview.cpp` + `tests/orbit_preview_acceptance.cmake`
  + CTest registration in `tests/CMakeLists.txt`: permanent subprocess
  acceptance tests (276 checks). Rationale: REQ-008-008.
- **Modified (additive only)** `src/CMakeLists.txt` (+19 lines: new CLI
  target) and `tests/CMakeLists.txt` (+104 lines: K1007-008 test
  registration; the pre-existing K1007-007 modification is preserved
  untouched).
- **No production source outside `src/preview/` changed.** No server,
  catalog, generation, schema, or migration change. No scientific
  correction was made or proposed (Phase 1 found zero defects).

## 5. Frame/epoch decisions (documented, not silent)

- Right-handed 3-1-3 Euler sequence; positive angles counter-clockwise;
  origin = parent body; mean motion n = +360°/P (deg/day);
  M(t) = normalize360(M₀ + n·(t − t_epoch)); Kepler equation via
  Newton–Raphson. No element-to-state-vector conversion exists in `src/`
  (verified by grep); the convention is defined for preview/future use.
- Sky-plane and system-plane inclinations are strictly separate provenance
  classes; NASA inclinations (incl. Kepler-1007 b's 89.94°) are preserved
  verbatim and never reinterpreted as near-polar.
- Epoch anchor BJD 2450000.0; `epoch_game_us` conversion round-trip tested
  to 1e-9 with exact integer and quarter-day cases.
- TDB-vs-bare-BJD timescale ambiguity flagged as a benign documented
  convention, deferred per K1007-006 §3.1 (unchanged by this assignment).
- Observed e=0 (14 And b, 55 Cnc B b/c) vs generated e=0 + canonical ω=0
  (1RXS J160929.1-210524 b) are distinct provenance classes in output.

## 6. Preview CLI usage and examples

```
kepler1007-orbit-preview --snapshot PATH      # pinned K1007-004 snapshot (pin-verified)
kepler1007-orbit-preview --fixture PATH       # explicit offline fixture (target = classes − reserved)
  [--system NAME | --planet NAME]             # mutually exclusive; default = bounded summary
  [--format text|json] [--output PATH --force] [--seed N] [--help]
```

Exit codes: 0 success · 2 usage/selection · 3 input/pin · 4 config ·
5 output-file safety. Diagnostics: `kepler1007-orbit-preview: <category>:
<detail>` on stderr.

Real examples (all reproducible; full payloads in
`evidence/preview-samples/`):

```
$ kepler1007-orbit-preview --snapshot pscomppars-k1007-004.csv
  → 101 selected, 218 rejections, 99 eligible, 2 excluded,
    213/213 completed, 21 μ mismatch flags, 1 low_quality_tperi

$ kepler1007-orbit-preview --snapshot <csv> --planet "Kepler-1007 b" --format json
  → i=89.94 observed (sky, verbatim); e=0 observed;
    M0=62.63677708070525° generated from Tperi; epoch_game_us=0;
    μ=72834028426255785984 with preserved flag
    "mu_crosscheck_mismatch: relative difference 0.2482352921056694
     exceeds tolerance 0.1 (values preserved)"
```

## 7. Debug/Release results (clean builds)

Both directories deleted and recreated from scratch; canonical configure
(`-DCMAKE_PREFIX_PATH=…/0.2.1-mariadb -DMariaDBConnectorC_ROOT=…/3.4.11`):

- Debug: configure exit 0, build exit 0, **CTest 11/11 passed** (39.80 s).
- Release: configure exit 0, build exit 0, **CTest 11/11 passed** (5.60 s).
- Baseline was 10/10 in both; the only addition is
  `kepler_orbit_preview_acceptance` (test #11, 276/276 checks, PASS in
  both configurations). All ten baseline tests pass unchanged.
- Independent real-subprocess CLI acceptance (beyond CTest): all exit-code
  and golden-value checks in `evidence/verification.md` §6.
- Protected artifact pins re-verified after all work (gz + uncompressed
  sha256/bytes match K1007-004 sidecar).
- `git diff --check` clean; no trailing whitespace in new/modified files;
  untracked K1007-006/007 work preserved untouched; nothing staged or
  committed.

Full record: `evidence/verification.md`.

## 8. Limitations

1. **Floating-point bit-identity is platform-dependent.** Payloads use
   shortest-round-trip double formatting (`std::format`); byte-identity is
   guaranteed within a platform/toolchain, not across them (documented in
   `preview-contract.md` §8.1).
2. **Shuffled-input determinism** compares payloads with `input_sha256`
   normalized: reversed rows genuinely change input bytes, so the recorded
   input hash differs; everything the pipeline canonicalizes is
   byte-identical (rationale in the test body).
3. **μ cross-check pinning couples to algorithm_version 0.1.0**: the test
   compares CLI `relative_difference` strings against the core's flag
   strings computed in-process; a future change to the cross-check formula
   requires updating both together (documented in the test).
4. **Timescale ambiguity** (TDB vs bare BJD) remains a documented
   convention, not a resolved physical choice (K1007-006 §3.1 deferral).
5. No element-to-state-vector conversion exists; frame conventions are
   defined but not yet exercised by any dynamics code.

## 9. Unresolved scientific choices

1. **Three unresolved μ mismatches** (BD-10 3166 b 3.2σ, Kepler-32 b 2.1σ,
   Kepler-32 c 13.8σ): reported uncertainties cannot explain the tension;
   resolution would require new measurements or catalog corrections
   outside this assignment's scope. Recorded, not concealed.
2. **Mixed-source combination policy**: 7/21 mismatches (incl. Kepler-1007
   b) combine a and P from different orbit solutions. The audit concludes
   this is not defensible as a measurement; the CLI records the flag and
   preserves values. Whether a future ingestion policy should refuse or
   re-source mixed combinations is an owner decision.
3. **Binary-host classification** relies on sy_snum + M_enc excess as an
   explainability signal; it is record-only and does not alter eligibility.

## 10. Blockers and remaining gates

None. No requirement is incomplete or blocked.

## 11. Precise next-slice proposal (for owner decision — NOT started)

Only after owner review of this preview and audit:

- **Candidate slice:** owner-gated schema design + persistence for preview
  orbital drafts (migration authoring, DB write path, server integration).
  This assignment explicitly authorizes **none** of that work; no
  migrations, schema/seed SQL, or persistence code was created or run.
- **Prerequisites before that slice:** owner decision on (a) the mixed-
  source ingestion policy (§9.2), (b) whether the 3 unresolved μ cases
  warrant follow-up observation, and (c) confirmation that the record-only
  flag semantics match the owner's scientific intent.

## 12. Safety confirmation

No database was accessed or modified; no migration ran; no schema/seed SQL
was written; no NASA download occurred; the pinned snapshot and all
observations were not modified; no companion/additional-body generation,
warp/mining/propagation engine, or server change was introduced; no
existing untracked work was touched; nothing was staged or committed.

**K1007-008 ORBITAL PREVIEW AND SCIENTIFIC AUDIT DELIVERED — AWAITING OWNER
REVIEW. NO PERSISTENCE AUTHORIZED.**
