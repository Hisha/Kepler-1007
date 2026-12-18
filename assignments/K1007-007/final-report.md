# K1007-007 — Final report: Catalog Eligibility and Orbital Completion Core

**Date:** 2026-12-15
**Authorization:** `assignments/K1007-007/assignment.md` (verbatim copy of
the owner-placed assignment; sha256 `50191045…0647d`, both copies identical).
**Repository state at delivery:** branch `master`, HEAD `616b770`, nothing
staged, nothing committed (per assignment §1/§5).

## 0. Terminal state

**K1007-007 INITIAL CORE DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE AUTHORIZED.**

## 1. What was delivered

A bounded, offline, pure C++20 implementation of the first independently
testable slice of the K1007-006 approved architecture (roadmap G1 as scoped
by this assignment):

1. **Catalog eligibility + deterministic selection** (`src/generation/
   eligibility.*`): pure evaluator, one explicit decision record per input
   host, stable reason codes, canonical hostname-ascending order, no
   hardcoded 101 limit, no 1 M☉ placeholder anywhere (missing host mass ⇒
   excluded, never defaulted).
2. **Offline observational input contract** (`src/generation/
   observations.*`): value-state DTOs (Missing / Malformed / Observed,
   with Derived / Estimated / Generated in provenance) over the actual
   pinned K1007-004 snapshot schema; NASA values, unit literals,
   D-ERRSIGN uncertainties, and `scope:external_id:property` source keys
   preserved verbatim; absent ≠ zero.
3. **Pure orbital completion** (`src/generation/completion.*`): draft
   orbits for eligible observed planets — preserve > derive > generate.
   Observed a/e/i verbatim; a-from-P via R-CMP-A2; μ via R-CMP-MU1
   (relative-orbit inversion) falling back to R-CMP-MU2 (parent mass);
   epoch 0 via R-CMP-EP1 (configurable BJD anchor); M0 derived from Tperi
   (R-CMP-M0-1) with propagated sigma + low-quality flag, or generated
   when no anchor exists (period alone never determines phase); missing e
   ⇒ generated e=0 assumption + canonical ω=0, while an OBSERVED e=0
   (Kepler-1007 b) stays an observation and does not force canonical ω;
   Ω always generated, frame `unspecified-completion`; sky vs system-plane
   inclination frames kept strictly separate; uncompletable drafts
   Uncompleted/Blocked with reason codes, never fabricated.
4. **Per-property provenance** (`ElementProvenance`, 8 records per draft):
   class, source keys, reference frame, formula/assumption, uncertainty,
   shape CHECKs; eligibility records carry policy version + basis hash;
   run context carries config identity + seed. Shape-compatible with the
   proposed `orbit_element_provenance` / `catalog_eligibility` DDL —
   tables deliberately NOT created.
5. **Determinism** (`src/generation/rng.hpp`, `canonical.*`): explicit
   subseed derivation (no global RNG/clock), order-independent canonical
   output, pinned canonical-text serialization contract.
6. **Validation / fail-closed** (reuse of existing `db/orbit_rules` R6):
   every draft re-validates; inconsistent μ flagged, never overwritten;
   bad units/malformed/out-of-range values rejected at the right layer.

No production executable was added; the new sources compile only into the
two new test targets. Existing server/importer behavior is unchanged
(only `tests/CMakeLists.txt` touched, additively).

## 2. Requirement coverage (REQ-007-001 … REQ-007-010)

All ten requirements are **VERIFIED by execution evidence** — full
register R001–R029 with per-item actual results in
`assignment-progress.md` §1; full command/result record in
`evidence/verification.md`. Summary:

| REQ | Status | Primary evidence |
|---|---|---|
| REQ-007-001 eligibility + deterministic selection | VERIFIED | `kepler_validation_generation` (reason codes, boundaries, duplicates, ordering, no-placeholder); snapshot 99/2 result |
| REQ-007-002 offline input contract | VERIFIED | adapter state cases (missing ≠ malformed ≠ observed; units; sigma; source keys); no network code |
| REQ-007-003 pure completion | VERIFIED | completion fixtures + snapshot acceptance (213/213 Completed, 0 R6 violations) |
| REQ-007-004 frames + phase | VERIFIED | 89.94° sky verbatim; 6 observed i>90° preserved; Ω generated/unspecified-completion; BJD↔epoch exact round-trips |
| REQ-007-005 per-property provenance | VERIFIED | 8 shape-valid records/draft; mixed classes; run context identity+seed; DDL-compatible vocabulary asserted |
| REQ-007-006 determinism + purity | VERIFIED | double-run + shuffled byte-identical (unit + real snapshot); pinned canonical hashes identical at -O0/-O2 |
| REQ-007-007 validation / fail-closed | VERIFIED | bad-unit Blocked, malformed property rejection, μ flag-not-overwrite, Uncompleted/Blocked reason codes |
| REQ-007-008 conventions/compatibility | VERIFIED | additive-only diff; 8 pre-existing tests green both configs |
| REQ-007-009 tests + reproducible evidence | VERIFIED | 176-check unit suite + 60-check snapshot acceptance; 213/2 measured from real bytes first, then asserted; Debug+Release green; no `assert` |
| REQ-007-010 docs + gate | VERIFIED | all six deliverables present; this report; no staging/commit; STOP issued |

The K1007-006 prediction (213 eligible planet-orbit drafts, 2 excluded
host-mass cases) was **measured from the actual pinned snapshot bytes
before pinning** and confirmed: 213 Completed / 0 Uncompleted / 0 Blocked;
excluded hosts exactly `2MASS J11011926-7732383` and
`2MASS J16262785-2625152` (both `host_mass_unavailable`); their two
planets produce no drafts. Per-property Observed counts: hosts st_mass
99, pl_orbper 197, pl_orbsmax 198, pl_orbeccen 178, pl_orbtper 77,
pl_orbincl 117, pl_bmasse 215 (over 101 hosts / 215 planets).

## 3. Changed files (complete list)

**New — production pure core (`src/generation/`, 11 files):**
`config.hpp`, `rng.hpp`, `orbital_math.hpp`, `observations.hpp`,
`observations.cpp`, `eligibility.hpp`, `eligibility.cpp`, `completion.hpp`,
`completion.cpp`, `canonical.hpp`, `canonical.cpp`.

**New — tests:**
- `tests/test_generation.cpp` — target `kepler_validation_generation`
  (176 checks; always registered; no DB/network/env).
- `tests/test_snapshot_generation.cpp` — target
  `kepler_snapshot_generation_acceptance` (60 checks; re-verifies the
  uncompressed artifact pin itself; offline read-only).
- `tests/snapshot_generation_acceptance.cmake` — CMake script-mode test
  wrapper: verifies the gz pin (sha256 + bytes), decompresses the
  committed artifact into the Git-ignored build tree, verifies the
  uncompressed pin, runs the binary.

**Modified — only one tracked file:**
- `tests/CMakeLists.txt` (+61 lines, purely additive: the two new test
  targets and their registration with explicit TIMEOUT 60/300).

**New — assignment documentation (`assignments/K1007-007/`):**
`assignment.md` (verbatim), `assignment-progress.md`, `contracts.md`,
`evidence/preflight.md`, `evidence/verification.md`, `final-report.md`.

No file outside these paths was created or modified. Pre-existing
owner-placed untracked content (`assignments/K1007-006/`,
`assignments/K1007-007-assignment.md`) untouched.

## 4. Actual commands and results

Run from the repository root (full log in `evidence/verification.md`):

| Command | Result |
|---|---|
| `cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=<SDK>` + `cmake --build build/debug -j` | exit 0 |
| `ctest --test-dir build/debug --output-on-failure` | **10/10 passed** (exit 0, 1.95 s) |
| `cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<SDK>` + `cmake --build build/release -j` | exit 0 |
| `ctest --test-dir build/release --output-on-failure` | **10/10 passed** (exit 0, 0.38 s) |
| `build/debug/tests/kepler_validation_generation` | 176/176 checks, exit 0 |
| `build/debug/tests/kepler_snapshot_generation_acceptance <snapshot>` | 60/60 checks, exit 0 |
| artifact pin: `sha256sum` on gz + `gzip -dc \| sha256sum` | matches committed `.sha256` sidecar and both pinned values |
| negative: truncated snapshot → acceptance binary | exit 1, pin diagnostic (fail closed) |
| negative: mutated golden vector (scratch copy) → unit binary | exit 1, 175/176 (harness reports failures) |
| `-O0` vs `-O2` full-pipeline probe over real snapshot | canonical sha256 identical |
| `git status --short`, `git diff --check` | additive-only; clean (exit 0) |

Toolchain: GCC 15.2.0, CMake 4.2.3, HishaFramework SDK 0.2.1-mariadb
(external; the new pure test targets link no SDK library).

## 5. Deviations from K1007-006 design

Recorded in full in `contracts.md` §6. Material summary: none. Scope
deferrals only — companion/planner stages (roadmap G1 items belonging to
stages 4–5) are out of this assignment's authorized scope (no companion
generation authorized); config JSON serialization deferred to the CLI
phase (identity hash present now); `orbit_element_provenance` /
`catalog_eligibility` tables deliberately not created; run-report JSONL
out of scope.

## 6. Limitations

1. **Same-platform canonical hash pins.** The pinned canonical sha256
   evidence values (drafts `0b27f26b…0a5`, eligibility `d959ce70…6d6`)
   fix seed 20261215, default v1 config, and this platform's IEEE-754
   behavior (verified identical at -O0/-O2; baseline x86-64 target, no
   FMA contraction). Compiler/flag changes affecting FP evaluation
   require re-pinning after owner review.
2. **Analytic screening only.** No N-body stability claim is made
   (REQ-007-007 boundary; restated in `contracts.md`).
3. **No persistence path exists yet** (by assignment design): drafts and
   eligibility decisions are in-memory only; no `--apply`, no writes.
4. The snapshot acceptance test depends on the committed K1007-004
   artifact; if that artifact is ever rotated, the pins in
   `tests/CMakeLists.txt` + `tests/test_snapshot_generation.cpp` must be
   updated together (deliberate fail-closed coupling).

## 7. Unresolved decisions

None material. The Phase 1 contract gate found no conflict with the
owner-approved K1007-006 decisions (OD-1–OD-8, OQ-1–OQ-6 all honored:
`orbit_element_provenance` naming, `catalog_eligibility` naming,
configurable BJD 2450000.0 anchor with explicit time-scale semantics,
ineligible systems excluded while raw observations remain intact).
Deferred (not unresolved): config JSON (de)serialization and the run
report belong to later roadmap phases.

## 8. Blockers and remaining gates

No blockers. The assignment's approval gate is the only remaining gate:
**owner review of this delivery before any database migration, write, or
broader generator work.**

## 9. Precise next-phase proposal (for owner decision — not started)

The natural next slice is roadmap **G2 — Persistence layer (test DB)**,
which consumes exactly the durable-ready contracts delivered here:

1. Owner approval of the new tables (`catalog_eligibility`,
   `orbit_element_provenance`, and belt membership via `belt_members` per
   OD decisions) plus the migration number/contents.
2. `generation/store.{hpp,cpp}`: run lifecycle + per-system atomic apply +
   resume (SDK Transaction; Unknown ⇒ halt; bounded deadlock retry),
   writing the in-memory records produced by this core without changing
   any pure logic here.
3. `generation/run_report.{hpp,cpp}` JSONL report (complementary
   provenance, R10).
4. Integration tests on the owner-authorized development database
   (`kepler1007`): mid-system fault injection ⇒ no partial rows; resume ⇒
   byte-identical completion (the canonical-hash contract from this
   assignment is the resume invariant); double-apply refused;
   completed-run immutable.
5. Gate: owner approval required before any live-database use
   (roadmap G2 gate), and no live apply until G4's separate
   owner authorization.

Alternatives the owner may prefer: a CLI/dry-run preview slice (roadmap
G3, config JSON + live preview) before persistence, or extension of the
pure core (companions, inclination-band calibration) first. No next-phase
work is implemented or scheduled by this assignment.

---

**K1007-007 INITIAL CORE DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE AUTHORIZED.**
