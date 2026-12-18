# K1007-014 — Generation Dependency and Compatibility

## Existing stage boundary

The retained rebuild pipeline in `tests/rebuild-dev-db.sh` reconstructs
observed systems from the pinned K1007-004 NASA snapshot, persists observed
orbit drafts, replays the approved K1007-012 activation decisions (211 active,
two deferred), and reuses the K1007-013 moon generator. V010 expands the total
system count with immutable synthetic-v1 system/star identities.
K1007-014B adds the separately versioned synthetic-v2 binary/planet/orbit
completion and generated-moon ledgers. The current verified DB has 101
observed systems and 1,000 synthetic systems completed by both V2 stages.

The asteroid stage is a separate V012-backed stage, not part of V010/V011
identity or their hashes. It evaluates each system in stable order, including
an explicit zero or deferred result, and owns its own generator, policy, seed,
run, per-system completion, batch checkpoints and canonical hash. New
procedural systems are appended by V010; applying the asteroid stage again
extends its checkpoint without revisiting or changing completed definitions.
Changing asteroid policy/seed is a conflict, not an overwrite.

## Input and hierarchy composition

- Stable system identity is `systems.internal_designation`; synthetic
  designations are cross-checked against the V010 stable key/ordinal.
- Stable host identity is the host body's natural designation (plus a
  deterministic system-local role for an observed star lacking a component
  designation). Database IDs are relational references only.
- Single-star hosts use the actual star mass, radius and active orbit data.
  Planet orbital envelopes are read-only exclusion constraints.
- A known V2 binary is identified from `synthetic_system_populations`, not
  inferred to be a single star. S-type fields orbit an explicitly identified
  component; P-type fields orbit the stored barycenter. The component
  barycentric orbits determine binary separation/eccentricity and stability
  limits. Inconsistent or missing hierarchy is reason-coded deferred.
- An observed multi-star system without a defensible active binary hierarchy
  is deferred (`binary_orbit_missing`); it is never silently treated as a
  single star. Single observed stars with unavailable mass are deferred.
- Planetless systems remain eligible. The field layer does not depend on
  planets, although available planet orbits constrain candidate clearance.
- Fields, pockets and nodes are separate non-celestial definitions. A bounded
  query/projector loads one requested system and at most a caller-specified
  number of fields/nodes; node positions are evaluated from their stored
  host-relative Keplerian elements and composed through the existing
  hierarchical position stack.

## Protected and additive surfaces

V001–V011, NASA observations/source/provenance, V010 expansion rows, V011
synthetic population/moon rows, all existing celestial bodies and orbits, and
the K1007-012 activation decisions are input-only for this stage. In
particular, the pre-existing V002 `asteroid_field_properties` table is an
empty legacy body-attached shape and is not appropriate for a field that is
not a `celestial_body`; it remains untouched. V012 adds independent run,
batch, system-outcome, field-definition, pocket, node-definition and mutable
runtime-state tables.

The existing SDK-backed `catalog::SdkCatalogConnection` and
`ICatalogConnection` boundary are reused. The pure generator has no database,
network, clock or global RNG dependency. Each database worker owns its own
HishaFramework connection; no connection, transaction or result crosses
threads.

## Rebuild and resume

The one-command pre-LIVE rebuild remains the only destructive rebuild path and
targets only local `kepler1007` after validating every input. Its order is
pinned observed stages → V010 → V011 stellar/planet/orbit completion → V011
generated moons → V012 asteroid completion → final validation. The explicit
asteroid apply tool also operates additively on an already populated V011
database, without a wipe. Runtime mining state is excluded from canonical
generation comparisons and can be reset only by the explicit pre-LIVE rebuild.

At present, 1,101 systems are the verified clean DB scale. The project keeps
1,000,000 as a configured architecture target; no one-million throughput is
claimed.
