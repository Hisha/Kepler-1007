# K1007-014B — Final Owner Report

## Outcome

The versioned synthetic star/planet/orbit/moon pipeline is implemented and
verified on the authorized local MariaDB database. The database was left in a
clean, reproducible target-1,101 state, and three independent target-1,101
rebuild dumps match byte-for-byte. The target-101 observed-only baseline also
rebuilt successfully.

## Final database contents

The final local `kepler1007` database contains:

- 1,101 systems: 101 observed plus 1,000 synthetic systems.
- 1,000 V2-completed synthetic systems; all population and moon ledgers are
  `completed_through=1101`, `requested_target=1101`.
- 1,232 stars total: 101 observed, 1,000 existing synthetic primaries and 131
  generated companions. Synthetic architectures are 869 single-star systems,
  78 S-type binaries and 53 P-type binaries, with 131 barycenters.
- 5,653 generated planets, including 12 systems with zero planets; maximum
  realized count is 14 per system, while the supported policy cap is 15.
- 5,922 generated moons. Planet moon outcomes: 2,799 generated, 2,376 valid
  zero-moon and 478 skipped. Skips are 444 `host_hierarchy_ambiguous` and 34
  `no_stable_slot`.
- 12,665 active orbits: 5,864 planetary (211 observed plus 5,653 generated),
  6,539 lunar (617 observed plus 5,922 generated), and 262 binary-component
  orbits.
- The protected 211 activated observed planetary orbits, 617 observed-parent
  moons and two draft orbit candidates remain unchanged.

The generation model is a deterministic, versioned P2 approximation with
bounded placement attempts, reason-coded zero/rejection/deferral outcomes,
stable identities, canonical hashes and persisted provenance. Binary systems
use S-type, P-type or no-stable-zone outcomes; unsupported moon host hierarchy
is explicitly skipped rather than treated as a single-star system.

## Implemented and verified

- Additive V011 schema; V001–V010 remain checksum-identical.
- Pure deterministic stellar, binary, planetary and orbit generation, including
  zero/maximum counts, bounded physical properties, S/P stability, crowded
  orbital-space rejection, unique stable body keys, shuffled order, parallel
  scheduling, target-prefix and batch-size invariance.
- Guarded read-only preview and approved transactional population/moon applies;
  policy/seed conflict rejection, interrupted transaction rollback,
  post-commit resume, idempotence and concurrent apply serialization.
- Reuse of the K1007-013 moon generator, with zero/generated/skipped outcomes,
  parent-relative orbits and retained observed moon data.
- Hierarchical star/barycenter/planet/moon loading and propagation, including
  2 years + 14 days + 23 minutes and negative/large timestamp edge cases.
- Full pinned-input clean rebuild pipeline; clean target 101 and three clean
  target-1,101 builds; final full-dump equality and live protected-state
  comparisons.
- Debug CTest 22/22, Release CTest 22/22, integration CTest 24/24,
  live MariaDB constraints 46/46, and live synthetic failure/resume/concurrency
  acceptance. Exact command and result records are in
  `evidence/verification.md`.
- The compositional completeness rule is recorded in repository `AGENTS.md`.

## Reproducibility and measured limits

- Clean target-101 rebuild: 16.20s wall time, 88,872 KiB maximum RSS; normalized
  dump SHA-256 `1dac587f9bae1116e4a7ecc975002f3bd72dfaafd5f322b6705a35240feb78e8`.
- Clean target-1,101 rebuild: three runs; final run 1:25.05 wall time,
  88,988 KiB maximum RSS. All normalized 58,312,572-byte dumps have SHA-256
  `da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa`.
- The first 1,000 synthetic population/moon canonical hashes remained byte
  identical when growing the target from 1,101 to 1,102.
- Largest pure generator execution: 100,000 systems, batch 64, 8,260 KiB peak
  RSS and 78.9488s on this host. Batch-prefix checks were exercised at 1, 7,
  64 and 256 systems.
- Largest full database execution: 1,101 systems / 1,000 V2-completed
  synthetic systems. No 10,000-system DB run was performed. One million
  systems is a supported design/configuration target, not a measured
  throughput claim.
- The model is not N-body integration and no astrophysical population
  calibration or long-term dynamical stability is claimed.

## Implemented but unverified

- Full database throughput at 10,000 or 1,000,000 systems remains unmeasured;
  the pure 100,000-system run does not establish database or moon throughput.

## Not implemented

- Asteroid fields are not implemented and were not started; they are outside
  this assignment and require the separately authorized successor work.

No staged or committed changes were made. The working tree includes extensive
pre-existing modifications and untracked files from earlier assignments; these
were preserved. No second or remote database was used, and credentials were
not disclosed.

Evidence: `assignment-progress.md`,
`evidence/database-acceptance.md`, `evidence/rebuild-comparison.md`,
`evidence/moon-and-simulation.md`, `evidence/pure-generation.md`, and
`evidence/verification.md`.

**STOP — AWAITING OWNER REVIEW**
