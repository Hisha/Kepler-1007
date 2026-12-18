# K1007-014 — Pure Generation Evidence

## Implementation boundary

The pure implementation is `src/asteroids/asteroid_generation.hpp/.cpp`.
It has no database, network, wall-clock, or global-RNG dependency. It consumes
stable system/host/planet keys, explicit constants, seed, policy and
configuration. System, candidate, field, pocket and node streams are
domain-separated through the existing pinned SplitMix64/FNV-1a/`mt19937_64`
helpers. Canonical hashes contain generator/algorithm/policy/seed, input
identity, host/orbit configuration, explicit count/rejection decisions and
immutable field/pocket/node definitions; they exclude SQL IDs and mutable
mining state.

The CTest targets compile these exact production sources directly:

- `kepler_validation_asteroid_generation`: boundary, scientific and negative
  fixtures, including explicit zero and deferred decisions.
- `kepler_validation_asteroid_scale`: streamed prefix generation and batch
  invariance. It retains only one generated system plus digest/count state at
  a time; it does not claim database throughput.

## Debug verification

Commands (each returned exit 0):

```text
timeout --kill-after=5s 600s cmake --build build/debug \
  --target kepler_validation_asteroid_generation kepler_validation_asteroid_scale \
  --parallel 2
timeout --kill-after=5s 360s ctest --test-dir build/debug \
  --output-on-failure --timeout 300 \
  -R '^kepler_validation_asteroid_(generation|scale)$'
timeout --kill-after=5s 360s build/debug/tests/kepler_validation_asteroid_scale
```

Focused CTest result: 2/2 passed; scientific/boundary test 0.04 s, scale
test 38.95 s. The direct scale executable reports:

| Systems | Fields | Nodes | Canonical prefix SHA-256 |
|---:|---:|---:|---|
| 101 | 20 | 217 | `989db4bb7bfc00d98b69acb4bce8c4e0394b7d1246648953b63d4a6767d448e9` |
| 1,000 | 253 | 2,783 | `2098cdb5cd1efeb7dac7d791aca40196cebe035f1cde4de528b0c8668c23a303` |
| 10,000 | 2,494 | 27,472 | `29513ddbef18af299682c8bdec4c7754bc40bf3852aa10b2b00da79c92dec856` |
| 100,000 | 24,953 | 274,355 | `85d8b5e951b9c8e306f4d6b77945d672479f2a2b6cca72445804f7c50efe54e2` |

The independently generated 101- and 1,000-system targets match the
corresponding expanded prefixes. The first 1,000-system digest is identical
for batch partitions 1, 7, 64 and 256:
`2098cdb5cd1efeb7dac7d791aca40196cebe035f1cde4de528b0c8668c23a303`.
Elapsed time was 39.35 s and peak RSS was 4,596 KiB on this environment.
These measurements describe this pure scale fixture only; no million-system
or database-throughput claim is made.

The final Debug rerun after binary-mass consistency and close-binary fixtures
also passed 2/2 (scientific test 0.04 s; scale test 38.83 s). Release
configuration used the installed SDK prefix and MariaDB Connector/C root:

```text
timeout --kill-after=5s 120s cmake -S . -B build/release \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb \
  -DMariaDBConnectorC_ROOT=/home/smithkt/.local/mariadb-connector-c/3.4.11
timeout --kill-after=5s 600s cmake --build build/release \
  --target kepler_validation_asteroid_generation kepler_validation_asteroid_scale \
  --parallel 2
timeout --kill-after=5s 120s ctest --test-dir build/release \
  --output-on-failure --timeout 60 \
  -R '^kepler_validation_asteroid_generation$'
timeout --kill-after=5s 360s ctest --test-dir build/release \
  --output-on-failure --timeout 300 \
  -R '^kepler_validation_asteroid_scale$'
```

Release configure/build succeeded; both tests passed (scientific test 0.01 s,
scale test 5.11 s). Assertions remain active because the test harness uses
explicit checks rather than `assert`.

The permanent scientific test asserts reachable 0- and 15-field outcomes,
exact 10- and 50-node field boundaries, unique stable keys, finite elliptic
elements, pocket radial/angular containment, node orbital radial containment,
resource bounds, no-planet evaluation, S/P host-frame selection, invalid
binary deferral, missing host, narrow stable-zone deferral, planet-envelope
candidate rejection, NaN/Inf constants/config, duplicate identities,
input-order invariance and identical reruns. Database persistence, concurrent
writes, mining and real position projection are verified separately in
`database-acceptance.md` and `mining-and-simulation.md`.

The production CLI target `kepler1007-asteroids` was built in Debug and
Release as part of the full application builds. Its read-only preview was
successfully exercised against the real V012 database at targets 101 and 1,101;
both produced the same first-batch hash before apply. The Release `--help`
path exited 0, and `--apply` without an approved batch exited 2 before
connecting to a database. Full Debug and Release CTest suites subsequently
passed 25/25 each; exact captured logs are
`debug-ctest.log` and `release-ctest.log`.
