# K1007-013 Phase 4 — One-command pre-LIVE reconstruction and two-rebuild comparison

Date: 2026-12-16. Requirement: REQ-013-008 (extend `tests/rebuild-dev-db.sh`
to reproduce the K1007-012 activated baseline AND the K1007-013 moon
generation/apply from an empty local `kepler1007` database; fail closed on
mismatched input hashes, seed, policy or schema; at least two independent
clean rebuilds compared on canonical scientific content, parent
relationships and propagated positions, excluding only non-semantic
IDs/timestamps).

Toolchain: CMake 4.2.3, GCC 15.2.0, HishaFramework SDK 0.2.1-mariadb
(`CMAKE_PREFIX_PATH` in build caches only), MariaDB per `.local/database.env`
(credentials sourced by the script, never printed). Rebuild vehicle built
with `KEPLER_REBUILD_BUILD_DIR=build/release` (default). Target: the existing
local `kepler1007` development database only (pre-LIVE disposable-DB policy,
AGENTS.md); no second database, no network access (pinned local snapshot).

## 1. Script extension (`tests/rebuild-dev-db.sh`)

Added after the K1007-012 post-activation verification (stage `verify-activated`):

| Stage | What it does | Fail-closed gates |
|---|---|---|
| `moon-verify` | `kepler1007-moon-apply` default (read-only verify): re-derives the run identity from the freshly rebuilt DB state (211 activated planet orbits + pinned V001-seeded constants) | exact full-line match required on: generator_key/algorithm_version/policy_version, seed + config_identity, planets/outcomes counts, decision counts (144/43/28), skip reasons (no_stable_slot 24, parent_not_activated 4), total_moons, zero baseline, **batch_hash**, "NO WRITES" marker |
| `moon-apply` | gated transactional apply (`--apply --approved-batch <pinned hash>`); the engine re-checks the gate inside the transaction before any statement | committed status; exact written counts (bodies/orbits/provenance 617, entries/outcomes/warnings 617/215/1959); **zero idempotent skips** on a fresh DB; committed-batch marker |
| `verify-moons` | post-moon golden verification | 828 orbits = 211 planet + 617 moon; 617 bodies/entries/outcomes/warnings; outcome decisions 144/43/28; exactly one `moon-populate` generation run with seed 322947788855, status completed; zero config/policy drift in entries; no orphan/parent violations; **211 planet orbits still bit-match their applied solutions** (no implicit change); deferred candidates still orbitless; NASA tables unchanged (7679/1704/22); 9 migrations |

Pinned identities (source of truth: `evidence/database-acceptance.md` §2/§5,
Phase 1 approved batch): batch_hash
`a17bfaedfabb123e2e887652eac2bf8da17f8df40273cea2bc2e63a8c58a4a31`,
config_identity
`bff014d0a1ebd4ddfec80a313e07a268cf63c8692573d9d2f1febf88899039a1`,
seed `322947788855` (0x4B31303037), generator_key `moon-populate`,
algorithm_version `0.1.0`, policy_version `k1007-moons-v1`.

Two stale V009 inventory spots found and fixed while extending the script
(both would have failed the rebuild against the current 9-migration state):
the stage-6 `schema_migrations:8` hard check → `:9`, and the migration
history printf "8 rows, versions 1-8" → "9 rows, versions 1-9". The
V009 migration pin, the `MIG_COUNT=9` check and the migration loop were
already correct.

## 2. Release build (vehicle for both rebuilds)

- `cmake --build build/release -j 8` → exit 0 (cache already configured
  Release + SDK prefix; new moon targets and Phase 3 hierarchical code
  compiled in).
- `timeout --kill-after=5s 600s ctest --test-dir build/release
  --output-on-failure --timeout 120` → **17/17 PASS**, 0 failed, 5.70 s.

## 3. Two independent clean rebuilds

Each run DROPs and recreates ONLY `kepler1007`, then rebuilds everything
from pinned retained inputs (snapshot CSV + retained .gz artifact, migration
checksum pins V001–V009, pinned orbit batch, pinned K1007-012 decision
artifacts, pinned K1007-013 moon identity). No run depends on the previous
run's database content; no manual SQL; no network.

| Run | Command | Exit | Duration | Log (sha256) |
|---|---|---|---|---|
| 1 | `timeout --kill-after=30s 1800s tests/rebuild-dev-db.sh` | 0 | 16 s | `rebuild-run-1.log` sha256 `d4d63d83672772d8cc4cf0d6b0792bec0ea9d4322fe4bc620a8e3a67e203b92b` |
| 2 | same | 0 | 14 s | `rebuild-run-2.log` sha256 `508bb66d94be79e393b9fd8b153e082b3aad45e455e8fd861c5426c66201dde3` |

(The 1800 s wrapper timeout is deliberately generous for a full DB rebuild;
actual runtime is ~15 s. Both logs retained.)

Both runs completed every stage through `verify-moons` with
`REBUILD OK: kepler1007 rebuilt from pinned inputs, replayed the authorized
K1007-012 activation AND the K1007-013 deterministic moon population`.

Notable deterministic detail: in a clean rebuild the moon generation run
gets `run_id=2` (orbit-generation run is `run_id=1`), versus `run_id=6` in
the Phase 2 database (which carried history from the two failed apply
attempts). `run_id` is a non-semantic auto-increment identifier and is
excluded from all comparisons below.

## 4. Canonical comparison artifacts (captured read-only after each rebuild)

Excluded (non-semantic): `entry_id`, `outcome_id`, `warning_id`,
`body_id`, `parent_body_id`, `generation_run_id`, `system_id`,
`created_at`, `completed_at`, `run_id`. Everything scientific is included:
designations, seeds, canonical hashes, inputs hashes, all orbit elements,
parent relationships (by designation), warning code/severity distribution.

| Artifact | Content (rows) | sha256 (identical for run 1 and run 2) |
|---|---|---|
| `k13-rb1-moons-canonical.tsv` | moon canonical content + parent + elements (617) | `a78bd0e4609af60bbebadbed39e5e593fe551bc0ada969eb99bc6ad6957abf49` |
| `k13-rb1-outcomes-canonical.tsv` | per-planet outcome + decision + reason + inputs_hash (215) | `2f4c0c202398ecd229e6715ed7653bd3ec901c66512ea6be9e9c91085fd524a7` |
| `k13-rb1-warning-dist.tsv` | warning code × severity × count (5 groups) | `f966a554cbc8a8e043831c90859a31ac51ff7707ce8962e139312dc82734248b` |
| `k13-rb1-planet-orbits.tsv` | 211 planet orbits, elements + parent designation (211) | `e52aab9cacbd4c7c7177a025effb137b092eb6ea04b93ba7b00088dfc80c296f` |
| `k13-rb1-orbits-828.tsv` | full 828-orbit dump (tool input; body_ids included — see note) (828) | `7c3f01cd7e1b9b736c4351a9b2b671f15f37557b402f3f122c5da28eb45d18da` |
| `k13-rb1-positions-uptime.tsv` | hierarchical absolute positions at t = 64 282 980 000 000 µs (2y+14d+23min) (828) | `4609c139ca438b20917a61f9dcad65d6236b62a6a88696c950f5a7df24f0e50b` |
| `k13-rb1-positions-t0.tsv` | hierarchical absolute positions at t = 0 (828) | `8caa64cde820496c0c38f730049b53a4854db37c11b29f8d3e7431571bb7aacc` |

Note on body_ids: although excluded from the scientific comparisons, the
`body_id`/`parent_body_id` columns turned out to be deterministic across
clean rebuilds (identical auto-increment allocation from the same import
order), so `k13-rb1-orbits-828.tsv` matches run 2 byte-for-byte including
IDs. The Phase 2-era database (pre-rebuild) has different IDs due to its
apply-attempt history, but its orbit ELEMENTS are byte-identical to these
dumps (verified: `cut -f3-` comparison against
`evidence/k13-orbits-828.tsv` → identical).

Position propagation command (per rebuild, on that rebuild's own dump):

```
build/release/src/kepler1007-orbit-positions --orbits <dump> \
    --game-time-us 64282980000000 --hierarchical   # exit 0, 828 rows
build/release/src/kepler1007-orbit-positions --orbits <dump> \
    --game-time-us 0 --hierarchical                # exit 0, 828 rows
```

## 5. Comparison result

`cmp` of every run-1 vs run-2 artifact (run-2 copies were working copies
under `/tmp/opencode`; they byte-compared identical to the retained run-1
set and are not separately retained — the pairwise-identical hashes above
are the record):

| Artifact | Result |
|---|---|
| moons-canonical | **IDENTICAL** |
| outcomes-canonical | **IDENTICAL** |
| warning-dist | **IDENTICAL** |
| planet-orbits | **IDENTICAL** |
| orbits-828 (incl. body_ids) | **IDENTICAL** |
| positions-uptime | **IDENTICAL** |
| positions-t0 | **IDENTICAL** |

Two independent clean rebuilds reproduce the canonical scientific moon
data, parent relationships, the 211 preserved planetary orbits and the
propagated moon/planet positions **bit-for-bit**.

Warning distribution (identical in both runs, matches D05):
`density_assumed`/`inclination_plane_assumed`/`synthetic_phase` = info × 617
each; `parent_radius_assumed` = warn × 73; `large_satellite_exception` =
warn × 35.

## 6. Gate verification against the rebuilt database (fail-closed checks)

| Check | Command | Result |
|---|---|---|
| wrong approved batch | `kepler1007-moon-apply --apply --approved-batch 0000…0000` | exit **4**, refusal diagnostic, **zero writes** (617 bodies / 617 entries unchanged) |
| idempotent reapply (correct batch, moons already present) | `kepler1007-moon-apply --apply --approved-batch a17bfaed…a31` | exit 0; `bodies/orbits/provenance/entries/outcomes/warnings written=0`; `idempotent skips: moons=617 outcomes=215`; state unchanged (828 orbits, 617 moons, 1 moon run) |

The `moon-verify` identity gates were exercised live in both rebuild runs
(§3 logs): every pinned line matched exactly on the freshly rebuilt state
(zero baseline, 144/43/28 decisions, batch hash reproduction) before the
apply stage wrote anything.

## 7. Final database state (after rebuild 2 + idempotent reapply)

- 828 orbits = 211 planet (bit-matched to applied solutions) + 617 moon.
- 933 bodies = 316 pre-existing + 617 moons; 9 migrations; one committed
  `moon-populate` generation run (seed 322947788855, completed).
- 2 deferred circumbinary candidates still orbitless; NASA tables unchanged.

## 8. Limitations / notes

- The two rebuilds ran sequentially against the same database server using
  the same Release build tree. "Independent" means each run reconstructs
  from an EMPTY database with no reliance on previous state (the script's
  DROP/CREATE + pinned-input contract), which is the reproducibility
  property REQ-013-008 requires. Generation determinism is input-determined
  (pinned snapshot + seed + policy), not build-dependent.
- No third rebuild was run; the requirement is "at least two".
- The rebuild script's own stage logic is exercised by these two runs; the
  moon tool's internal gates (batch refusal, conflict refusal, rollback)
  have separate permanent coverage in `kepler_validation_moon_apply`
  (1826 checks) and Phase 2 evidence.