# K1007-014B — Generation Dependency and Compatibility Contract

Status: Compatibility contract verified against the clean target-101 and
target-1,101 rebuilds and the live V2 completion acceptance. It does not
authorize changing protected observed science or V001–V010.

## 1. Existing implementation and state

The current reconstruction path is:

1. `tests/rebuild-dev-db.sh` verifies the retained NASA snapshot, metadata,
   decision artifacts and V001–V010 byte hashes before it drops/recreates only
   local `kepler1007`.
2. `kepler1007-schema-migrate` applies ordered migrations; the catalog importer
   selects the pinned 101-system observed fixture and records its NASA
   observations and provenance.
3. Orbit preview/apply writes 213 observed orbital drafts. The authorized
   K1007-012 decision replay activates 211 and leaves two documented
   circumbinary drafts untouched.
4. `kepler1007-moon-apply` verifies and applies the K1007-013 pure moon result
   for 215 observed planets, yielding 617 moons and 617 parent-relative orbits.
5. `kepler1007-universe-expand` calls `universe_generation::apply_expansion`.
   V010 records a versioned expansion, generated system mapping, per-batch
   hash, and `completed_through` checkpoint. It adds one synthetic star per
   system and no planets. Its canonical identity excludes target and batch
   size; v1 content depends on stable `SYN-<ordinal>` key, seed and policy.
6. `kepler1007-server` loads a bounded prefix of systems, bodies and active
   orbits through `server::load_universe`; Kepler propagation and hierarchical
   composition use stored parent IDs only as relational references.

The live pre-change database has 10,000 systems: 101 observed and 9,899
V010-mapped synthetic v1 systems. It has 10,832 bodies (10,000 stars,
215 observed planets, 617 moons), 828 active orbits (211 planetary and
617 lunar), 213 orbit drafts (211 applied and two still draft), and 10
applied migrations. The full scientific-content dump SHA-256 is
`537e3e185ff2afe71e8e95304f16e34112bd8465798d291791a476f8ce393a61`.
The K1007-013 observed moon run remains pinned to batch hash
`a17bfaedfabb123e2e887652eac2bf8da17f8df40273cea2bc2e63a8c58a4a31`.

## 2. Version and identity boundaries

### V010 / synthetic v1 expansion (immutable)

- Keep `universe-expand` 1.0.0, policy `k1007-universe-v1`, its seed,
  configuration identity, V010 rows, existing synthetic system names, and
  canonical star hashes unchanged.
- Never update or replace an existing `universe_system_generation` row or the
  v1-generated primary star's stored mass/radius/temperature/provenance.
- V1 is still the source of stable system identity and ordinal. V2 work is an
  explicit additive completion layer and must not be hidden inside a v1 rerun.

### Synthetic system completion v2

- Add a distinct generator key/version/policy and new durable completion
  records. The run identity includes the configured seed, algorithm/policy
  versions, explicit physical constants, and canonical configuration hash.
- Derive every system stream from the v1 stable system key plus that v2 run
  identity. Do not derive from SQL IDs, target count, batch size, iteration
  order, clock, or scheduling.
- A completion row records an evaluated terminal result even when the outcome
  is zero planets, zero moons later, or a documented deferral. It includes the
  v1 stable key/ordinal, the decision and reason codes, object counts, and a
  canonical science/provenance hash.
- For a binary, the unchanged v1 `-A` star can be explicitly linked into the
  v2 hierarchy by an added barycenter and generated `-B` companion, with
  generated orbit records. This is additive v2 state; it must not rewrite the
  v1 star properties or v1 hash. The v2 completion ledger is the required
  disclosure and conflict boundary.
- A policy/seed/config mismatch against an existing v2 run is a conflict,
  never an overwrite. Operational target/batch changes do not change output
  identity. Expansion first runs V010, then v2 completion resumes the newly
  available v1 system ordinals.

### Generated moons

- Reuse `kepler::moons::generate_moon_population` and its K1007-013
  `MoonConfig`, physical validation, warning codes, and canonical records.
- Keep the observed moon run and all 617 existing moon rows/hashes unchanged.
- Generated planets use a separately versioned, resumable persistence run and
  chunk ledger; they must not be appended to the K1007-013 whole-observed-batch
  identity or conflict with its `generation_runs` parameters.
- Map a single-star/S-type planet to its component-star mass and active
  parent-relative orbit. Map a P-type planet to the barycenter and mark the
  unresolved hierarchy so the existing moon core records its documented
  `host_hierarchy_ambiguous` skip. Do not pass an unsupported barycenter as a
  single-star host.

## 3. Schema and transaction extension points

V001–V010 are protected. The next available migration is V011, subject to
review of the final DDL and the migration runner's checksum behavior. The
additive schema needs to represent:

- a unique v2 run identity and bounded contiguous completion checkpoint;
- per-batch ordinal range and canonical hash;
- per-system evaluation result, outcome counts, stable key and aggregate
  canonical hash;
- generated stellar/planetary attributes not representable without changing
  v1 body content (including class/composition proxies and explicit roles);
- orbit activation/deferral outcomes and stable reason/warning codes; active
  generated Kepler elements continue to use V003 `orbits`;
- a separate chunked moon-completion identity/checkpoint linked to the reused
  K1007-013 moon canonical records.

The system/planet stage commits one bounded system batch atomically: any
additional body rows, provenance, property metadata, active orbits, explicit
deferrals, canonical completion records, batch hash, and checkpoint. A failed
transaction has no partial rows; a lost commit response requires a ledger
read/reconciliation before retry. The moon stage has an independent bounded
batch transaction and checkpoint because moon completion can be resumed
without replaying or mutating system/planet completion.

The V008 observed-orbit activation engine remains unchanged: its decisions
artifact is owner-gated and its statement whitelist protects observed science.
Procedurally generated orbit outcomes are not NASA observations and must be
recorded under the v2 generated-run identity. They may become active V003
orbits only after the v2 engine validates hierarchy and physical constraints;
unsupported candidates are explicitly deferred with reason codes.

## 4. Simulation and rebuild composition

The loader's configured system prefix remains bounded and does not become an
eager whole-universe load. Its current schema projection already loads body
types, optional mass/radius, and active orbit parent/element data. Binary
systems require hierarchical composition to accept a barycenter as a valid
system-frame anchor; component stars orbit that root, while S-type planets
chain through their component star and P-type planets orbit the barycenter.
Moons continue to compose through their planet. Systems without planets,
without moons, or with deferred candidates remain valid.

The rebuild order is: pinned observed import → observed orbit draft/apply →
approved activation → observed moon apply → V010 expansion → V2 stellar/planet
completion → generated-moon completion → final validation. Every rebuild
configuration must be validated before the first destructive DB operation.
V2 resume is also supported on an already-expanded v1 database and must not
require dropping it. Two clean rebuilds at the same manageable target must
match normalized scientific content and propagated-position fixtures.

## 5. Required preservation and mismatch checks

Before any V2 write, the tool must fail closed unless:

- configured host/database identify only local pre-LIVE `kepler1007`;
- the pinned schema/migration history and required V010 run/config are
  consistent;
- each target synthetic system has exactly one valid V010 mapping and the
  existing v1 primary star matches its mapped stable designation;
- observed source, orbit activation/deferred state, and observed moon content
  match their pinned baseline; observed rows are never adopted as generated;
- an existing V2 completion identity and checkpoint agree with the database.

Before/after acceptance compares the observed 101-system and protected NASA,
orbit-decision, and moon canonical state. V2-generated output is compared
separately by stable system key and never folded into the protected K1007-013
moon hash.

## 6. Inspected interfaces and remaining design work

Inspected production surfaces include:

- `src/universe_generation/{universe_generation,universe_apply}.*` and
  `universe_expand_tool.cpp`;
- `src/moons/{config,moon_plan,moon_apply_engine}.*`;
- `src/activation/activation_engine.*` and K1007-012 activation contract;
- V002–V010 body, orbit, provenance, activation, moon, and expansion schema;
- `src/server/universe_loader.*`, `src/sim/universe.hpp`,
  `kepler_propagation.*`, and `hierarchical_positions.cpp`;
- `tests/rebuild-dev-db.sh`, live DB comparison dump, and CTest registration.

This compatibility boundary does not yet implement the stellar/planetary
scientific ranges or V011 DDL. Those are specified in
`stellar-and-planetary-policy.md` and `schema-and-apply-contract.md` before
their implementation.
