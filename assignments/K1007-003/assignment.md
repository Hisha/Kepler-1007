# K1007-003 — Astronomical Database Foundation

## Owner correction — 2026-12-14 (authoritative where it conflicts below)

The owner corrected the test-environment model for Phase B execution. This
correction supersedes conflicting provisions of this document and of
`phase-b-execution-plan.md`:

1. **`kepler1007` IS the development database.** It is the single target for
   the approved schema application and for the live acceptance suite. There
   is **no separate `kepler1007_test` database, no separate test account, and
   no `.local/database-test.env`**; plan decision D9 and confirmation C2 are
   void.
2. **The production-migration approval gates are obsolete** (D10, the former
   "Checkpoint 5 production apply" gate, and every "production vs isolated
   test" distinction). Applying the approved V001–V003 to `kepler1007`
   through the implemented runner (`kepler1007-schema-migrate`) is an
   authorized step of this assignment.
3. **The live harness targets `.local/database.env` (`KEPLER_DB_*`) and must
   refuse any configured or connected database name other than
   `kepler1007`** (guards inverted from the original design). Default CTest
   remains database-free; the live suite stays an explicit opt-in.
4. **Destructive migration cases never touch the persistent dev schema:**
   checksum-tamper (N19), partial-migration failure (N20), history tamper,
   and table drops are exercised through the deterministic FakeConnection
   harness (`kepler_validation_orbit_rules`). No other database may be
   created without explicit owner approval.
5. **Fixture discipline:** uniquely identified `K1007-TEST-*` fixtures;
   cleanup removes only test-generated rows; schema, migration history, and
   seed data (12 game constants, 5 body types, 3 history rows) are preserved.
6. **Preserved unchanged:** the approved 13-table schema, the P15 and N25
   owner adjudications, the concurrency requirements, the full acceptance
   criteria (P1–P17, N1–N25), migration safety (fail-closed checksums, no
   destructive automatic recovery), credential protection (values never
   displayed or recorded), and all repository restrictions (no staging or
   commits, no K1007-004 work, no unrelated data or database changes).

## Authorization and completion target
Phase A (investigation and proposal) is complete. Phase B is approved by the
owner: Checkpoints 1–2 (implementation + deterministic verification) on
2026-12-14, and — per the correction above — live acceptance testing and the
dev-database schema application against `kepler1007`. The **Phase B
deliverable is an implemented, migrated, tested MariaDB astronomical schema**
actually applied to and verified against the development database `kepler1007`,
not merely a design document.

## Project context
- Kepler-1007 is a C++20 persistent space game built on the **installed** HishaFramework SDK, with MariaDB running locally on Nitro5Laptop.
- K1007-001 established the independent HishaFramework Core consumer (accepted baseline commit `46ab98d`); K1007-002 added database connectivity. **Inspect actual HEAD, worktree, assignment evidence, and source; do not assume K1007-002 has been committed or that its results remain valid.**
- Existing `kepler1007` database currently has no game tables or data according to the owner; verify safely at the appropriate authorized stage. Per the owner correction above, `kepler1007` is the development database and the sole live-test target; uniquely identified, fully cleaned-up test fixtures are authorized there (residue proof required).
- Kepler-1007 is the universe's coordinate origin. The finite playable universe may contain catalog-based and generated systems. Limits currently envisioned: 0–12 planets/system, 0–20 moons/planet, 0–15 asteroid fields/system, with physical-plausibility constraints; do not impose those maxima blindly on imported observed facts.
- Orbits use **Keplerian elliptical mechanics evaluated against persistent elapsed game time**, not historical real-world ephemerides. Positions are calculated on demand, not persisted every tick. Full orbital engine, generator, and NASA import are future assignments.

## Governing instructions and boundaries
1. Read `AGENTS.md`, this assignment, K1007-001 and K1007-002 progress/evidence, `.opencode/skills/hishaframework/SKILL.md`, and applicable engineering/scope skills. Use installed SDK public documentation, headers, targets, and contracts; never producer checkout as a substitute.
2. Maintain `assignments/K1007-003/assignment-progress.md` continuously, with stable requirement IDs, verification methods, observed results, evidence paths, approvals, and handoff state. Never mark unrun checks VERIFIED.
3. Do not access, print, copy, or modify credential values. Preserve `.local/`, `sessions/`, previous assignments, SDK installations, and existing application behavior. Do not stage/commit or perform destructive repository-wide cleanup.
4. **Phase A:** no DDL, DML, migrations, database user/permission/server changes, or application/build/test code edits. Read-only metadata inspection of the live database requires owner approval if it goes beyond previously authorized K1007-002 connectivity verification; ask rather than assume.
5. **Phase B (as corrected above):** schema application in `kepler1007` is authorized — dev database, approved V001–V003 exact plan, applied via `kepler1007-schema-migrate` after a verified-empty precondition. Test inserts use uniquely identified fixtures scoped to test runs with residue proof; destructive/rollback migration cases run only through the deterministic harness (no other database may be created without explicit owner approval). Never assume permission to DROP or overwrite any database.
6. No NASA download/import, procedural generator implementation, orbital position engine, gameplay systems, networking, rendering, station implementation, or simulation runtime loop. No unrelated refactors.

## Required schema capabilities (Phase B acceptance target)
Design and ultimately implement the tables, columns, types, keys, indexes, constraints, and versioned migrations needed for:

**A. System identity and coordinates**
- Stable internal identifiers and distinct catalog identifiers/aliases; unique constraints with defined scope; names; optional source references.
- System origin/position in a declared coordinate frame with declared units, precision, and treatment of unknown or partially known 3D coordinates. Kepler-1007 is the origin without requiring false precision for distant catalog objects.
- Finite universe membership/selection metadata without hardcoding a final number of systems.

**B. Celestial objects and physical properties**
- Common stable celestial-object identity and type, plus appropriate specialized attributes for stars, planets, moons, barycenters, and asteroid fields/belts (or an explicitly justified alternative design).
- Multiple stars, circumstellar and circumbinary bodies, moon/planet hierarchies, barycenters, and future extensibility for stations/structures **without implementing them now**.
- Physically meaningful fields needed by future generation/orbital calculations: masses or gravitational parameters, radii, relevant stellar luminosity/temperature, classifications, densities or derivable quantities, asteroid-field extent/density where appropriate. Distinguish measured, estimated, generated, and unknown values; nullable observations must not be silently treated as zero.
- Object classification and provenance must not require every catalog object to have complete measured data.

**C. Orbit model**
- An orbit has a well-defined orbiting object and gravitational reference (star, planet, barycenter, or modeled equivalent); explicitly model which objects can orbit which parent.
- Game-ready bound Keplerian elements: semi-major axis, eccentricity, inclination, longitude of ascending node, argument of periapsis, mean anomaly at epoch, epoch in a **specified game-time unit**, and enough gravitational information (e.g., mu or masses and documented derivation) to derive mean motion/orbital period. Define angle, distance, mass, time units, coordinate frames, and epoch conventions explicitly.
- Resolve orbital hierarchy deterministically, including nested parent transforms and binary systems; no circular parent chains, self-parenting, cross-system parents, ambiguous orbital owners, or orphaned references. Distinguish SQL-enforceable rules from service-layer validations and verify both.
- No requirement to reproduce historical planetary positions. Store orbital elements, not continuously updated coordinates. Document treatment of non-orbiting roots, unknown observed elements, and how catalog data becomes a **complete game-ready orbit** without corrupting source observations.
- Support a durable simulation-clock **data contract** (epoch/origin, accumulated elapsed game time, scale/version and restart persistence as appropriate), without implementing the ticking runtime. Define exact numeric representation/precision, monotonicity, and restart semantics in Phase A.

**D. Provenance and deterministic generation**
- Source catalog, external object IDs, observation/measurement provenance, units, uncertainty and missing-value handling, source version/ingest identifiers, and conflict/override policy. Preserve source facts separately from game-ready synthesized parameters where necessary.
- Procedural-generation metadata: stable seeds, generator/version identifiers, generation status, provenance, reproducibility policy, and safe coexistence of observed and generated objects. Clarify idempotent generation, later catalog updates, and player-modified state boundaries without building the generator.
- Define constraints and data-access patterns for the proposed 0–12/0–20/0–15 design ranges while keeping generator plausibility rules (e.g., stability, moon count vs planet mass) outside SQL where appropriate.

**E. Operational integrity**
- Versioned, ordered, reviewable, idempotency-aware migrations with an explicit migration-history mechanism, safe failure/partial-application behavior, and documented rollback/recovery policy consistent with MariaDB DDL semantics. No claim that HishaFramework automatically migrates schemas.
- Required foreign keys, unique keys, check constraints where MariaDB enforces them, appropriate indexes for system/object/orbit lookups, nullability, and numeric ranges/precision. Consider referential delete policy and object lifecycle.
- C++ data-access/integration through installed HishaFramework public APIs (minimum operations needed for acceptance, not a speculative ORM). Preserve K1007-001/002 behavior and tests.

## Phase A — investigation and owner-review proposal (AUTHORIZED)
1. Establish actual repo baseline, current branch/HEAD, tracked/untracked changes, existing build/test state, installed SDK and MariaDB server/client versions. Inspect K1007-002 implementation, test isolation, configuration, and evidence; avoid credential disclosure.
2. Inspect actual MariaDB features relevant to proposed DDL (e.g., CHECK enforcement, FK behavior, precision, generated columns, recursive hierarchy strategy, transaction/DDL behavior), without modifying the database. Document any inspection needing new permission.
3. Produce a detailed **entity/relationship design**: table-by-table columns, MariaDB types, units, nullability, defaults, PK/FK/unique/check/indexes, deletion semantics, relationships, and versioned migration order. Explicitly document orbital frames, units, clock contract, barycenter semantics, catalog-vs-game values, provenance, and deterministic generation. Identify assumptions and alternatives requiring owner choice.
4. Specify how to represent observed incomplete orbits vs validated complete game-ready orbits. Provide sample records for a single-star system and a binary system with circumstellar and circumbinary planets, a moon, and an asteroid field; include expected parent/orbit hierarchy. Examples are documentation only in Phase A.
5. Design a minimal C++ API and test harness using installed HishaFramework interfaces. Propose exact files and commands. Preserve existing tests; no need to build a full ORM or generator.
6. Design safe **separate** verification environments: (i) default deterministic tests that need no live database; (ii) opt-in real DB integration tests in an isolated test database, deliberately selected even in live-test builds; (iii) approved schema migration against the actual empty `kepler1007` database. Never run integration tests on the production database. Specify database provisioning/permissions, setup/teardown, credential handling, test labeling, failure cleanup, and proof of no test residue.
7. Specify positive and negative acceptance cases: single/binary systems, barycenter relationships, multiple orbital levels, full orbit persistence/retrieval, restart clock persistence data, source provenance, generated seeds/versions, unknown observations, unique/FK/check failures, self/cyclic/cross-system parent rejection, incomplete game-ready orbit rejection, migration re-run, partial failure/recovery, Debug/Release regression tests, SDK/Connector origin, and no credentials in logs. Where SQL alone cannot reject a case, require tested application-layer validation.
8. Present a migration and rollback/recovery plan, with backup/inspection prerequisites and an explicit approval gate for the production database. State clearly which SQL actions would run, which database(s) they affect, and what is prohibited.
9. Write `assignments/K1007-003/phase-a-proposal.md` and update progress register. **STOP** and ask owner for explicit approval of the design, test database strategy, and production migration. No implementation or DB mutation.

## Phase B — implementation and verification (AUTHORIZED per owner correction)
Phase B executes under the owner correction above:
1. Implement the approved versioned SQL migrations and application-level validations, minimal C++ integration and permanent tests, without unrelated changes.
2. Execute the live acceptance suite against the development database `kepler1007` (env `.local/database.env`; guards require exactly that name). Run migration tests and representative fixture insert/query/reconstruction with uniquely identified fixtures; test rejection paths and cleanup. Record actual SQL/query outcomes and row counts. Verify cleanup removes only test-generated data. Destructive migration cases (N19/N20-class) run only through the deterministic harness — never against the persistent dev schema.
3. Run Debug and Release configure/build/application/default CTest, preserving every existing test. Run the opt-in live integration test separately with explicit database-target confirmation and no accidental execution in unrestricted CTest.
4. Apply the reviewed migrations to `kepler1007` via `kepler1007-schema-migrate` after verifying the precondition (target identity, empty schema), and verify schema version, expected tables/columns/constraints/indexes and **zero synthetic fixture rows**; do not insert catalog/game objects unless separately approved.
5. Verify migration repeatability and safe failure/recovery, SDK origin and Connector/C resolution, protected-file preservation, no secrets in artifacts, `git diff --check`, full tracked/untracked/ignored hygiene, no staging/commits.
6. Record evidence under `assignments/K1007-003/evidence/`, update each requirement with VERIFIED/FAILED/BLOCKED/NOT RUN equivalent, report exact outstanding items, and STOP. Do not start K1007-004.

## Mandatory completion criteria
- [ ] Phase A design and exact Phase B scope approved by owner before code/DDL.
- [ ] Dev-database target and migration plan authorized by the owner correction; no unauthorized DB writes (no other database created or modified).
- [ ] Actual `kepler1007` database has the approved migrated tables/columns/keys/indexes/constraints and recorded migration version; no synthetic fixtures.
- [ ] Single-star, binary-star, circumstellar, circumbinary, planet-moon, asteroid-field and barycenter fixtures pass against the development database with verified cleanup residue.
- [ ] Game-ready Keplerian orbital data can be stored/retrieved without loss of necessary parameters; hierarchy reconstructed unambiguously; units/frames/epoch and persistent game-time metadata documented and tested.
- [ ] Catalog provenance/uncertainty/unknown values and deterministic generation metadata persist correctly and remain distinguishable.
- [ ] Negative integrity cases are actually rejected, including cycles/cross-system references via tested application validation where necessary.
- [ ] Versioned migrations and repeat/failure/recovery cases verified with real MariaDB evidence.
- [ ] C++ HishaFramework integration verified; prior K1007-001/002 behavior/tests remain passing in Debug and Release; default tests never touch live DB.
- [ ] Credential protection, approved scopes, SDK origin, repository hygiene, and evidence register verified; no staging or commits.

**Do not report COMPLETE if the actual approved schema has not been applied to and verified against the development database `kepler1007`.** Report BLOCKED/INCOMPLETE with exact unmet criteria if approvals or safe prerequisites are missing. Never silently waive requirements.

## Deliverables
- `assignments/K1007-003/phase-a-proposal.md` (Phase A)
- `assignments/K1007-003/assignment-progress.md` (maintained throughout)
- Phase B: reviewed versioned migration SQL, minimal C++ integration and permanent tests, live acceptance evidence against `kepler1007`, dev-database schema verification, and `assignments/K1007-003/evidence/`.
