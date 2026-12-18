# K1007-014 — Mining State and Respawn Contract

## Immutable definitions and mutable state

Field, pocket and mineable-node rows are immutable P2 generation outputs.
Their stable identities and canonical hashes exclude mutable quantities,
depletion status, game time and runtime policy transitions. A distinct
`asteroid_node_runtime_state` row holds current available kilograms,
`available`/`depleted` status, next eligible game timestamp, policy version
and a monotone version counter. One state row exists per generated node.

## Depletion API

`MiningStateService::deplete(node_key, amount_kg, game_time_us)` requires a
finite positive amount and nonnegative valid game time. In one database
transaction it locks the single runtime row, rejects unknown nodes, depleted
nodes, negative/non-finite amounts and overdraw, then subtracts the amount.
When remaining quantity reaches zero, the node becomes depleted and receives
`next_respawn_game_us = game_time_us + configured_cooldown_us`; overflow is a
fail-closed error. A partial depletion does not schedule a respawn.

The serialization point is `SELECT ... FOR UPDATE`, followed by a guarded
update that includes the old version and available quantity. Concurrent
attempts therefore cannot overdraw. Any failure rolls back; a repeated
request is a new bounded quantity operation, not an implicit replay token.
The API returns the resulting quantity/state/version so callers can reconcile.

## Respawn semantics

Respawn is explicitly requested with a supplied nonnegative **game-time**
value; it does not use wall clock, background workers or real-time scheduling.
One transaction selects due depleted states in stable node-key order, bounded
by a caller limit, locks those rows, restores exactly the immutable node
capacity, clears the deadline, changes state to available and increments the
version. The conditional state/deadline predicate makes concurrent and
repeated invocations idempotent. A repeated call after successful respawn
does not add quantity again.

Cooldown and restoration behavior are versioned in the run/runtime policy:
the initial policy restores a depleted node to its initial recoverable
capacity after a deterministic fixed game-time cooldown. Partial stock is not
regenerated. The deadline must fit signed `BIGINT` game time. The existing
simulation epoch is honored; no wall-time-to-game-time conversion is invented.

## Persistence boundary

Only runtime-state rows can be updated by mining operations. Generation
definitions and all prior NASA/V010/V011 content are read-only. A clean
pre-LIVE rebuild reconstructs definitions and initializes fresh runtime
state; that is distinct from normal runtime persistence. No inventory,
rewards, ships, economy, processing, combat, UI or network protocol is part of
this service.
