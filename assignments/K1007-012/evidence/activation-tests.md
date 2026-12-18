# K1007-012 — Activation test evidence (REQ-012-007, activation subset)

**Project:** Kepler-1007 · **Assignment:** K1007-012 · **Date:** 2026-12-16
**Toolchain:** CMake 4.2.3, GCC 15.2.0, HishaFramework SDK 0.2.1-mariadb.
**Suites:** `kepler_validation_review` (classifier, 109 checks),
`kepler_validation_activation` (gated engine, 242 checks), plus the real
MariaDB acceptance on `kepler1007`. Nothing staged or committed.

## 0. Verdict

**PASS.** The gated activation path is fully exercised offline (242/242
activation checks, 109/109 classifier checks, Debug **and** Release), and the
real-`kepler1007` acceptance committed exactly the owner-authorized result
(211 activated / 2 deferred / 0 rejected, 422 ledger entries) with NASA tables
byte-identical, repeat activation idempotent, and all binding/lifecycle
invariants clean. No test was weakened to obtain these results.

## 1. Scope

This document covers the **activation** portion of REQ-012-007 (scientific
eligibility, review gating, transactional activation, body/frame binding,
authorization, rollback, concurrency, NASA immutability) and the live
MariaDB acceptance. The server-loading and long-time-propagation portions of
REQ-012-007 are covered in `evidence/simulation-tests.md`.

REQ-012-007 requires a clear distinction between fake/offline tests and actual
MariaDB. That distinction is made explicit in §5.

## 2. Offline deterministic suites

Both suites are **always registered**, run in every CTest invocation, and are
fully deterministic: no database, no network, no environment dependency (the
only filesystem reads are retained K1007-012 evidence artifacts supplied as
compile-time paths). Every check is an explicit result inspection — **no
`assert`** — so all checks stay active in Release.

### 2.1 `kepler_validation_review` — 109 checks, 0 failures

Pure offline classifier policy (`src/review/review_policy.hpp`,
dependency-free by construction), testing `scientific-activation-policy.md`
§3–§5. Coverage:

- clean candidate ⇒ `activatable` (EL-OK);
- lifecycle gate (non-draft ⇒ excluded);
- **P3 never activates** (⇒ `Deferred`, EL-P3-DEFERRED) even with otherwise
  perfect elements; **P2 rung flag handling** (OD-4 default: enabled, flagged);
- element presence/range gates; phase traceability (fail-closed);
- **inclination frame honesty** (observed ⇒ sky, generated ⇒ system_plane) —
  the sky-vs-system-plane distinction is never conflated;
- binding gates (no/ambiguous planet, no/ambiguous star,
  **circumbinary-incomplete routing**, single-letter components NOT flagged);
- provenance completeness and **approximate-μ routing** (the three unresolved
  μ diagnostics, WARN-W01-UNRESOLVED);
- warning routing: W-01 subclasses (audit enrichment), W-06, W-05
  informational-only, unknown codes ⇒ review; **warnings NEVER reject**;
- rule precedence (lifecycle > P3 > hard failure > circumbinary > warnings >
  rung) — the D-012-06 ordering, with BIND-CIRCUMBINARY-INCOMPLETE primary
  over W-01;
- determinism (same input ⇒ same classification + codes);
- minimal μ-audit pair scanner.

### 2.2 `kepler_validation_activation` — 242 checks, 0 failures

Exercises the whole gated-activation engine against an **in-memory fake
`ICatalogConnection`** (the K1007-010 FakeApplyConnection pattern), so the
transactional path — authorization gate, statement whitelist, binding
resolution, lifecycle reconciliation, rollback, ledger identities — runs fully
offline. Coverage:

- **authorization gate:** refused *before any connection use* when the operator
  flag or the approved decisions identity is absent/mismatched, and for a
  non-approved / wrong-assignment / wrong-version artifact — zero statements
  issued (verified: the fake sees zero queries and zero executed statements);
- **strict artifact schema:** decisions + review-manifest parsers reject wrong
  key sets, bad hex, unsorted candidates, count mismatches, and filled
  Phase-1 decisions; the gate cross-check (state hash + generator triple +
  two-way candidate agreement) passes on the REAL retained artifacts and fails
  on tampered ones;
- **happy path:** one approved draft activates into `orbits` + both ledger
  entries, the solution flips draft→applied, the batch commits (exactly one
  commit, zero rollbacks, batch/manifest hashes pinned);
- **binding negatives:** unbound subject, ambiguous planet binding, multi-star
  system (BIND-AMBIGUOUS), star-less system, self-host — each a recorded
  conflict, rolled back, **no fabricated barycenter/parent**;
- **lifecycle negatives:** stale `canonical_hash`, non-draft/applied lifecycle
  (manual/review state = manual conflict), orphan/manual pre-existing orbit,
  **P3 NULL-element refusal** (an approve decision over a P3-shaped NULL-element
  solution is refused and rolled back — P3 never activates);
- **idempotence / concurrency reconciliation:** a repeated activation
  reconciles as already-applied (skip) with zero new writes — this also models
  a concurrently-committed batch; tampered orbit content / ledger hash /
  binding after a committed run is a conflict;
- **deferred/rejected decisions touch NOTHING** (no DB write, solution stays
  draft);
- **rollback at every write/query boundary:** fault injection at each Nth
  call leaves zero partial state (pre-begin failure opens nothing; every
  post-begin failure rolls back exactly once and never commits);
- **NASA-immutability statement audit:** the engine's statement log writes
  ONLY `orbit_apply_batches` / `orbits` / `orbit_solutions` /
  `orbit_apply_entries`; protected NASA/provenance/warning/body tables are
  never written; the exact-match 15-literal whitelist refuses everything else.

## 3. REQ-012-007 scenario → coverage map

| REQ-012-007 scenario | Where covered | Result |
|---|---|---|
| P0/P1 (coherent observed / justified derived) | `test_review` (activatable, P1 rung) + `test_activation` (P1 happy path) | PASS |
| P2 allowed (OD-4 enabled, flagged) | `test_review` rung gates | PASS |
| P2 disabled (config) | `test_review` rung-flag handling | PASS |
| P3 refused | `test_review` (P3⇒Deferred) + `test_activation` (P3 NULL refusal + rollback) | PASS |
| Missing phase/epoch | `test_review` element/phase gates (fail-closed) + `test_activation` lifecycle negatives | PASS |
| Frame confusion | `test_review` inclination frame honesty (observed⇒sky, generated⇒system_plane) | PASS |
| Unresolved μ | `test_review` approximate-μ routing (WARN-W01-UNRESOLVED) | PASS |
| Absent/duplicate parent/body | `test_activation` binding negatives (unbound/ambiguous/multi-star/star-less/self) | PASS |
| Wrong DB | CLI gate `SELECT DATABASE()` identity (`src/activation/activate_tool.cpp:321`) + live server-identity checks | PASS |
| Stale manifest | `test_activation` stale `canonical_hash` + tampered-manifest gate cross-check | PASS |
| Absent authorization | `test_activation` AuthorizationRefused before connection | PASS |
| Repeated activation | `test_activation` idempotent skip + live entry 26 idempotence | PASS |
| Manual conflict | `test_activation` manual/review state + orphan/manual pre-existing orbit | PASS |
| Rollback at write boundaries | `test_activation` fault injection at every boundary | PASS |
| Concurrency (thread-bound connections) | `test_activation` concurrent-commit reconciliation (offline) + **live** two concurrent apply processes (`tests/live-db-faults.sh` F3/R051) | PASS |
| NASA immutability | `test_activation` statement audit + live entry 26 before/after byte-identical | PASS |
| Server loading | `test_server_orbits` LOAD-* (see `simulation-tests.md`) | PASS |
| Long-time numerical propagation | `test_server_orbits` PROP-*/GOLD-* uptime (see `simulation-tests.md`) | PASS |

## 4. Live MariaDB acceptance (real `kepler1007`, progress entry 26)

Executed with the Debug build's real `kepler1007-orbit-activate` CLI against
the local development database `kepler1007` (the only database touched;
pre-LIVE, disposable, rebuildable). Credentials supplied only via
`.local/database.env`; no credential value is printed or retained.

- **Pre-run baseline re-verified:** orbits=0, 213 drafts (all `P1_derived`),
  316 bodies, generation batch 1 committed / 2040 entries, migrations=8,
  provenance=1704, observations=7679, warnings=22. NASA-immutability sha256
  captured for `catalog_observations`, `orbit_element_provenance`,
  `orbit_scientific_warnings` **before** the run.
- **Preview:** exit 0; decisions/manifest/state_hash/batch identities match
  the pins; counts 213/211/2/0; **zero database access** (read-only path).
- **Apply:** status **committed**; `batch_hash 401a041d…`; **211 orbits
  activated, 0 skipped, 2 deferred, 0 rejected; 422 ledger entries**; exit 0.
- **Post-state verified:** orbits=211; lifecycle draft=2 / applied=211;
  activation batch_id=2 committed with 422 entries; the remaining drafts are
  exactly the two deferred named cases.
- **NASA immutability:** all three NASA/provenance/warning tables
  **byte-identical before/after** (diff empty).
- **Repeat activation:** 0 activated / 211 skipped / 0 ledger writes / exit 0;
  state unchanged (orbits=211, 1 batch, 422 entries) — idempotent.
- **Invariants:** 0 orbits not bit-matching the source solution, 0
  applied-without-orbit, 0 self-orbits, 0 non-star parents; the 5 activatable
  named cases are bound to single stars; the 2 deferred have no orbit.

## 5. Offline vs. actual-MariaDB distinction (explicit)

- **Offline (fake/offline):** `kepler_validation_review`,
  `kepler_validation_activation`, `kepler_validation_server_orbits` and the
  other always-registered suites run with **no database, no network, no
  environment** — they validate logic, gating, rollback, binding and the
  statement whitelist against in-memory fakes or compile-time fixtures. They
  never touch `kepler1007`.
- **Actual MariaDB:** the entry-26 acceptance above, the gated live scripts
  (`tests/live-db-{persistence,constraints,faults,comparison-dump}.sh`), and
  the clean-rebuild replay (`tests/rebuild-dev-db.sh`) run against the real
  `kepler1007` server (MariaDB 11.8.6). These are opt-in/gated and are the
  only paths that write to a database. The offline suites are the
  deterministic default-test-suite component required by AGENTS.md.

## 6. Commands and observed results

```bash
# build + full suites (Debug and Release), final tree
cmake --build build/debug   -j"$(nproc)"   # exit 0, no warnings
cmake --build build/release -j"$(nproc)"   # exit 0, no warnings
timeout --kill-after=5s 300s ctest --test-dir build/debug   --output-on-failure  # 15/15 passed
timeout --kill-after=5s 300s ctest --test-dir build/release --output-on-failure  # 15/15 passed

# targeted suite binaries (final tree, Release)
./build/release/tests/kepler_validation_review      # 109 checks, 0 failures
./build/release/tests/kepler_validation_activation  # 242 checks, 0 failures
```

Observed: `kepler_validation_review: 109 checks, 0 failures`;
`kepler_validation_activation: 242 checks, 0 failures`; Debug CTest 15/15;
Release CTest 15/15. Live acceptance exit codes and counts as recorded in §4
and progress entry 26.

## 7. Conclusion

Every activation-side REQ-012-007 scenario is covered by a deterministic
offline check and, where it involves real transactional behaviour, by the
actual-`kepler1007` acceptance. The owner-authorized decision artifact
(`activation-decisions-v1.json`, status APPROVED, sha256 `07d8e14d…`) is the
sole source of activation intent; the engine refuses to act without it, and
activates exactly 211 orbits while deferring the 2 circumbinary candidates with
their recorded `BIND-CIRCUMBINARY-INCOMPLETE` blocker. **Activation tests:
PASS.**