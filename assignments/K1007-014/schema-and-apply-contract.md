# K1007-014 — Schema and Apply Contract

## Additive V012 schema

V001–V011 remain byte- and data-immutable. The next migration is
`V012__asteroid_fields.sql`. The V002 `asteroid_field_properties` table stays
unused and untouched; its required `celestial_body` FK cannot represent the
new non-celestial zone/anchor model.

V012 adds:

- `asteroid_generation_runs`: versioned generator/policy/seed/config identity,
  target count, contiguous completion checkpoint and status.
- `asteroid_generation_batches`: committed stable ordinal ranges, counts,
  canonical batch hash and unique checkpoint edges.
- `asteroid_system_completions`: one row for every evaluated system, stable
  key/ordinal, terminal outcome/reason, field count and canonical hash.
- `asteroid_fields`: immutable host-relative orbital-zone definitions,
  reference-frame/host mode, ellipse elements, zone width/arc, P2 provenance
  and canonical hash.
- `asteroid_resource_pockets`: immutable resource family, bounded radial/arc
  subzone, abundance/quantity bounds, stable pocket key and canonical hash.
- `asteroid_mineable_nodes`: immutable stable node identity, pocket/host
  relationships, host-relative orbit/position inputs, resource type,
  recoverable capacity and canonical hash.
- `asteroid_node_runtime_state`: one mutable row per node with available
  quantity, bounded state, respawn deadline, runtime policy version and
  optimistic version counter. It does not participate in generation hashes.

Every definition FK is `ON DELETE RESTRICT`; stable keys and `(run, ordinal)`
or `(run, stable_key)` uniqueness prevent duplicates. CHECK constraints
enforce hash shapes, finite-domain bounds expressible in MariaDB, field/node
cardinality, orbit ranges, positive quantity and valid outcome shape. Runtime
state is separate and initialized atomically with node definitions.

## Preview and authorization

`kepler1007-asteroids` defaults to read-only preview. Before an apply, the
engine verifies loopback host and `SELECT DATABASE() = kepler1007`, V001–V012
checksum history, pinned observed counts and decisions, V010 mapping and V011
population/moon state consistency, stage seed/policy/config identity, and
checkpoint reconciliation. It enumerates systems in stable observed-first,
then V010-ordinal order. It loads only one configured system batch. Preview
prints the exact candidate batch hash. Writes require `--apply` and a matching
`--approved-batch`; all authorization checks happen before writes.

The stage may run on V011-completed synthetic systems or on the existing V011
database through a separately resumable apply. V1-only known single-star
systems are valid single-star inputs; a multi-star system is never treated as
single without explicit binary classification and a resolvable orbit.
Different seed, policy, source mapping, prior-stage identity, duplicate
natural key, altered completed record or unsafe partial state is a conflict.

## Atomic batch, checkpoint, and recovery

One transaction covers a complete bounded system batch: run resolution/
creation, all candidate system outcomes, field/pocket/node definitions,
runtime-state initializers, batch record and `completed_through` advancement.
Any statement/FK/validation error rolls back the batch. Connections and
transactions remain on their owning thread.

An identical preview/apply against a completed checkpoint recomputes and
validates prior canonical definitions and writes zero rows. An interrupted
uncommitted batch leaves no partial definitions or checkpoint. An uncertain
commit is reconciled by reading and validating the batch/checkpoint on a new
connection before any retry; the tool never blindly replays an unknown commit.
Policy/seed changes create no implicit migration or overwrite: they require a
new versioned run identity and are refused by this assignment's single-run
apply path.

The full normalized comparison dump includes all V012 immutable records by
natural keys and excludes surrogate IDs/timestamps. Runtime state is audited
separately and deliberately excluded from rebuild identity comparisons.

## Validation and query plan

The migration is applied only by `kepler1007-schema-migrate`. DB acceptance
must exercise migration checksum, FK/unique/CHECK failures, wrong DB, wrong
approval/policy/seed, source-stage mismatch, interruption/resume, idempotence,
and concurrent apply. Query paths use `(run, system ordinal)`,
`(host_body_id, stable field key)` and `(field_id, stable node key)` indexes.
An `EXPLAIN` and bounded one-system projection are recorded in evidence.
