# K1007-004 — Catalog Mapping and 101-System Selection

Status: Phase A design (final). Implementation follows this document; any
deviation is recorded in `assignment-progress.md` before code changes.

Authorities: `assignment.md` (K1007-004), migrations V001–V003 (checked-in
DDL is the schema authority), installed HishaFramework 0.2.1-mariadb SDK.

## 1. Scope

Acquire NASA Exoplanet Archive `pscomppars` (Planetary Systems Composite
Parameters) via the official IVOA TAP sync service; select Kepler-1007 +
exactly 100 other distinct confirmed host systems; import every confirmed
planet of the selected systems plus host-star and system parameters into the
existing `kepler1007` schema **without schema changes, without fabricated
game-ready values, and without touching `orbits`**.

## 2. Source representation (decision D-TABLE)

| Property | `ps` | `pscomppars` (chosen) |
|---|---|---|
| Row multiplicity | one row per (planet, literature reference) — 40,428 rows, ~6× duplication | exactly one row per confirmed planet — 6,477 rows (measured 2026-12-14) |
| Values | reference-specific | archive composite (preferred) values with `*_err1`/`*_err2` bounds and `*_reflink` provenance per value |
| `default_flag` | present (marks archive default) | not present (not needed: single row per planet) |
| Confirmed-only | yes | yes (candidate tables are separate archive holdings) |

`pscomppars` is the correct representation of composite values for import;
`ps` would duplicate planets and mix reference-specific rows. Reference-level
provenance is preserved per value via the `*_reflink` columns (mapped to
`catalog_observations`). The `pl_orbsys` column does not exist in either
table (verified against TAP_SCHEMA 2026-12-14).

### 2.1 Observed source semantics (evidence-backed, 2026-12-14)

- **Uncertainty convention**: `*_err1` holds the positive (upper) 1σ value,
  `*_err2` the negative (lower) 1σ value. Verified: Kepler-1007 b row
  (`pl_orbpererr1=+9.325e-6`, `pl_orbpererr2=-9.325e-6`) and a whole-table
  scan: 0 rows with `pl_orbpererr1<0`, `pl_orbpererr2>0`, same for
  `pl_rade*`, `pl_bmasse*`. Mapping stores `err1` as `uncertainty_double`
  (kind `sigma`); an asymmetric `err2` is preserved as a separate reported
  observation (`<col>_err2`, signed as reported) only when
  `|err1| != |err2|`.
- **Planet designations**: 6,424 of 6,477 rows end with a lowercase letter
  suffix ("Host b/c/…"); 53 rows use `.01`-style designations (TOI/KOI
  objects not yet letter-named). Full `pl_name` is therefore used as the
  planet designation (no suffix parsing).
- **Cross-identification rows exist**: e.g. `hostname='HD 108236'` with
  `pl_name='TOI-1233.01'`, and `hostname='Kepler-974'` with
  `pl_name='KOI-1843.03'`. The `hostname` column remains the authoritative
  system identity; such rows are kept with a manifest note (and trigger the
  alias-collision rule in §4.2 if the planet's base designation is itself a
  distinct hostname).
- **`pl_orbtper` values** are full BJD (observed range ≈ 2.44e6–2.46e6),
  unit recorded as `BJD`.
- **`sy_snum >= 2`** (multi-star hosts): 435 distinct hostnames — enough for
  the multi-star selection tier without special-casing.
- **Multi-planet maxima**: KOI-351 (8 confirmed planets), 55 Cnc (7).
- **`dec_reflink` does not exist** (only `ra_reflink`); dec observations
  carry no reflink. `raerr1`/`decerr1` do not exist.
- **Provider incident (compliance-relevant)**: during investigation a burst
  of exploratory queries triggered a Cloudflare block (HTTP 403) on
  2026-12-14. No evasion attempted; live access paused per
  `provider-access-and-scaling.md` §4. The production pattern (2 serial,
  cached requests per run) is far below the investigated burst.

## 3. Pinned snapshot definition

- Endpoint: TAP sync (`provider-access-and-scaling.md` §1).
- Pre-count query (drift detection): `select count(*) from pscomppars`.
- Data query (single line, ASCII, percent-encoded by the client; explicit
  column list; stable total order):

```
select hostname,pl_name,disc_year,discoverymethod,disc_facility,sy_snum,sy_pnum,ra,dec,sy_dist,sy_disterr1,sy_disterr2,sy_plx,sy_plxerr1,sy_plxerr2,st_teff,st_tefferr1,st_tefferr2,st_mass,st_masserr1,st_masserr2,st_rad,st_raderr1,st_raderr2,st_spectype,st_lum,st_lumerr1,st_lumerr2,st_met,st_meterr1,st_meterr2,pl_orbper,pl_orbpererr1,pl_orbpererr2,pl_orbsmax,pl_orbsmaxerr1,pl_orbsmaxerr2,pl_orbeccen,pl_orbeccenerr1,pl_orbeccenerr2,pl_orbtper,pl_orbtpererr1,pl_orbtpererr2,pl_orbincl,pl_orbinclerr1,pl_orbinclerr2,pl_rade,pl_radeerr1,pl_radeerr2,pl_bmasse,pl_bmasseerr1,pl_bmasseerr2,pl_eqt,pl_eqterr1,pl_eqterr2,pl_controv_flag,ra_reflink,sy_dist_reflink,sy_plx_reflink,st_teff_reflink,st_mass_reflink,st_rad_reflink,st_spectype_reflink,st_lum_reflink,st_met_reflink,pl_orbper_reflink,pl_orbsmax_reflink,pl_orbeccen_reflink,pl_orbtper_reflink,pl_orbincl_reflink,pl_rade_reflink,pl_bmasse_reflink,pl_eqt_reflink from pscomppars order by pl_name asc
```

- Validation (fail closed, assignment §5.1): CSV parses as RFC 4180 with
  exact header match; row count == pre-count; `pl_name` unique (total
  order); `hostname`/`pl_name` non-empty; no unexpected trailing columns.
  Any mismatch aborts the run (inconsistent snapshot).
- Cache metadata (URL, query, retrieval UTC timestamp, SHA-256, byte count,
  row count) makes the snapshot re-buildable and pinned; the retrieval
  timestamp becomes `catalog_sources.catalog_version`
  (format `YYYYMMDDTHHMMSSZ`).

## 4. Deterministic 101-system selection

### 4.1 Identity model

- A **host system** = one distinct `hostname` class in the snapshot. Systems
  are counted, never planets or star aliases (assignment §3).
- Slot 0 is reserved for `Kepler-1007` (must exist in the snapshot, else
  fail closed — assignment §3).
- Planet membership of a selected system = **all** snapshot rows with that
  `hostname` (pscomppars is confirmed-only), per the pinned snapshot.

### 4.2 Rejection rules (deterministic; every rejection recorded with reason)

Evaluated per host class; a rejected class is replaced deterministically by
the next eligible host (§4.3). Reasons are logged to
`evidence/selection-rejections.csv`.

| ID | Rule | Reason string |
|---|---|---|
| R1 | Row has empty `hostname` or `pl_name` | `missing_identity` (row-level reject) |
| R2 | `hostname` non-ASCII (target column is `ascii`) | `non_ascii_designation` |
| R3 | Two distinct raw hostnames equal after lowercasing+trimming | `identity_collision` (both classes rejected) |
| R4 | Hostname's last whitespace-separated token is a single letter `b`–`z` **and** there is planet-designation evidence: the hostname appears somewhere as a `pl_name` in the snapshot, or the final token is lower-case. An upper-case final token without a `pl_name` collision is the stellar-component convention (`16 Cyg B`, `GJ 667 C`, `55 Cnc B`) and is **accepted**. *Corrective review K1007-004: the shape check alone wrongly rejected 23 genuine stellar components; capitalization alone is not sufficient, hence the independent `pl_name` evidence check. A misclassified planet designation written upper-case is undetectable from the data — documented fail-open.* | `planet_suffix_as_hostname` |
| R5 | A row's `pl_name` contains `.` whose base (prefix before first `.`) differs from `hostname` AND the base exists as a distinct `hostname` (same real system possibly double-counted under two names) | `alias_collision` (both classes rejected) |
| R6 | Host class has inconsistent `sy_snum` across its rows | `inconsistent_system_composition` |
| R7 | Host class has inconsistent host-star parameters (`st_teff`, `st_mass`, `st_rad`, `st_lum`, `st_spectype` — byte comparison of reported strings; all-empty counts as consistent) across its rows | `inconsistent_host_parameters` |

Rows whose `pl_name` base differs from `hostname` but whose base is **not** a
distinct hostname (observed: none confirmed — verification query was cut
short by the Cloudflare block; rule is implemented regardless) are kept and
annotated `cross_identification` in the manifest.

### 4.3 Selection order (deterministic, diversity-favoring, fixed caps)

Eligible hosts = classes passing §4.2, excluding `Kepler-1007`. Tiers are
evaluated in order A→D; each host joins the **first** tier it qualifies for;
within a tier hosts sort by `hostname` byte-ascending (ascii, case-sensitive;
total order because host classes are distinct after R3/R5).

| Tier | Qualification | Cap | Rationale (assignment §3 diversity) |
|---|---|---|---|
| A | `sy_snum >= 2` | 10 | multi-star systems where unambiguous |
| B | `sy_pnum >= 5` | 20 | rich multiplanet systems |
| C | ≥1 planet row with empty `pl_rade` or `pl_bmasse` | 10 | missing-value diversity |
| D | all remaining eligible hosts | fill to exactly 100 | stable alphabetical remainder |

If fewer than 100 eligible hosts exist → fail closed
(`insufficient_eligible_hosts`). Same snapshot bytes ⇒ same selection (no
randomness, no clock dependence in selection). Reproducibility is tested
against a committed fixture (TST1).

### 4.4 Manifest

`assignments/K1007-004/selection-manifest.csv` (tracked; small):
`#`-prefixed metadata lines (selection date, exact query, endpoint, snapshot
retrieval timestamp, SHA-256, row count, pre-count, algorithm version =
this document's §4), header
`slot,hostname,tier,sy_snum,sy_pnum,planet_count,planets,notes`, then
exactly 101 rows (`planets` = semicolon-joined `pl_name` ascending;
`notes` = cross-identification/multi-star annotations). Rejections go to
`evidence/selection-rejections.csv`. The raw snapshot itself stays in the
Git-ignored cache (`build/catalog-cache/`); rebuild instructions are in
`provider-access-and-scaling.md` §5.

### 4.5 Not-conflated membership

`systems.membership_status` is inserted explicitly as `'candidate'` for all
imported systems: catalog existence is not playable-universe membership
(assignment §3). `is_origin` stays 0 for every system including Kepler-1007;
flagging the coordinate origin is a game-membership decision reserved to the
owner (surfaced, not invented). Positions: all NULL with
`position_quality='unknown'` (satisfies `ck_sys_pos_unknown`); catalog
RA/Dec/distance are preserved as observations, never converted into frame
positions.

## 5. Source → target field mapping

### 5.1 `catalog_sources` (one row per pinned snapshot)

| Target column | Value |
|---|---|
| `source_key` | `nasa-nexsci-pscomppars` |
| `display_name` | `NASA Exoplanet Archive: Planetary Systems Composite Parameters` |
| `catalog_version` | snapshot retrieval timestamp `YYYYMMDDTHHMMSSZ` |
| `description` | `IVOA TAP sync; DOI 10.26133/NEA45; K1007-004` |

Upsert key `(source_key, catalog_version)`. Existing row: verify
`display_name`/`description` match (else fail closed — source/version
collision). Never updated. A later catalog revision = a new retrieval
timestamp = a new source row; old rows are never modified or deleted.

### 5.2 `systems` (one per selected host)

| Target column | Value | Notes |
|---|---|---|
| `internal_designation` | `hostname` | ≤27 chars observed; column is VARCHAR(32) ascii; R2 enforces ASCII |
| `display_name` | `hostname` | |
| `membership_status` | `'candidate'` | explicit; §4.5 |
| `is_origin` | 0 | §4.5 |
| `position_frame` | default `kepler1007-inertial` | untouched |
| `position_x/y/z_m` | NULL | `position_quality='unknown'` |

### 5.3 `system_catalog_ids` (one per selected host)

`source_id` → §5.1 row; `external_catalog_id` = `hostname` (official source
ID is the primary identity); `alias` = NULL (the snapshot exposes no alias
column; KOI/TOI cross-IDs are preserved as manifest notes and as planet
`pl_name` observations, not as system aliases). INSERT-only into an
initializing (empty) catalog; any pre-existing row makes the preflight refuse
the run (§7) — no upsert/conflict path exists.

### 5.4 `celestial_bodies` (one star + N planets per system)

Host star (per selected system):

| Target column | Source | Conversion | Quality rule |
|---|---|---|---|
| `type_key` | constant `star` | — | — |
| `local_designation` | NULL | — | star located by `(system_id, type_key='star')` |
| `display_name` | `hostname` | — | — |
| `mass_kg` | `st_mass` | × `solar_mass_kg` (game_constants) | `measured` if present, else NULL+`unknown` |
| `radius_m` | `st_rad` | × `solar_radius_m` | same |
| `luminosity_w` | `st_lum` | × `solar_luminosity_w` — **`st_lum` is log₁₀(L/L☉)**, so the conversion is `10^st_lum × solar_luminosity_w` (corrective review K1007-004; the former linear multiply was wrong) | same |
| `temperature_k` | `st_teff` | direct (K) | same |
| `spectral_class` | `st_spectype` | direct if ASCII and ≤16 chars, else NULL | source value always preserved in observations |

Planet (per confirmed planet row):

| Target column | Source | Conversion | Quality rule |
|---|---|---|---|
| `type_key` | constant `planet` | — | — |
| `local_designation` | `pl_name` | direct (full official designation; ≤64 ASCII enforced by R2-class checks at import) | — |
| `display_name` | `pl_name` | — | — |
| `mass_kg` | `pl_bmasse` | × `earth_mass_kg` | `measured` if present, else NULL+`unknown` |
| `radius_m` | `pl_rade` | × `earth_radius_m` | same |
| `temperature_k` | — | NULL+`unknown` | `pl_eqt` is a modeled equilibrium temperature → observations only (§6.3) |
| `luminosity_w` | — | NULL+`unknown` | no planet luminosity in snapshot |
| `spectral_class` | — | NULL | not applicable |

Conversion factors are read from the seeded `game_constants` table at import
time (fail closed if any required constant is missing); the same constants
are used by all unit tests. `NULL` is never treated as zero: missing value ⇒
NULL column + `unknown` quality (satisfies `ck_body_*_value` both ways).
`pl_bmasse` is the archive-reported planet mass (for RV-only detections a
minimum mass M·sin i); it is stored as reported — the caveat is documented,
not fabricated away.

### 5.5 `body_provenance` (one per body)

`origin='catalog'`; `source_id` → §5.1; `external_object_id`: star →
`hostname`, planet → `pl_name`; `generation_run_id`/`body_seed` NULL
(satisfies `ck_prov_catalog_shape`); `ingested_at` = snapshot retrieval
timestamp (stable across runs of the same pinned snapshot);
`notes` = `pscomppars composite; K1007-004`.

### 5.6 `catalog_observations` (preservation layer)

`source_id` → §5.1; `quality='reported'` everywhere; `observed_at` NULL (the
archive reports no per-observation date; retrieval time lives in
`catalog_sources.catalog_version` / `body_provenance.ingested_at`);
`ingest_batch` = run batch id (`k1007-004-<snapshot-ts>`; creation
metadata, stable across runs of the same pinned snapshot).

System-level rows (`subject_system_id` set, `subject_body_id` NULL,
`external_object_id` = `hostname`):

| `property_key` | value | unit | uncertainty |
|---|---|---|---|
| `sy_snum`, `sy_pnum` | reported | NULL | kind `none` |
| `ra` | reported | `deg` | none (no err columns exist) |
| `dec` | reported | `deg` | none |
| `sy_dist` | reported | `pc` | `err1`, kind `sigma`; asymmetric `err2` extra row `<col>_err2` |
| `sy_plx` | reported | `mas` | same pattern |
| `disc_year` | reported | `yr` | none |
| `discoverymethod` | text | NULL | — |
| `disc_facility` | text | NULL | — |

Planet-level rows (`subject_system_id` + `subject_body_id` set,
`external_object_id` = `pl_name`):

| `property_key` | unit | notes |
|---|---|---|
| `pl_orbper` | `day` | value + `err1` sigma (+`err2` row if asymmetric) |
| `pl_orbsmax` | `AU` | same pattern |
| `pl_orbeccen` | NULL | same pattern |
| `pl_orbtper` | `BJD` | same pattern |
| `pl_orbincl` | `deg` | **observation only** — never an `orbits` row (§6.1) |
| `pl_rade` | `earth_radius` | same pattern |
| `pl_bmasse` | `earth_mass` | same pattern |
| `pl_eqt` | `K` | modeled value; observation only (§6.3) |
| `pl_controv_flag` | NULL | text `0`/`1` as reported |
| planet `*_reflink` (8: `pl_orbper`, `pl_orbsmax`, `pl_orbeccen`, `pl_orbtper`, `pl_orbincl`, `pl_rade`, `pl_bmasse`, `pl_eqt`) | NULL | text provenance per value (§5.1 provider doc) |

Star-scoped rows (`subject_system_id` + `subject_body_id` = the star body,
`external_object_id` = `hostname`): `st_teff` (`K`), `st_mass`
(`solar_mass`), `st_rad` (`solar_radius`), `st_lum` (`solar_luminosity`),
`st_met` (`[Fe/H]`), `st_spectype` (text) — each numeric with `err1` sigma
(+`err2` row if asymmetric) — plus the 6 star `*_reflink` columns
(`st_teff`, `st_mass`, `st_rad`, `st_spectype`, `st_lum`, `st_met`). Star
parameters are stored once per system, never repeated per planet. The
3 remaining reflinks (`ra`, `sy_dist`, `sy_plx`) are system-scoped
alongside their values; total = 17 reflink observations per snapshot,
matching the 17 reflink columns present in the source.

**Missing-state preservation**: every numeric parameter in the tables above
gets a row even when the source value is empty, with `value_status=
'not_reported'` and NULL value/uncertainty (the schema's enum exists for
exactly this; NULL ≠ zero is thereby explicit and testable). Bounded volume:
≈101 systems × ~13 rows + ~150 planets × ~35 rows ≈ 6.6k rows.

### 5.7 Tables intentionally untouched

`orbits` (§6.1), `generation_runs` (imports are not procedural generation;
using it would misrepresent provenance), `simulation_clock`,
`asteroid_field_properties`, `game_constants`, `body_types`, `schema_migrations`.

## 6. Cases that cannot be represented (surfaced, not invented)

### 6.1 `orbits` — decision D-ORBITS

`orbits` requires NOT NULL: `semi_major_axis_m`, `eccentricity`,
`inclination_deg`, `lon_asc_node_deg`, `arg_periapsis_deg`,
`mean_anomaly_at_epoch_deg`, `epoch_game_us`, `mu_m3_s2`. The snapshot
provides at most period, semi-major axis, eccentricity, transit time and
inclination; longitude of ascending node, argument of periapsis, mean
anomaly at epoch, a game epoch and `mu` are **not** consistently available
(transit systems lack node/omega entirely). Assignment §5.2 forbids
manufacturing them and forbids inserting an incomplete observed orbit as a
complete game-ready orbit. Therefore **no `orbits` rows are written**; all
observed orbital quantities are preserved in `catalog_observations`. This is
the "case that cannot yet be represented" per assignment §2.3/§5.2 — no
schema change is proposed in this assignment.

### 6.2 Multi-star systems

Second stellar components are not parameterized in `pscomppars` (one host-star
row set per system). Tier-A selection includes multi-star hosts; the model
imports the catalog-measured host star + planets only. `sy_snum` is recorded
in the manifest and as an observation; no secondary star, barycenter or
binary hierarchy is created from a host name alone (assignment §3).

### 6.3 Modeled quantities

`pl_eqt` (equilibrium temperature, model-dependent) and `st_lum`-derived
values are source-reported but not direct body measurements: `pl_eqt` stays
observation-only; `st_lum` is imported to the star body with quality
`measured` as the archive reports it (documented interpretation).

### 6.4 Other surfaced limitations

- `catalog_observations` has no unique key on
  `(source_id, external_object_id, property_key)`. This is not an issue
  under the initialization-only contract: the importer writes each row
  exactly once into an empty catalog (a second run is refused, §7) and
  issues no UPDATE/DELETE. A future catalog-update system may want a
  unique key — out of scope here.
- `system_catalog_ids.alias` unused (no alias column in snapshot).
- `dec` has no reflink column; `ra`/`dec` have no uncertainty columns.
- Kepler-1007 game membership: per decision D-POSITION the star is
  imported with NULL position, `is_origin = 0`, `membership = 'candidate'`,
  frame `kepler1007-inertial` — no origin flag is fabricated. Any origin
  designation is a future game-design decision, not an import concern.
- A 53-row `.01`-designation group and 2 cross-identification rows exist in
  the current snapshot; both are handled without data loss (§2.1, §4.2 R5).

## 7. Import identity and one-time initialization policy

> **Superseded (owner decision, 2026-12-14):** the importer is a one-time
> server **initialization** tool. Catalog updating, revision reconciliation,
> ongoing sync, scheduled/incremental imports and the upsert/conflict/unchanged
> machinery described in earlier revisions of this section are **removed**.
> A future catalog-update system is a separate future assignment. Decision
> D-REVISION is void. The policy below matches the shipped code
> (`src/catalog/importer.cpp`) and the K1007-004 Phase 2–5 evidence.

Execution order (preflight runs **before** `begin()`; any refusal opens no
transaction and writes nothing):

1. Preflight (read-only), fail-closed:
   a. env completeness (names only; values never printed);
   b. `SELECT DATABASE()` == `kepler1007` (wrong identity refused);
   c. 13 schema tables present;
   d. migration validity: `schema_migrations` history must match the expected
      set (version + name + SHA-256 of each repo `migrations/V00X__*.sql`
      file's exact bytes) — computed by the tool via
      `kepler::db::discover_migration_files` + `sha256_file_hex` before any
      connection;
   e. required seeds: `star`+`planet` body types and the 5 conversion
      constants present and valid;
   f. the 7 catalog tables EMPTY (`catalog_sources`, `systems`,
      `system_catalog_ids`, `celestial_bodies`, `catalog_observations`,
      `body_provenance`, `orbits`). Any populated table refuses with
      "already initialized", naming each populated table and its row count.
      `asteroid_field_properties`/`generation_runs`/`simulation_clock` are
      deliberately not part of the contract (the pipeline never touches them).
2. ONE explicit transaction, INSERT-only statements:
   `catalog_sources` (INSERT; duplicate-key refusal via
   UNIQUE(source_key, catalog_version)) → `systems` → `system_catalog_ids` →
   `celestial_bodies` → `body_provenance` → `catalog_observations`.
3. COMMIT; print the created-only summary. Any failure before commit rolls
   the whole run back (no partial records; verified live with deterministic
   fault injection). A commit failure is terminal: the importer never attempts
   a rollback after a commit attempt and reports the failure explicitly.

- **No deletes, ever**; no UPDATE statements are ever issued
  (asserted per statement in `test_importer_write_policy`).
- **Second initialization** over an initialized database is refused
  (nonzero exit, "already initialized", zero changes, no transaction opened).
  Re-import cannot create duplicates because the importer never modifies an
  initialized database.
- **Guard**: writes require the `import` subcommand AND the explicit
  `--import` flag AND verified DB identity; dry-run/plan/verify modes never
  write (assignment §5.3).
- **No destructive cleanup** exists in the importer. The Phase 3–4 cleanup of
  the old import was one-time owner-authorized maintenance
  (`evidence/phase4-cleanup.sql`), not a product feature.

### 7.1 Server lifecycle (context for future work)

1. **DB creation** — owner-created `kepler1007` (never created by this
   pipeline).
2. **Migrations** — `kepler1007-schema-migrate` applies V001–V003
   (idempotent; checksum-verified history).
3. **Initial NASA import** — this assignment: pinned snapshot → 101-system
   selection → one-time initialization (§7).
4. **Verification** — post-import counts, Kepler-1007 identity/luminosity,
   FK integrity, seed/migration preservation (Phase 5–6 evidence).
5. **Server operation** — the application reads the initialized database.
   Catalog updates/revisions are **out of scope** and require a separate
   future assignment with an owner-approved revision policy.

### 7.2 Installation artifacts (final closeout 2026-12-14; Option B
### approved 2026-12-15)

The pinned NASA snapshot is reproducibly available for future server
installations without contacting NASA: the owner approved **Option B** —
the gzip-compressed snapshot is a committed versioned installation
artifact at `artifacts/pscomppars-k1007-004.csv.gz` (~1.06 MB; sha256
`6a049dd7…`), with a checksum sidecar, the `.meta` source metadata and the
final selection manifest + rejection ledger. The full artifact inventory,
the offline locate→verify→decompress→validate→initialize procedure and the
backup/uncompressed-snapshot exclusion policy are documented in
`installation-artifacts.md`. Integrity is verified before any database
write by construction: `import` validates the snapshot sha256 (against the
`.meta` value), CSV contract and selection before it reads the database
environment or connects.

## 8. Unit conversions (explicit, tested)

| Source column | Source unit | Factor (from `game_constants`) | Target |
|---|---|---|---|
| `st_mass` | solar mass | `solar_mass_kg` = 1.98847e30 | `mass_kg` |
| `st_rad` | solar radius | `solar_radius_m` = 6.957e8 | `radius_m` |
| `st_lum` | log₁₀(L/L☉) | `10^st_lum × solar_luminosity_w` = 3.828e26 | `luminosity_w` |
| `pl_bmasse` | Earth mass | `earth_mass_kg` = 5.9722e24 | `mass_kg` |
| `pl_rade` | Earth radius | `earth_radius_m` = 6.371e6 | `radius_m` |
| `st_teff` | K | none | `temperature_k` |

Each factor is applied by a pure, unit-tested function; tests assert the
exact seeded constant values and the NULL/missing paths. No other conversion
exists in the pipeline (RA/Dec/parallax/distance stay in source units as
observations).

> **Corrective review K1007-004 (2026-12-14).** `st_lum` is reported in
> log₁₀(L/L☉), not linear solar luminosities: 3371/6147 non-empty snapshot
> values are negative (range −6.09 … 3.8), and a Stefan–Boltzmann
> consistency check over 6138 rows gives median |st_lum − SB| = 0.028 dex
> under the log₁₀ reading vs 0.863 under a linear reading. Consequences:
> the registered sanity bounds are [−20, 20] (the former `lo = 0` wrongly
> rejected every negative value — 100 of the 151 observed property
> rejections), and the body conversion is `10^st_lum × solar_luminosity_w`
> (the former linear multiply mis-scaled every accepted star with
> 0 < st_lum ≤ 3.8). The raw log₁₀ value and unit `solar_luminosity` are
> still preserved verbatim in `catalog_observations`. The `pl_orbper`
> upper bound was widened from 1e8 to 1e12 days for genuine wide-imaging
> companions (COCONUTS-2 b: 4.02e8 d, a = 7506 AU, published 2021).
> Each bad property is now rejected exactly once (a double-rejection
> implementation defect inflated the ledger).

## 9. Verification mapping

| Test / live check | Covers |
|---|---|
| TST1 (fixture manifest) | §3 query construction, §4 ordering, exact 101 selection, reproducibility |
| TST2 | §4.2 R1–R7, multi-planet grouping, cross-identification notes |
| TST3 | §5.6 missing states, §8 conversions, numeric bounds, malformed CSV |
| TST4/TST5 | provider policy enforcement (see provider doc §4) |
| TST6 | §7 preflight guards (identity/schema/migrations/seeds/empty-catalog), dry-run no-write, no credentials in statements/logs |
| TST7 | §7 one-time init + second-init refusal, fault injection/rollback, commit-final semantics, §6.1 no-orbits assertion |
| Phase 3 (`evidence/phase3-preflight-inventory.txt`) | read-only pre-import inventory; ownership determination; FK graph |
| Phase 4 (`evidence/phase4-cleanup-result.txt`, `phase4-cleanup.sql`) | verified backup + FK-safe one-time cleanup of the old import; post-cleanup state |
| Phase 5 (`evidence/phase5-fresh-init.txt`) | §5 mapping observed in `kepler1007` after fresh init; Kepler-1007 identity/luminosity; second-init refusal; fault-injection rollback; §6.1 orbits = 0 |
| Phase 6 (`evidence/phase6-acceptance-matrix.md`, `phase6-hygiene.txt`) | P1–P14 / N1–N13 acceptance matrix; all build configs; hygiene/secret scans |

Historical note: the pre-conversion live evidence (`evidence/live1-*` …
`live5-*`, idempotency-era) is retained for record only; the shipped
initialization-only contract is verified by the Phase 3–6 evidence and the
rewritten TST6/TST7 tests (documented in assignment-progress.md).

