# K1007-006 design revision — Phase 0 preflight evidence

Executed 2026-12-15 under `K1007-006-design-revision-assignment.md`
(documentation-only revision). All commands run from the repository root
`/home/smithkt/git/Kepler-1007`. This file is the revision's counterpart to
the original `evidence/phase-0-preflight.md`, which remains valid and
unchanged as the record of the original design delivery.

## DR-00a — Git baseline

```
$ git status --porcelain
?? assignments/K1007-006/
$ git log --oneline -3
616b770 K1007-005: Implement dedicated server and simulation foundation
211e4ff K1007-004: Implement NASA catalog initialization and offline snapshot
96e6544 K1007-003: Implement and verify astronomical database foundation
$ git branch --show-current
master
```

Result: HEAD `616b770` (K1007-005) on `master`; working tree clean except the
untracked `assignments/K1007-006/` directory. No pre-existing modifications
to preserve outside the assignment directory. PASS — no stop condition.

## DR-00b — Interface re-verification (not assumed from the prior report)

- `src/db/orbit_rules.hpp` / `orbit_rules.cpp`: `Limits{max_planets=12,
  max_moons=20, max_asteroid_fields=15}` — per-system counts (conflicts with
  REQ-006-R06 semantics: 15 planets/system, 20 moons/**per planet**, 10
  belts/system, 50 asteroids/belt). R1 parent-type matrix verified line by
  line: star→barycenter only; planet→star/barycenter; moon→planet/barycenter;
  asteroid_field→star/barycenter; barycenter→(no orbit); **no `asteroid` row
  and no `barycenter→barycenter` row** (relevant to REQ-006-R04 and R07).
- `migrations/V001__foundation.sql`: `catalog_sources` (UNIQUE source_key +
  catalog_version), `generation_runs` (UNIQUE `uq_generation_run_triple`
  (generator_key, generator_version, seed), `parameters` LONGTEXT +
  `ck_gen_params_json`, status ENUM planned/running/completed/failed/abandoned,
  completed_at).
- `migrations/V002__bodies_and_orbits_core.sql`: `body_types` seeds exactly
  5 types (star, planet, moon, barycenter, asteroid_field — **no `asteroid`**);
  `celestial_bodies` (type_key FK `fk_bodies_type` → `body_types`,
  ON DELETE RESTRICT; UNIQUE `uq_bodies_system_designation`
  (system_id, local_designation); per-attribute quality columns with paired
  value CHECKs); `asteroid_field_properties` (1:1 with belt body, PK body_id,
  inner>0, outer>inner, density ≥ 0 — **no per-asteroid structure**).
- `migrations/V003__provenance_and_clock.sql`: `orbits` (all eight element
  columns NOT NULL with CHECK ranges; `mu_source` ENUM
  catalog_gm/derived_from_parent_mass/derived_from_relative_orbit/generated/
  estimated; `orbit_provenance` ENUM catalog_derived/generated/adjusted/
  manual; single `derived_from_observation_id` FK; UNIQUE(body_id);
  parent FK; **no per-element provenance or reference-frame columns**);
  `body_provenance` (shape CHECKs for catalog/generated/manual;
  UNIQUE `uq_prov_run_seed`; notes VARCHAR(255));
  `simulation_clock` (singleton, epoch_game_us).
- `src/server/universe_loader.hpp`: read-only loader for systems + stars +
  planets only; orbits not loaded (K1007-005 contract); NULL preserved as
  absent (never coerced).
- `src/db/universe_store.hpp`: `BodyChange`/`OrbitChange`/
  `HierarchyApplyReport`, transactional `apply`; no provenance/run/
  field-property write APIs (unchanged from prior finding).
- SDK (`~/.local/hisha-sdk/0.2.1-mariadb/include/hisha/database/Database.hpp`):
  `enum class CommitOutcome { NotApplicable, NotCommitted, Committed,
  Unknown }`; `Transaction` with `commit()`; `Database::begin(TransactionOptions)`.
  Single-level transaction contract unchanged; `Unknown` ⇒ inspect-then-decide
  (recipe `share/doc/HishaFramework/recipes/database/transactions-and-failure-handling.md`).
- Prior-assignment context re-read: K1007-003 `phase-a-proposal.md` §3.2
  (frame `kepler1007-inertial`, positions), §3.3 (quality model), §5.7 (orbits
  NOT NULL design), §6.4 (mu conventions); K1007-004
  `catalog-mapping-and-selection.md` §4.2–§4.3 (rejection rules R1–R8,
  selection tiers A–D), §6.2 (multi-star secondaries not imported).

PASS — the revision grounds itself in re-verified interfaces.

## DR-00c — Live database state (read-only re-verification)

Credentials sourced from `.local/database.env` into the environment only; no
values printed or recorded. `mariadb` CLI with `--ssl-ca` +
`--ssl-verify-server-cert`; every query wrapped in
`timeout --kill-after=5s 60s`. SELECT/SHOW only — no writes.

```
SELECT VERSION();                 -> 11.8.6-MariaDB-5ubuntu0.1 from Ubuntu
schema_migrations                 -> 1 foundation / 2 bodies_and_orbits_core / 3 provenance_and_clock
counts                            -> systems 101; celestial_bodies 316 (101 star + 215 planet);
                                     catalog_observations 7679; orbits 0; generation_runs 0;
                                     asteroid_field_properties 0
body_types                        -> asteroid_field, barycenter, moon, planet, star (5; no asteroid)
game_constants                    -> 12 keys (astronomical_unit_m … year_seconds)
```

Matches the original preflight (R-006-00c) exactly. No drift; no stop
condition.

Targeted checks for the revision's owner decisions (all read-only):

1. **R02 (inclination semantics).** Kepler-1007 b: body_id 989, system_id 295
   (matches original preflight). Its observations: `pl_orbincl = 89.94 deg`
   (reported), `pl_orbeccen = 0` (reported — an *observed* e=0, distinct from
   the generated e=0 assumption of R01), `pl_orbtper = NULL` (unit BJD,
   not_reported), `pl_orbper = 5.185002073 day`, `pl_orbsmax = 0.048 AU`,
   `pl_bmasse = 2.67 earth_mass`. Population-wide: `pl_orbincl` reported for
   117 planets, range 0.1865°–164.5°, **6 values > 90°**: HIP 41378 g (95),
   HD 181433 c (111), HD 145675 c (116.3), 51 Eri b (141), 14 Her b (146.7),
   HD 181433 d (164.5). These are sky-frame values preserved as reported;
   none may be reinterpreted as system-plane polar/retrograde states
   (R02; frame semantics in `reference-frame-and-provenance.md`).
2. **R08 (missing host mass).** Exactly 2 stars with `mass_quality='unknown'`:
   body_id 1026 `2MASS J11011926-7732383` (all stellar parameters
   not_reported: st_teff/st_mass/st_rad/st_lum/st_met/st_spectype) and
   body_id 1032 `2MASS J16262785-2625152` (st_teff 3252 K **reported**,
   st_spectype `M4.5` **reported**; st_mass/st_rad/st_lum/st_met not_reported).
   Their planets: body_id 1027 `2MASS J11011926-7732383 b` (pl_orbsmax 266 AU
   reported, pl_orbper not reported, pl_rade 11.9, pl_bmasse 8899.2) and
   body_id 1033 `KOINTREAU-4 b` (pl_orbsmax 182 AU reported, pl_orbper not
   reported, pl_rade 12.2, pl_bmasse 4862.8). Consequence for the revision:
   neither planet has both a and P observed (MU1 inapplicable), neither host
   has st_mass (MU2 inapplicable), and the 1 M☉ placeholder is prohibited by
   R08 (MU3 superseded) ⇒ no defensible mu ⇒ both systems are **excluded from
   playable selection** with recorded reasons; stored records untouched.
   18 planets total lack a reported period; the other 16 hosts have st_mass
   (derivable), consistent with `data-gap-analysis.md` §3.
3. **R06/R05 (caps).** Max observed planets per system = 6 (< 15 ⇒ no
   over-cap system exists today; the over-cap behavior rule is defined but
   currently unreachable). Observed moons/belts/asteroids = 0.
4. **R07 (multi-star).** `sy_snum` reported for all 101 systems;
   distribution 1→86, 2→11, 3→4 ⇒ 15 systems with sy_snum ≥ 2 (matches
   data-gap-analysis §5). The 15 hosts: 11 Com, 16 Cyg B, 18 Del,
   2MASS J01033563-5515561 A, 2MASS J0249-0557 A, 2MASS J19383260+4603591,
   51 Eri, 55 Cnc B, 75 Cet, 91 Aqr, BD-14 3065 A, BD+05 4868 A, BEBOP-3,
   BEBOP-4 A, CD-35 2722 B. Note several hostnames are themselves stellar
   components (16 Cyg B, 55 Cnc B, BD-14 3065 A, …) — companion generation
   must not fabricate real component identifiers (design consequence in
   `generation-rules.md` §6).
5. **Selection manifest tiers** (K1007-004 manifest, for the R08
   replacement-candidate description): 1 reserved (Kepler-1007, slot 0) +
   10 tier A (sy_snum ≥ 2) + 20 tier B (sy_pnum ≥ 5) + 10 tier C (missing
   pl_rade/pl_bmasse) + 60 tier D (remainder) = 101 systems.

PASS — live state matches documentation; targeted facts recorded.

## DR-00d — Pinned snapshot identity (re-verified)

```
0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c  build/catalog-cache/pscomppars-k1007-004.csv  (15,296,268 bytes)
6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3  assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz  (1,085,150 bytes)
```

Both match the identities recorded in the original preflight (R-006-00d).
No NASA network access in this revision; all snapshot analysis inputs remain
the pinned artifacts.

## DR-00e — Baseline build/test state (re-run, safe configuration)

Both existing build trees have `KEPLER_ENABLE_LIVE_DB_TESTS=OFF` and
`KEPLER_ENABLE_SCHEMA_TESTS=OFF` (verified in `CMakeCache.txt`) ⇒ running
them cannot write to any database. Re-run per the revision assignment's
permission ("existing CTest suites may be run if safe"):

```
$ cd build/debug   && timeout --kill-after=5s 300s ctest --output-on-failure -> 100% tests passed, 0 failed out of 8  (0.21 s)
$ cd build/release && timeout --kill-after=5s 300s ctest --output-on-failure -> 100% tests passed, 0 failed out of 8  (0.11 s)
```

No orphaned processes remained after either run. PASS — baseline green; no
code or database state changed by this revision.

## DR-00f — New reference verification (for R07 companion stability screening)

Web-verified before citation: Holman, M. J. & Wiegert, C. A., 1999, "Long-Term
Stability of Planets in Binary Systems", Astronomical Journal 117:621–628
(arXiv:astro-ph/9809315) — fitted critical semimajor axes for S-type
(circumstellar) and P-type (circumbinary) test-particle orbits as functions of
binary mass ratio and eccentricity. Cited in `generation-rules.md` §6 with
this verification note. The secular (Kozai–Lidov) limitation note rests on
Murray & Dermott 1999 (already cited in the original design) and standard
literature; no new formula is asserted from it.

## Conclusion

All Phase 0 checks PASS. Baseline is the same clean committed state as the
original delivery; live DB and snapshot identities are unchanged; interfaces
are re-verified; the new scientific reference is web-verified. Proceed to
Phase 1 (conflict analysis). No application code, schema, database content,
or git state was modified by this preflight.
