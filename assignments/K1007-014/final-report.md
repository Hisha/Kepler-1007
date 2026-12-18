# K1007-014 — Final Report

**Status: PASS — OWNER ACCEPTED 2026-12-18**

K1007-014 is implemented and has passed its required pure-generation, live
MariaDB, runtime mining, full-suite, scale-baseline, two-rebuild and
preservation checks. No files were staged or committed. The existing pre-LIVE
`kepler1007` database is left reconstructed at 1,101 systems.

## What changed

- Added additive migration V012 for versioned asteroid runs/batches,
  per-system terminal outcomes, immutable field/pocket/node definitions and
  separate mutable node runtime state.
- Added a deterministic P2 generator and guarded `kepler1007-asteroids`
  preview/apply path. Each bounded transaction requires the current preview
  hash and records a durable completion checkpoint.
- Added thread-bound depletion/respawn operations and a bounded host-orbit
  position projection without representing asteroid fields as
  `celestial_bodies`.
- Extended the one-command pinned rebuild and canonical dump to include the
  asteroid stage and immutable asteroid outputs.
- Added offline scientific/scale tests, opt-in real MariaDB acceptance, and
  loader fixtures for planetless/no-field and binary/deferred-host systems.
- Documented stage compatibility, P2 policy, schema/apply behavior, runtime
  semantics and the required future-stage rules in `AGENTS.md`.

## Evaluation and generated content

At the target 1,101 run, every system received a terminal asteroid-stage
record: 101 observed systems and 1,000 synthetic systems.

| Source | Evaluated | Generated-field outcomes | Explicit zero fields | Deferred |
|---|---:|---:|---:|---:|
| Observed | 101 | 57 | 25 | 19 |
| Synthetic | 1,000 | 703 | 296 | 1 |
| **Total** | **1,101** | **760** | **321** | **20** |

Observed deferrals were 13 `binary_orbit_missing`, two
`host_mass_unavailable`, and four `invalid_orbit_input`. The synthetic
deferral was `unstable_zone_empty`. Synthetic generated-field outcomes also
recorded candidate-rejection reasons: five field-envelope overlaps, 20
planet/stellar-clearance rejections, and one unstable-zone clearance. These
are recorded decisions, not additional terminal system outcomes.

The 1,698 generated fields used 1,505 single-star, 101 binary S-type and 92
binary P-type host frames. The per-system field count distribution was:

| Fields/system | Systems |
|---:|---:|
| 0 | 341 |
| 1 | 316 |
| 2 | 205 |
| 3 | 116 |
| 4 | 56 |
| 5 | 35 |
| 6 | 15 |
| 7 | 9 |
| 8 | 2 |
| 9 | 4 |
| 10 | 2 |

The realized maximum was 10; the policy permits 0–15, and permanent pure
tests reach the 15-field boundary. There were 7,371 pockets (1–8 per field)
and 51,031 mineable nodes (10–50 per field). All 51,031 immutable nodes had
exactly one runtime-state row.

Resource families are P2 design proxies. Counts and mean initial recoverable
quantity were:

| Resource family | Pockets | Nodes | Mean initial quantity (kg) |
|---|---:|---:|---:|
| Silicate | 2,037 | 13,768 | 31,501,441 |
| Metallic iron/nickel | 1,733 | 12,173 | 31,914,415 |
| Carbonaceous | 1,241 | 8,774 | 31,446,451 |
| Water ice | 1,771 | 12,078 | 32,128,378 |
| Rare-metal trace | 589 | 4,238 | 33,061,787 |

Per-resource minimum/maximum quantities, exact pocket/node distributions,
zero/defer reasons, table allocation and SQL plans are retained in
`evidence/rebuild-1-database-metrics.txt` and
`evidence/pre-rebuild-database-metrics.txt`.

## Runtime and simulation

Runtime state follows `fixed-cooldown-v1`: a fully depleted node becomes
eligible after 604,800,000,000 game microseconds (seven game days), measured
on the supplied simulation game-time axis. A due respawn restores the
immutable initial capacity once. Partial depletion does not schedule
respawn. No wall-clock scheduler, inventory, economy or reward system was
added.

The live database acceptance passed rollback, overdraw and concurrent
depletion checks, due/idempotent respawn, uncertain-commit reconciliation and
concurrent apply serialization. Canonical field/pocket/node hashes remained
unchanged through mining operations. A rollback-only live test also projected
a node while its runtime state was depleted, then verified the original
runtime state was restored.

The bounded position query loads one node and at most 1,024 host-orbit links.
The same representative node returned identical finite positions after both
full rebuilds:

| Game time (µs) | x (m) | y (m) | z (m) |
|---:|---:|---:|---:|
| 0 | 6.5849e9 | 1.82688e11 | 5.64542e9 |
| 64,326,180,000,000 (2 y + 14 d + 23 min) | 7.57064e10 | -1.65437e11 | -1.75212e10 |
| `INT64_MAX` | -1.17705e11 | -1.39365e11 | 1.28142e10 |

Planetless/no-field, unresolved binary-host, resolved barycenter-host and
depleted-node cases remain loadable/projectable. The loader does not require
asteroid rows and no asteroid objects are inserted into the celestial-body
catalog.

## Verification and reproducibility

- Full Debug build and CTest passed; CTest: 25/25 in 89.15 seconds.
- Full Release build and CTest passed; CTest: 25/25 in 13.82 seconds.
- Focused server-orbit loader tests passed in both configurations after adding
  the planetless and binary-host fixtures.
- Pure deterministic generation passed at 101, 1,000, 10,000 and 100,000
  systems, including prefix invariance and batch sizes 1, 7, 64 and 256.
- Real database constraints rejected duplicate natural keys, missing host
  FKs, invalid field widths and negative runtime quantities; all isolated
  probes rolled back.
- CLI missing-approval exited 2 before connecting. Wrong-seed and wrong-policy
  apply attempts against the completed DB exited 5 before writes. A subsequent
  production preview remained complete/idempotent.
- A clean 101-system observed-only DB rebuild passed with 933 bodies, 828
  orbits and 7,679 observations; its asteroid stage evaluated 101 systems and
  generated 108 fields, 482 pockets and 3,431 nodes in two transactions.
- Two independent clean 1,101-system rebuilds each exited 0. Measured wall
  times were 3:07.91 and 3:02.49; reported maximum RSS was 88,880 KiB and
  89,028 KiB. Each completed 18 asteroid batch transactions.
- Both normalized 93,263,787-byte scientific dumps are byte-identical to
  each other and to the captured pre-rebuild completed state:
  `e58a5d2022b6e23da941154ff64a90fea185ad8c10918172c0c01c4ea104717c`.
  Representative positions also compare byte-for-byte.
- V001–V011/NASA/activation/moon/synthetic scientific content was preserved;
  V012 and asteroid data are additive. The preflight-to-rebuild audit found
  all 27 prior science sections unchanged, all 11 prior migration rows, all
  five previous generation-run records and all prior aggregate count keys.
- `git diff --check`, cached diff checks and shell syntax checks passed.
  The credential-pattern audit found no embedded database credentials.

Exact commands, tool versions, logs, canonical dumps and detailed preservation
evidence are in `evidence/verification.md`,
`evidence/database-acceptance.md`, and `evidence/rebuild-comparison.md`.

## Scientific confidence and capacity limits

Asteroid locations, resource families, abundances and mineable quantities are
versioned P2 game-design approximations. Stellar/binary stability and
clearance filters are conservative screening rules, not an N-body or
long-term stability proof. No NASA asteroid observation or measured
mineralogy is claimed.

The largest database scale executed was 1,101 systems (1,000 synthetic); the
largest pure-generation scale was 100,000 systems. One million systems remains
an architectural/configuration target, not a measured throughput claim.

## Owner handoff

The requirement register and evidence are complete. No stage or commit was
created, and no unrelated tracked/untracked work was cleaned or reverted.

**STOP — AWAITING OWNER REVIEW**

## Owner acceptance addendum — 2026-12-18

The owner accepted K1007-014 on 2026-12-18 (acceptance communicated by the
owner in the follow-up instruction). This addendum supersedes the earlier
awaiting-review state only. It does not change or replace any implementation
verification, test result, preservation comparison or limitation documented
above. The accepted work remains unstaged and uncommitted pending the
separately requested repository-baseline approval.

