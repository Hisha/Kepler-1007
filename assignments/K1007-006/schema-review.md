# K1007-006 — Schema review (REQ-006-001, REQ-006-010)

What the current 13-table schema (migrations V001–V003) supports for
deterministic universe population, verified against the checked-in DDL **and**
the live development database (`evidence/phase-0-preflight.md` R-006-00c:
live `SHOW CREATE TABLE orbits` matches V003 byte-for-byte in structure).

**Revision status (2026-12-15):** revised under the design-revision
assignment (REQ-006-R01…R12). The original "zero schema change" framing
(conflict C06) is **retracted**: R04 (Approach B belts), R07 (companions/
barycenters — assessed sufficient), R08 (eligibility), and R10
(per-element provenance) make concrete DB changes necessary. All proposed
migrations/seed changes are listed exactly in **§6** for future owner
approval; **nothing in §6 is executed by this assignment**, and the app user
remains DML-only (DDL would be a separate owner-gated operation).

## 1. Table inventory and role in population

| table | migration | role for K1007-006 |
|---|---|---|
| `game_constants` | V001 | physics constants for every formula (G, AU, solar/earth/jupiter mass, `moon_mass_kg` = 7.342e22, etc.); generator reads them, never writes |
| `catalog_sources` | V001 | the one pinned snapshot; `body_provenance.source_id` for catalog bodies |
| `generation_runs` | V001 | run lifecycle for generated content (see §2.3) |
| `body_types` | V002 | seeded lookup: star, planet, moon, barycenter, asteroid_field (**no `asteroid`**) |
| `systems` | V002 | 101 systems; positions NULL/'unknown' (D-POSITION) — not needed for orbital population |
| `system_catalog_ids` | V002 | host identity; unchanged by population |
| `celestial_bodies` | V002 | bodies + mass/radius/luminosity/temperature with quality columns (see §2.2) |
| `asteroid_field_properties` | V002 | 1:1 belt radial extent + particle density (see §2.5) |
| `catalog_observations` | V003 | preservation layer; generator reads it, links `derived_from_observation_id`, never writes |
| `orbits` | V003 | the game-ready orbit rows (see §2.1) |
| `body_provenance` | V003 | origin catalog/generated/manual with shape CHECKs (see §2.4) |
| `simulation_clock` | V003 | K1007-005 clock; population sets `epoch_game_us = 0` (D3), clock stays at 0 |
| `schema_migrations` | V001 | 3 applied; no change proposed by this assignment |

## 2. Constraint-level analysis of the load-bearing tables

### 2.1 `orbits` (V003)

- All eight element columns **NOT NULL** with CHECKs: `a > 0`,
  `e ∈ [0, 1)`, `i ∈ [0, 180]`, `Ω, ω, M0 ∈ [0, 360)`, `epoch >= 0`,
  `mu > 0`. Design consequence (K1007-003 §5.7): *an `orbits` row is by
  definition a complete game-ready orbit* — incomplete observed data never
  lands here. The completion methodology (generation-rules §2) exists
  precisely to bridge observed gaps to NOT NULL.
- **Generator invariant:** every produced value must satisfy the CHECK
  ranges (e.g., sampled e < 1 strictly; angles normalized to [0, 360)).
- `mu_source ENUM('catalog_gm','derived_from_parent_mass',
  'derived_from_relative_orbit','generated','estimated')` — covers all three
  mu derivation paths in the design (D2) ~~including the flagged
  solar-mass fallback (`estimated`)~~ **[REVISED R08: the 1 M☉ placeholder
  is prohibited, so `estimated` is currently unused — retained in the enum
  for future documented uses; no enum change needed either way]**.
- `orbit_provenance ENUM('catalog_derived','generated','adjusted','manual')`
  — covers the per-row composition rule R-CMP-PROV (mixed rows resolve to
  `catalog_derived` when any input is observed, `generated` when none is).
  **[REVISED R10 verdict: insufficient as the sole model.** A single ENUM
  cannot express per-element mixed sources, and R10 forbids labeling a
  mixed-source row as wholly observed; the row-level ENUM survives as a
  coarse summary only. The durable per-element model is proposed in §6.3
  (`orbit_element_provenance`; OQ-2). The four-way observed/derived/
  estimated/generated distinction has no home in the current schema.]
- `derived_from_observation_id BIGINT NULL` + FK → `catalog_observations`
  (ON DELETE SET NULL) + index: single link per row. Limitation: a completed
  orbit uses up to ~5 observations (P, a, e, Tperi, i + host mass), but only
  one FK slot exists. ~~Resolution (D6): the FK points at the *dominant*
  observed input; the full input set is recorded in the generation run
  report (file), keyed by run. No schema change.~~ **[REVISED R10: D6's
  report-only resolution is superseded — ephemeral logs may not be the sole
  durable provenance record. The dominant-link FK remains as a fast path;
  per-element source links live in the proposed §6.3 table.]**
- `UNIQUE(body_id)` — each body orbits at most one parent; consistent with
  R1/R2 and with moons (→ planet) and fields (→ star).
- No uncertainty columns — by design (K1007-003 §5.7). Accepted limitation
  D6: uncertainty of observed inputs lives in `catalog_observations`;
  derived/generated orbit values carry no per-element uncertainty in the DB.

### 2.2 `celestial_bodies` (V002)

- `type_key` is a VARCHAR(32) with FK `fk_bodies_type` → `body_types(type_key)`
  (ON DELETE RESTRICT) plus index `idx_bodies_type`. Consequence: an `asteroid`
  type requires the `body_types` seed row to exist **before** any asteroid
  body can be inserted — the FK enforces the DML seed, and the type matrix
  itself is enforced in code (`orbit_rules.hpp` R1). No DDL needed.
- Quality columns: each of mass/radius/luminosity/temperature is paired with
  `ENUM('measured','estimated','generated','unknown')` and CHECKed:
  non-unknown ⇒ value NOT NULL; unknown ⇒ value NULL. Generated bodies can
  carry `mass_quality='generated'` etc. — exactly the REQ-006-004 mapping.
- `UNIQUE(system_id, local_designation)` — generated bodies need deterministic
  unique designations per system (e.g., `Kepler-1007 g`, `… moon-1`,
  `… belt-2/ast-07`); the generator derives them deterministically and the
  CHECK/UNIQUE fails closed on collision.
- Live state: 215 planets all `mass_quality='measured'` (M·sin i caveat
  documented), temperature all NULL/'unknown'; 99/101 stars have mass.

### 2.3 `generation_runs` (V001)

- `UNIQUE(generator_key, generator_version, seed)` — the idempotency anchor:
  the same logical run cannot be created twice.
- `parameters LONGTEXT` + `ck_gen_params_json` (`json_valid`) — stores the
  full generation config hash + input identities (snapshot sha256, manifest
  sha256, constants digest, algorithm version, policy switches).
- `status ENUM('planned','running','completed','failed','abandoned')` —
  completed runs are immutable (K1007-003 §5.10); failed/abandoned runs are
  resumable or re-runnable per the workflow (architecture-proposal §6).
- Gap: no per-system result rows. A run covering 101 systems records its
  outcome in the run row (status) plus a structured run report (file). A
  per-system table would be DDL; not proposed (the file report is sufficient
  and keeps the schema untouched).

### 2.4 `body_provenance` (V003)

- Shape CHECKs (exact, V003 lines 105–110):
  - `catalog` ⇒ `source_id` NOT NULL, `generation_run_id`/`body_seed` NULL;
  - `generated` ⇒ `generation_run_id` + `body_seed` NOT NULL, `source_id` NULL;
  - `manual` ⇒ all NULL.
- `UNIQUE(generation_run_id, body_seed)` — per-body idempotency: the resume
  logic (skip systems whose bodies already exist under this run) is
  enforceable with plain SELECTs; a double-apply fails closed here.
- `notes VARCHAR(255)` — available for a short generation note per body
  (e.g., policy IDs used); full derivation records live in the run report.
- Fit verdict: **complete** for REQ-006-004 generated-body provenance. No
  change.

### 2.5 `asteroid_field_properties` (V002)

- 1:1 with a belt body (`body_id` PK, FK CASCADE): `inner_radius_m > 0`,
  `outer_radius_m > inner_radius_m`, optional `particle_density_per_m3 >= 0`.
- ~~Supports Approach A fully (belt reference orbit + radial extent) and
  Approach C's debris envelope.~~ **[REVISED R04]** With Approach B chosen,
  this table remains the belt-level envelope/density record (a belt's
  reference orbit + radial extent); the per-asteroid structure lives in the
  generic `celestial_bodies` + `orbits` tables plus the proposed
  `belt_members` link (§6.2) — not here. It has **no per-asteroid structure**
  and needs none.

### 2.6 `catalog_observations` (V003)

- Generator is read-only against it. Known limitation (K1007-004 §6.4): no
  unique key on `(source_id, external_object_id, property_key)` — harmless
  for reads; the generator must treat duplicate keys defensively (pick
  deterministically, e.g., lowest `observation_id`) and note it in the run
  report. No change proposed.

## 3. Live-database confirmation

All structures above were confirmed present and matching in the live
development DB (preflight R-006-00c): 13 tables, `orbits` DDL identical to
V003, counts consistent with K1007-004/005 documentation. The app user has
DML-only privileges — consistent with a future generator applying data via
the app path, and with DDL (if ever chosen) being a separate owner-gated
operation.

## 4. Support matrix (REQ-006-010)

Verdict keys: **OK** = supported by current schema + existing code paths;
**CODE** = needs application code only (no DB change); **DML** = needs a
data/seed change (owner-gated, no DDL); **DDL** = needs a schema migration.

| # | population capability | verdict | detail |
|---|---|---|---|
| 1 | Complete observed orbits → `orbits` rows (mixed provenance) | **CODE** | schema fully supports it (2.1); `UniverseStore::apply` has no orbit/provenance write API — generator needs its own transactional store methods (5, below) |
| 2 | Provenance flags for completed orbits (`catalog_derived`/`generated`/`adjusted`) | **OK (coarse) / DDL proposed (R10)** | enum + `derived_from_observation_id` FK exist and remain as the coarse summary; **insufficient alone** under R10 (per-element classes, mixed-source honesty) — proposed `orbit_element_provenance` (§6.3, OQ-2) |
| 3 | Generate additional planets (bodies + orbits + provenance) | **CODE** | `planet` type seeded; `body_provenance` generated shape + run/seed anchor exist |
| 4 | Generate moons (bodies + orbits + provenance) | **CODE** | `moon` type seeded; R1 allows moon→planet |
| 5 | Write `body_provenance` (generated), `generation_runs`, `asteroid_field_properties` | **CODE** | `UniverseStore::apply` exposes only `BodyChange` (no luminosity/temperature/spectral_class fields) and none of these tables; add generator-owned store methods reusing the K1007-003 §6.6 locking discipline (bounded deadlock retry ≤ 3) |
| 6 | Asteroid belts as fields (Approach A) | **SUPERSEDED (R04)** | Approach A is no longer the design; belt body + orbit + `asteroid_field_properties` remain as the belt-site representation under Approach B |
| 7 | Individually persisted asteroids (Approach B — **chosen**, R04) | **DML + DDL proposed + CODE** | seed `asteroid` row into `body_types` (DML, §6.1); `belt_members` link table for unambiguous membership (DDL proposed, §6.2, OQ-1); extend `orbit_rules.hpp` R1 matrix (asteroid→star/barycenter) + config-driven limits; `celestial_bodies`/`orbits` are generic — no other DDL |
| 8 | Persistent mining locations over broader debris (Approach C) | **DDL + CODE** | no table or concept exists for mining locations; would need a new table (owner decision, not proposed here) |
| 9 | Per-system generation results in DB | **CODE (file report)** | `generation_runs` row + structured run report file; a per-system table would be DDL — not needed |
| 10 | Uncertainty on derived/generated orbit elements | **gap (DDL proposed)** | K1007-003 §5.7 design keeps uncertainty out of `orbits`; R10 requires recording uncertainty/assumptions — interim: run report + observations; proposed per-element uncertainty columns in §6.3 (OQ-2) |
| 11 | Count limits 15 planets / 20 moons **per planet** / 10 belts / 50 asteroids per belt | **CODE** | owner-confirmed semantics (R06). `orbit_rules.hpp` `Limits{12, 20, 15}` are per-system and **conflict** (conflict C05): make limits config-driven with assignment semantics (planets/system, moons/planet, belts/system, asteroids/belt); R1/R6 validation updated; over-cap observed behavior defined (generation-rules §3/§4) |
| 12 | Idempotent re-run / resume | **OK** | `uq_generation_run_triple` + `uq_prov_run_seed` + completed-run immutability (K1007-003 §5.10) support reject-or-resume with plain SELECTs |
| 13 | Epoch convention (`epoch_game_us = 0`) | **OK** | `ck_orbit_epoch` allows 0; D3 |
| 14 | Galactic/system positions | **out of scope** | systems positions NULL/'unknown' (D-POSITION); orbital population needs none |
| 15 | Secondary stars for 15 multi-star systems (**[REVISED R07]** — generation required, deferral superseded) | **CODE (schema OK)** | no secondary data in source ⇒ generated companions (stage 4). Existing schema supports the hierarchy: `barycenter` type seeded; R1 allows star→barycenter; companion = `star` body with `mass_quality='generated'` + `body_provenance origin='generated'`; S-type/P-type orbits need no schema change. Gap: hierarchical triples need an R1 extension (barycenter→barycenter) — **code**, not DDL (OQ-3). Stability screening: Holman & Wiegert (1999) |
| 16 | Catalog eligibility records (R08) | **DDL proposed** | exclusions must be durable and queryable, not report-only: proposed `catalog_eligibility` table (§6.4); interim: run report + preview artifact |

### 4.1 What works with zero changes — **[REVISED: scope retracted]**

~~Belt Approach A persistence, all provenance enums and shape CHECKs, the run
idempotency anchors, observation preservation links, quality columns on
generated bodies, and every CHECK range the generation rules must honor.~~

The original claim that population needs "zero schema change" (final-report
§1, conflict C06) is **retracted**: under R04/R08/R10 the design requires the
DML seed (§6.1) and three proposed DDL additions (§6.2–§6.4), all owner-gated.
What still works unchanged: the run idempotency anchors
(`uq_generation_run_triple`, `uq_prov_run_seed`), observation preservation
links, quality columns on generated bodies, `body_provenance` generated
shape, barycenter/companion support (§4 row 15), and every CHECK range the
generation rules must honor.

### 4.2 Code-only change list (no DB change) — **[REVISED]**

1. Generator-owned transactional store methods (bodies, orbits,
   body_provenance-generated, generation_runs lifecycle,
   asteroid_field_properties, and — when approved — belt_members,
   orbit_element_provenance, catalog_eligibility writes) following the SDK
   Transaction contract (single-level; `CommitOutcome::Unknown` ⇒ halt, no
   auto-retry).
2. `orbit_rules.hpp`: config-driven `Limits` with assignment semantics
   (planets per system 15; moons **per planet** 20; belts per system 10;
   asteroids **per belt** 50) — R06; R1 matrix extended with `asteroid →
   star/barycenter` (Approach B) and, if OQ-3 chooses hierarchical-triple
   support, `barycenter → barycenter`; over-cap behavior per generation-
   rules §3/§4.
3. Deterministic designation allocator (UNIQUE-safe, collision fails
   closed), including internal generated-companion designations (OQ-5).
4. Eligibility stage (`generation/eligibility.hpp`) and companion stage
   (`generation/companion.hpp`) — pure, per architecture-proposal §1–§2.

### 4.3 Data/DDL change list (owner-gated — **[REVISED**: no longer
"only if the owner chooses Approach C"; Approach B, R08, and R10 make these
the design's actual requirements)

Exact proposed statements in §6:

- **DML:** `asteroid` body_types seed (§6.1) — required by R04.
- **DDL proposed:** `belt_members` (§6.2, OQ-1); `orbit_element_provenance`
  (§6.3, OQ-2); `catalog_eligibility` (§6.4). None executed; each is a
  future owner-approved migration.
- **DDL not proposed:** Approach C mining-location table (C is not the
  chosen design; recorded for completeness only).

## 5. Unresolved items surfaced (not invented) — **[REVISED]**

- Per-row multi-observation linkage (2.1) — ~~resolved by D6 convention~~
  **reopened by R10**: D6's report-only resolution is insufficient; the
  proposed `orbit_element_provenance` table (§6.3) is the durable answer
  (OQ-2).
- `catalog_observations` duplicate-key defensiveness (2.6) — generator
  policy; no schema change.
- ~~OD-6 limit semantics (moons per planet vs per system) is an owner
  decision~~ **Resolved 2026-12-15 by R06**: per-planet moons, config-driven
  limits, over-cap behavior defined (generation-rules §3/§4); the
  `Limits{12,20,15}` code conflict is item 2 of §4.2.
- New owner questions raised by the revision: OQ-1 (belt-membership
  mechanism), OQ-2 (provenance persistence model), OQ-3 (hierarchical
  triples), OQ-5 (companion naming), OQ-6 (eligibility gating of
  completion) — `assignment-progress.md` Part II §8.

## 6. Proposed migrations and seed changes (future approval — nothing executed)

**[NEW]** Exact proposed statements for the changes §4 identifies. These are
design proposals for a future owner-approved implementation assignment; this
revision executes none of them. They follow the repository's migration
conventions (numbered `V00N__*.sql`, `INSERT … ON DUPLICATE KEY UPDATE` for
seeds, CHECK-based shape discipline as in V002/V003, `ENGINE=InnoDB`).

### 6.1 Seed addition (DML) — `asteroid` body type (required by R04)

```sql
-- V004 candidate: body_types seed (same pattern as V002 seeds)
INSERT INTO body_types (type_key, display_name, description, seeded_in_version)
VALUES ('asteroid', 'Asteroid',
        'An individually persisted minor body in an asteroid belt', 4)
ON DUPLICATE KEY UPDATE display_name = VALUES(display_name);
```

Prerequisite for any `asteroid`-type body insert (FK `fk_bodies_type`,
ON DELETE RESTRICT). Paired code change: R1 matrix extension (§4.2 item 2).

### 6.2 DDL — `belt_members` (belt membership under Approach B; OQ-1)

```sql
-- V005 candidate: unambiguous belt membership for individually persisted asteroids
CREATE TABLE belt_members (
    belt_body_id     BIGINT UNSIGNED NOT NULL,
    asteroid_body_id BIGINT UNSIGNED NOT NULL,
    slot_index       SMALLINT UNSIGNED NOT NULL,   -- stable enumeration 0..49
    PRIMARY KEY (belt_body_id, asteroid_body_id),
    UNIQUE KEY uq_belt_member_slot (belt_body_id, slot_index),
    CONSTRAINT fk_bm_belt FOREIGN KEY (belt_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE CASCADE,
    CONSTRAINT fk_bm_ast  FOREIGN KEY (asteroid_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE CASCADE,
    CONSTRAINT ck_bm_slot CHECK (slot_index < 50)
) ENGINE=InnoDB;
```

Design properties: membership survives belt motion (it references body ids,
not positions); each asteroid belongs to exactly one belt (PK direction +
UNIQUE slot); 0–50 asteroids/belt enforced by `ck_bm_slot` + planner; belt
deletion cascades membership only (asteroid rows themselves are removed by
the generator's own authorized operations, never by cascade silently —
cascade here is the DB-level guarantee that no orphan membership survives).
Alternatives considered: designation-convention-only (zero DDL, rejected —
fragile parsing, no enforcement); asteroid orbit parent = belt body
(rejected — conflates membership with dynamical parentage; breaks mu
semantics, §4 row 7 note).

### 6.3 DDL — `orbit_element_provenance` (durable per-property provenance; R10, OQ-2)

```sql
-- V006 candidate: per-element provenance for orbits (R10)
CREATE TABLE orbit_element_provenance (
    orbit_id             BIGINT UNSIGNED NOT NULL,
    element_key          ENUM('semi_major_axis_m','eccentricity','inclination_deg',
                              'lon_asc_node_deg','arg_periapsis_deg',
                              'mean_anomaly_at_epoch_deg','epoch_game_us','mu_m3_s2')
                         NOT NULL,
    provenance_class     ENUM('observed','derived','estimated','generated') NOT NULL,
    source_observation_id BIGINT UNSIGNED NULL,     -- required when observed
    formula_id           VARCHAR(64) NULL,          -- required when derived (e.g., 'R-CMP-A2', 'kepler3-relative-orbit')
    reference_frame      ENUM('sky','system_plane','unspecified-completion') NULL,
    assumption_note      VARCHAR(255) NULL,         -- e.g., 'circular assumption; canonical omega=0'
    uncertainty_double   DOUBLE NULL,
    uncertainty_kind     VARCHAR(32) NULL,
    PRIMARY KEY (orbit_id, element_key),
    CONSTRAINT fk_oep_orbit FOREIGN KEY (orbit_id)
        REFERENCES orbits (orbit_id) ON DELETE CASCADE,
    CONSTRAINT fk_oep_obs FOREIGN KEY (source_observation_id)
        REFERENCES catalog_observations (observation_id) ON DELETE SET NULL,
    CONSTRAINT ck_oep_observed CHECK (provenance_class <> 'observed'
                                      OR source_observation_id IS NOT NULL),
    CONSTRAINT ck_oep_derived  CHECK (provenance_class <> 'derived'
                                      OR formula_id IS NOT NULL),
    CONSTRAINT ck_oep_generated CHECK (provenance_class IN ('observed','derived')
                                       OR (source_observation_id IS NULL
                                           AND formula_id IS NULL))
) ENGINE=InnoDB;
```

Design properties: the four-way observed/derived/estimated/generated
distinction (R10) is per element, so mixed-source rows are structurally
never labeled wholly observed; reference frames recorded per element
(R02); seed/generator-version linkage is inherited from the body's
`body_provenance` (generation_run_id, body_seed) and
`generation_runs.parameters` — not duplicated. Shape CHECKs mirror the
`body_provenance` discipline. Interim (pre-migration) behavior is documented
in generation-rules R-CMP-PROV (revised): run report + row ENUM.

### 6.4 DDL — `catalog_eligibility` (R08 exclusion records)

```sql
-- V007 candidate: durable, queryable eligibility decisions (R08)
CREATE TABLE catalog_eligibility (
    system_id    BIGINT UNSIGNED NOT NULL,
    decision     ENUM('eligible','excluded') NOT NULL,
    reason_code  VARCHAR(64) NULL,        -- e.g., 'host_mass_unavailable'
    reason_detail VARCHAR(255) NULL,
    basis_hash   CHAR(64) NOT NULL,       -- sha256 of the observation basis evaluated
    generation_run_id BIGINT UNSIGNED NULL,
    updated_at   DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (system_id),
    CONSTRAINT fk_ce_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE CASCADE,
    CONSTRAINT fk_ce_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE SET NULL,
    CONSTRAINT ck_ce_shape CHECK (decision <> 'excluded'
                                  OR (reason_code IS NOT NULL AND basis_hash IS NOT NULL))
) ENGINE=InnoDB;
```

Design properties: exclusions are queryable without parsing run reports
(R08/R10); deterministic re-evaluation replaces rows by basis hash; the
current 2 mass-less-host exclusions are the first rows this table would
hold. The table records eligibility *decisions*, never modifies
`celestial_bodies` or `catalog_observations` (NASA data untouched).

### 6.5 What is deliberately NOT proposed

- No change to `orbits` CHECKs or element columns (frames fit existing
  ranges; R-STB-04 normalization covers generation).
- No change to `catalog_observations` (preservation layer; read-only).
- No `simulation_clock` change (epoch convention lives in config).
- No mining-location table (Approach C not chosen).
- No DDL for companion stars/barycenters (§4 row 15: existing structures
  suffice; only code extends R1 if OQ-3 chooses triples).
