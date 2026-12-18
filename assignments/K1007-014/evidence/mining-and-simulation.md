# K1007-014 — Mining and Simulation Evidence

## Runtime policy and transaction behavior

The runtime service uses `fixed-cooldown-v1`. It stores available kilograms,
available/depleted state, a game-time respawn deadline, policy version and a
monotone state version separately from immutable field/pocket/node
definitions. The V012 cooldown constant is 604,800,000,000 game microseconds
(seven game days).

`MiningStateService::deplete` requires finite positive quantity and
nonnegative game time, locks one node's runtime row, rejects depleted,
unknown and overdrawn nodes, and performs a version- and quantity-guarded
update in one transaction. Exhaustion sets available quantity to zero and
computes the due time with overflow rejection. Partial depletion does not
schedule respawn. `respawn_due` uses caller-supplied game time, stable node-key
order and a caller limit; it restores exactly the immutable initial capacity,
clears the deadline and increments the state version. Retries do not add
quantity twice. No wall clock, background worker, inventory or reward system
is involved.

The opt-in real-MariaDB acceptance exercised depletion, rejected overdraw,
concurrent attempts, due respawn and repeated respawn. It compared canonical
hashes of the affected node, field and pocket before and after the mining
operations; immutable definitions were unchanged. The final state audit found
one runtime row per immutable node and no negative, over-capacity or malformed
depleted-state rows.

## Bounded position projection

`load_node_position` queries one node by `(asteroid_run_id, stable_key)` and
loads at most the configured host-hierarchy depth (default maximum 1,024
orbits); it does not load all fields or nodes in a system/universe. It combines
the node orbit with its host chain in the existing Kepler propagation path.

The real database projection returned finite positions for the same
representative node:

| `game_time_us` | x (m) | y (m) | z (m) |
|---:|---:|---:|---:|
| 0 | 6.5849e9 | 1.82688e11 | 5.64542e9 |
| 64,326,180,000,000 | 7.57064e10 | -1.65437e11 | -1.75212e10 |
| 9,223,372,036,854,775,807 (`INT64_MAX`) | -1.17705e11 | -1.39365e11 | 1.28142e10 |

The live no-persistent-write check also changed a representative runtime row
to depleted inside a transaction, projected that node successfully, rolled
back, and confirmed quantity, state, deadline and version exactly matched the
original values. Thus position evaluation depends on immutable orbital
definition and not on mutable mining availability.

## Universe-loader edge behavior

Permanent `kepler_validation_server_orbits` fixtures now verify:

- a planetless system with a star and no asteroid definitions loads;
- the base loader makes no query to asteroid tables, so zero belts/deferred
  asteroid outcomes do not become startup prerequisites;
- a binary system with unresolved component orbits remains loadable (the
  asteroid generator separately records its host deferral);
- a resolved binary hierarchy with both stellar components orbiting a
  barycenter loads with the correct parent references.

The focused loader/propagation CTest passed in Debug and Release after these
fixtures were added. The full database acceptance also confirmed projection
for a depleted node in a rollback-only transaction.

## Scientific limitations

All asteroid fields, resource families, abundance factors, quantities and
node samples are P2 game-design approximations, not measured asteroid
observations or mineral assays. Stellar and planetary clearances are
conservative filters, not an N-body or long-term stability guarantee. The
timestamp tests establish finite propagation at the required representative
times, not indefinite physical fidelity at extreme uptime.

