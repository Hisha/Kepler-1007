# K1007-014 — Asteroid Generation Policy

Status: K1007-014 versioned P2 policy of record. Values are reproducible
game-oriented approximations; they are not NASA asteroid observations,
measured mineral compositions, or an N-body stability prediction.

## System evaluation and host selection

Each system in the configured total is evaluated once per run. A terminal
record means either `fields_generated` (including zero fields) or a stable
reason-coded deferral. No planets is not a deferral. A system with no
mass-resolved host is deferred. A one-star system uses that star. A known
binary uses only an explicit component/barycenter hierarchy. An observed
multiple-star system lacking an active, validated binary orbit is deferred;
it is never collapsed to a single-star host.

For each known binary, the relative separation is the sum of the two
component-to-barycenter semimajor axes; component eccentricities must agree
within the configured tolerance. The existing conservative Holman–Wiegert
polynomial approximations from K1007-014B determine S- and P-type critical
radii. The S-type fit is evaluated at mass fraction 0.5 for both components,
which is the conservative edge of the fit's mass-ratio domain and avoids
assuming the same circumprimary fit is exact around the secondary. The P-type
fit uses the supplied smaller-component mass fraction; the
generator validates it against both component masses and the barycenter mass.
Stability margins shrink the S-type zone and expand the P-type inner
boundary. These criteria are clearance filters only, not proofs of long-term
dynamical stability.

## Field occurrence and orbital zone

- A system may produce 0–15 fields. The versioned policy uses an explicit
  discrete distribution with a substantial zero outcome and a long,
  low-probability tail; the typical realization is a few fields or fewer.
  Count selection is independent of target cardinality and input order.
- A field is an elliptical host-relative orbit plus a finite spatial zone:
  semimajor axis `a > 0`, eccentricity in `[0, 0.20)`, inclination in the
  system-plane frame, angular elements in `[0,360)`, epoch `0`, and positive
  host-specific `mu`. Its radial width is a positive fraction of `a`, and its
  angular extent is a proper arc (not a static circular ring). The minimum
  and maximum radius include both orbital eccentricity and radial zone width.
- Candidate zones are sampled from deterministic bounded attempts inside
  single-star or binary stability bounds. They are rejected if they overlap
  the stellar-collision clearance, a same-host planet's periapsis/apapsis
  envelope plus clearance, or another field's envelope. An exhausted
  candidate budget records `candidate_budget_exhausted`; no unsafe candidate
  is forced into the system.
- Supported binary configurations are S-type (component-star frame) and
  P-type (barycenter frame). Missing/inconsistent binary orbital inputs or an
  empty stable interval create an explicit deferred result.

## Resource pockets and mineable nodes

- Every populated field has 1–8 resource pockets. A pocket occupies a bounded
  radial sub-interval and angular arc contained by its parent field.
- P2 resource families are `silicate`, `metallic_iron_nickel`,
  `carbonaceous`, `water_ice`, and `rare_metal_trace`. The host class and
  radial environment bias their game-design weights, but the result is not a
  claim about a measured object's mineralogy or abundance.
- Every populated field contains 10–50 mineable nodes. Nodes are sparse
  gameplay samples of a larger region, not a census of physical asteroids.
  Each node is assigned to exactly one pocket and has a positive bounded
  initial recoverable quantity (kilograms), no greater than the policy
  maximum. Node orbital elements and projected position remain inside the
  pocket's radial and angular bounds.
- Pocket weights and node quantities are versioned, bounded, and included in
  canonical identity. A field cannot be "populated" with zero nodes.

## Stable reasons and confidence

The stable terminal system reasons include `zero_fields`,
`host_missing`, `host_mass_unavailable`, `binary_orbit_missing`,
`binary_orbit_inconsistent`, `unstable_zone_empty`, `invalid_orbit_input`,
and `candidate_budget_exhausted`. `zero_fields` is a valid evaluated outcome;
deferrals are explicit and carry no field definitions. Per-candidate rejects
are recorded in the system canonical decision.

Observed host/orbit inputs remain unchanged. Derived host `mu` is formula
`G * host_mass` with source tier and inputs recorded. All asteroid zone,
pocket and node placements are labeled P2 and retain generator version,
policy/config identity, deterministic seeds, stable source keys and canonical
hashes. No synthetic asteroid input is labeled P0 or P1.

## Determinism

System, field, pocket and node streams use the existing pinned
`mt19937_64`/FNV-1a/splitmix64 machinery with domain-separated stable names.
Each child stream is independent; adding or rejecting another candidate
cannot perturb existing identities. No SQL ID, target count, batch size,
processing order, clock, thread schedule, `std::hash` or mutable node state
participates. Canonical serialization uses fixed field order, escaped stable
keys and shortest-round-trip finite doubles.
