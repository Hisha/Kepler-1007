# K1007-014B — Schema and Apply Contract

Status: V011 was applied to the authorized local pre-LIVE `kepler1007` DB via
the real migration runner and verified by schema-live CTest. Three clean
target-1,101 rebuilds, a target-101 baseline, live transaction/concurrency
acceptance, and full Debug/Release/integration suites passed. V001–V010 and
their checksums remain protected.

## 1. Run identities and prerequisites

The explicit completion command supports nonmutating preview by default and
requires `--apply --approved-batch <sha256>` for writes. It refuses to open a
write path unless all of the following are true:

1. The configured host and connected database are exactly local
   `127.0.0.1` and `kepler1007`; no remote or second database is accepted.
2. The schema history has the exact known V001–V010 checksums and V011 checksum
   for the code/data version being executed.
3. The V010 expansion is internally consistent: its run/config matches the
   expected v1 identity, `completed_through` matches the mapped systems, each
   ordinal 102…target resolves to exactly one `SYN-<ordinal>` stable key and
   exactly one existing v1 `-A` star.
4. The observed 101-system/source/orbit/moon state matches the preflight
   pinned baseline. The completion stage never writes catalog observations,
   source rows, observed body rows, observed orbit solutions, or observed moon
   rows.
5. Any existing V2 run, checkpoint, batch and system-completion rows reconcile
   exactly. A mismatch fails closed before new writes.

Preview output includes the run/config/seed/schema/source identities,
target/batch parameters, exact candidate counts/outcomes and a SHA-256 batch
identity. Preview performs only read queries and deterministic computation.
The apply argument must match the freshly recomputed hash; mismatch means
zero writes.

## 2. V011 relations

The migration adds V2 tables and indexes and insert-only seeds two missing
blackbody proxy constants into the existing V001 `game_constants` table only
when their keys are absent. It does not update V001–V010 objects or existing
constant values. The apply preflight validates both constants against their
pinned values. All FK references use existing V010/V003 identifiers for
relational integrity, while canonical identity and random streams use stable
natural keys.

### `synthetic_population_runs`

One row per fixed run identity:

- FK to `generation_runs` and `universe_expansions`;
- generator key/version, policy version, unsigned seed and 64-hex config
  identity;
- fixed observed baseline count 101, requested total, contiguous
  `completed_through` ordinal and completed/running status;
- unique run triple and constraints
  `101 <= completed_through <= requested_target <= 1000000`.

The target and operational batch size are not part of config identity or
content. A target increase updates the requested total only after validation;
it never changes an earlier system's output.

### `synthetic_population_batches`

One committed chunk per run, keyed by first ordinal. It stores inclusive
first/last ordinal, row count, canonical batch hash and commit time. Range,
count, hash and uniqueness constraints make checkpoint progression
reconcilable. The batch record and `completed_through` advance are committed
in the same transaction as all chunk content.

### `synthetic_system_populations`

One terminal evaluation per `(run, system)` with unique `(run, ordinal)` and
stable key. Store stable key/ordinal, system seed, outcome (`single`,
`binary_s_type`, `binary_p_type`, or explicit deferred/zero outcome), star and
planet counts, requested planet count, canonical hash and a bounded result
code. A row is inserted only with the full system batch commit; absence means
not evaluated, never an implicit zero.

### `synthetic_body_metadata`

Per v2 generated/annotated body: `body_id` FK, run FK, stable body key,
body seed, role (primary, secondary, barycenter, planet), planet class or
stellar model label, confidence/provenance tier, supplemental luminosity,
spectral/temperature proxy, density/composition proxy where applicable,
source-input hash and canonical hash. This table carries properties that
cannot be added to the existing v1 primary-star row without changing its
versioned content. A primary-star metadata row is explicitly v2-derived and
does not update V010 canonical fields.

### `synthetic_orbit_decisions` and `synthetic_population_warnings`

Each generated orbit candidate has a stable body key, optional body FK when
materialized, optional parent stable key, active/deferred decision, stable
reason code and canonical hash. Active elements are stored in the existing
V003 `orbits` table and validated before insert. Deferred candidates have no
active orbit row. Warnings are keyed by system completion and warning code,
with bounded safe inputs/diagnostics; no free-form wall-clock data enters
identity.

`synthetic_orbit_element_provenance` records all eight generated active-orbit
elements against the existing `orbits` row, with the versioned formula,
reference frame, P2 assumption, stable input JSON and canonical hash. V005 is
for reviewable draft solutions and is not reused for these already-active
generated orbits.

### `synthetic_moon_population_runs` and `synthetic_moon_population_batches`

The moon stage has an independent run/checkpoint linked to the V2 population
run and a distinct `generation_runs` identity (for example
`synthetic-moon-populate` / `1.0.0`). It stores the K1007-013 moon config
identity, seed, requested/completed system ordinal, and overall status.
Per-batch rows store ordinal range, generated-planet/outcome/moon counts and
canonical batch hash.

`synthetic_moon_system_populations` records one terminal moon-stage result
for every V2-completed synthetic system, including systems with no generated
planets. It links the row to the V2 system completion and records planet,
outcome, generated-moon and zero/skipped counts with a canonical hash.

Moon bodies, per-planet outcomes, entries and warnings reuse V009
`celestial_bodies`, `orbits`, `body_provenance`,
`moon_population_outcomes`, `moon_population_entries`, and
`moon_population_warnings`. The generated-moon engine reuses
`generate_moon_population`; it does not implement a competing moon algorithm
or alter the observed K1007-013 run.

## 3. Atomic system/planet apply and recovery

1. Validate config, target, schema and the fixed local DB identity before
   computation or writes.
2. Load at most one configured ordinal batch of V010 system mappings and
   their existing primary-star scientific inputs. No whole-universe material
   is retained.
3. Compute each system independently and canonically. Stable ordering is
   `(system ordinal, stable body key)`.
4. In one transaction per system batch, lock/check the run checkpoint and
   existing natural-key conflicts; insert only additive v2 bodies, metadata,
   generated provenance, active V003 orbits, explicit candidate decisions,
   warnings, per-system completion rows, batch hash and checkpoint.
5. Commit. After a successful commit, release the batch and continue.

Any statement, validation or FK failure rolls back the entire current batch.
A commit result with unknown durability triggers a fresh locked ledger read;
the tool must not replay blindly. Re-entry starts strictly after the last
verified contiguous batch. Every completed system's canonical output is
recomputed and compared when verifying an idempotent rerun; an exact match
writes zero rows. Existing body/orbit without matching v2 metadata/ledger,
duplicate stable keys, incomplete mappings, changed v1 hashes, changed seed,
changed policy or changed constants are conflicts, not adoption cases.

No update/delete operation may target V010 records, the v1 primary star's
physical fields/provenance, observed rows, or pre-existing orbit/moon state.
The only allowed existing-body relation insert is a generated v2 orbit for a
binary primary star, explicitly disclosed by its v2 completion row.

## 4. Chunked generated-moon apply

The moon stage enumerates only generated planets belonging to completed
synthetic-system rows, in stable `(system key, planet key)` order, bounded to
one configured system batch. It constructs `MoonPlanetInput` from generated
planet mass/radius, active parent orbit, parent/component mass, epoch and μ.
S-type host-star planets are eligible. P-type barycenter-hosted planets are
passed with `parent_is_single_star=false`, so the reused pure engine records
`host_hierarchy_ambiguous`. Invalid or deferred parent orbits remain skipped.

For each chunk, the engine calls the existing pure K1007-013 moon generator
with the separate generated-moon config and stable inputs. In one transaction
it verifies or inserts `generation_runs`, per-planet V009 outcomes and the
complete generated moon bundles (body, orbit, provenance, entry and warnings),
the V011 chunk hash, and the checkpoint. Each chunk commits or rolls back as
a unit. A verified identical rerun inserts nothing; an existing designation,
seed, outcome or hash without an exact matching entry is a conflict. The
observed moon run identity/hash and its 617 moon records are never read as
generated output and never rewritten.

## 5. Rebuild and migration integration

`tests/rebuild-dev-db.sh` remains the only clean-rebuild vehicle and continues
to target only local `kepler1007`. Before the drop/create stage it validates
all new target/batch/seed/version inputs. Then it:

1. verifies retained snapshot, metadata, decision pins and V001–V010 hashes;
2. applies V001–V011 through the existing checksum-verifying migration tool;
3. performs observed import, observed orbit apply, authorized activation and
   observed moon verify/apply unchanged;
4. performs V010 synthetic expansion to the configured total;
5. previews and applies V2 stellar/planet completion;
6. previews and applies chunked generated moons;
7. checks observed protected hashes, v1/v2 completion ranges, generated
   bodies/orbits/moons, zero outcomes, warnings, foreign keys, decisions,
   idempotence and final canonical hashes.

The explicit completion CLI must also run against a previously expanded v1
database (including the current 10,000-system state) without a rebuild.
Rebuild comparison uses two independent clean rebuilds at the same manageable
target, normalized content keyed by stable identities, and deterministic
positions; only surrogate IDs and documented write timestamps may be excluded.

## 6. Test and evidence contract

Before any live apply: migration-parser/unit tests and Debug/Release pure tests
must pass. The DB test surface includes migration checksum, wrong target,
wrong approval hash, wrong schema/source/v1 identity, duplicate/missing
mapping, changed seed/policy, duplicate body/orbit, FK and CHECK failures,
batch rollback, commit ambiguity/reconciliation, interruption/resume,
idempotence, concurrent apply, and database connection ownership. Database
tests use only the authorized local DB and prefixed generated data; no second
database is created.

The acceptance evidence must distinguish pure/offline results from actual
local MariaDB runs and record target, schema version, exact commands/exits,
table counts/hashes, transactions, timing, peak RSS and query/index plans.
No million-system throughput claim is implied.
