=== K1007-004 Phase 6 (INIT6): acceptance matrix and verification run ===
date_utc: 2026-12-15 (run recorded below with actual outputs)
Scope: 14 required positive + 13 required negative tests; all build
configs; K1007-001..003 regressions; integrity + hygiene checks.
No test was weakened; changed tests are documented in
assignment-progress.md ("INIT2 implementation record").

── Automated suites (all rebuilt from current source before running) ──

Debug   build/test-db   (SCHEMA ON)   : ctest 7/7 PASS (schema-live 3.10 s)
Release build/release   (offline)     : ctest 6/6 PASS (0.09 s)
Release build/integration (LIVE+SCHEMA): ctest 8/8 PASS (schema-live 2.50 s)
Release build/live-db   (LIVE)        : ctest 7/7 PASS (0.10 s)
Catalog suite (direct run)            : 1735/1735 checks PASS
Live acceptance (direct run)          : database=kepler1007, tls_cipher_present=yes,
                                        connection_close=ok, host_shutdown=ok, exit 0
Post-test production DB state         : 1/101/101/316/7679/316/0 + seeds 12/5 +
                                        schema_migrations 3 — UNCHANGED (no residue)

── 14 required POSITIVE tests ──

P1  SHA-256 integrity verification (NIST vectors, empty/"abc"/boundary/1M streaming)
    → test_sha256_nist_vectors (offline suite; kepler_validation_catalog)
P2  TAP query construction: pinned 73-column query + URL
    → test_tap_query_construction
P3  Strict CSV/snapshot contract (malformed rows, duplicate pl_name fail closed)
    → test_csv_contract
P4  101-system selection reproducible (Kepler-1007 + 100 distinct others;
    deterministic; missing Kepler-1007 fails closed "kepler_1007_missing")
    → test_selection_101_reproducible; LIVE: plan output byte-identical to the
    adopted manifest (sha256 23c181ec…, INIT1)
P5  Selection tiers + rejection rules; 32 discovery-metadata rejections
    preserved fail-closed (disc_year 19 / disc_facility 10 / discoverymethod 3)
    → test_selection_tiers + test_selection_rejections; LIVE: dry-run/import
    output lists all 32 rejections (phase5-fresh-init.txt)
P6  Unit conversions with seeded constants (incl. st_lum log10 → W)
    → test_unit_conversions + test_normalize_system_happy_path; LIVE: Kepler-1007
    luminosity_w = POW(10, -0.56838) x 3.828e26 EXACT (phase5 cross-check)
P7  Numeric bounds / malformed measurements rejected
    → test_parse_double_strict_bounds
P8  Null/missing/uncertainty/provenance preservation (D-ERRSIGN; no fabrication)
    → test_normalize_system_happy_path + test_normalize_identity_fail_closed;
    LIVE: st_lum obs 7834 (+0.10292 = +err1 sigma) + st_lum_err2 obs 7835
    (-0.13515); positions NULL; observed_at NULL literal
P9  Retry limits / exponential backoff / jitter bounds / Retry-After integer+date /
    429 / 503 / timeouts / response-size caps (mocked HTTP, deterministic clock)
    → test_fetch_retry_policy + test_http_date_and_retry_after
P10 Cache hit behavior / resume after interrupted download / safe checksum validation
    → test_snapshot_cache
P11 Dry run performs ZERO DB writes + explicit --import guard
    → test_importer_dry_run (zero writes, no transaction, state untouched) +
    test_importer_write_policy; LIVE: dry-run "committed: no dry_run: yes"
P12 Full one-time initialization succeeds (single transaction, everything once)
    → test_importer_init_then_second_init_refused (first-init half);
    LIVE: phase5 real import — 101 systems / 101 catalog_ids / 316 bodies /
    316 provenance / 7679 observations, committed: yes, exit 0
P13 Transaction failure rolls the whole run back — no partial records
    → test_importer_fault_and_rollback; LIVE: fault injection N=150 mid-transaction
    → exit 1, all 7 catalog tables 0 afterwards (phase5 step 2)
P14 No fabricated game-ready orbital values (D-ORBITS: orbits never written;
    D-POSITION: NULL positions, 'candidate', 'kepler1007-inertial', 'unknown')
    → test_importer_write_policy (no orbits/UPDATE/DELETE statements; pinned
    literals asserted per statement); LIVE: orbits = 0, non_null_positions = 0

── 13 required NEGATIVE tests ──

N1  Wrong DB identity refused
    → test_importer_identity_guard (error names "not 'kepler1007'"; zero writes,
    no transaction); LIVE hard guards: kepler_schema_live_integration and
    kepler_live_db_acceptance binaries refuse with nonzero exit BEFORE any I/O
    when env/identity is wrong (demonstrated this run: missing-env refusal)
N2  Missing schema (13-table requirement) refused
    → test_importer_identity_guard ("table count" guard: 12 tables →
    "expected 13 schema tables")
N3  Missing/invalid migration history refused
    → test_importer_migration_guard: no expected set / 0 rows installed /
    missing version row / name mismatch / extra history row — each refuses,
    names the deviation, zero writes, no transaction
N4  Missing/invalid seeds refused
    → test_importer_identity_guard: body_types missing / constant missing
    (solar_mass_kg) / invalid constant (negative earth_radius_m) / non-numeric
    constant — each refuses before any transaction
N5  Existing catalog data refused ("already initialized")
    → test_importer_populated_catalog_refusal (seeded source / seeded system /
    orphan orbit row — each names the table, zero writes, no transaction);
    LIVE: phase5 second init — exit 1, "already initialized" naming all 6
    populated tables + exact counts
N6  Checksum mismatch refused
    → test_importer_migration_guard ("checksum does not match"); snapshot
    sha256 mismatch fails closed (test_snapshot_cache; sha256_file_hex is the
    same code path as the NIST-verified P1)
N7  Incomplete manifest/snapshot refused
    → test_csv_contract (incomplete/malformed records fail closed); selection
    fails closed when Kepler-1007 is absent; test_snapshot_cache "loading an
    incomplete snapshot fails"
N8  Duplicates refused
    → test_csv_contract duplicate pl_name fails closed; normalization aborts on
    duplicate pl_name (names it); refused second init creates no duplicate rows;
    LIVE: manifest has no duplicate hostnames (INIT1 verification)
N9  Invalid measurements refused
    → test_normalize_rejections (invalid/missing measurements rejected with
    reasons preserved) + test_parse_double_strict_bounds
N10 Transaction failure is all-or-nothing (commit failure is final, never
    rolled back after a commit attempt)
    → test_importer_fault_and_rollback (write failure inside the transaction →
    rollback 1; commit-final semantics asserted)
N11 Interrupted import leaves no partial records (deterministic fault injection)
    → test_importer_fault_and_rollback (fault-after-N); LIVE: phase5 step 2
    (KEPLER_CATALOG_IMPORT_FAULT_AFTER=150 → exit 1; residue check all-zero;
    no automatic clearing involved)
N12 Second-init rejection: nonzero exit, "already initialized", zero changes
    → test_importer_init_then_second_init_refused (zero inserts, no transaction
    opened, no duplicate rows); LIVE: phase5 step 5 (exit 1; post-run counts
    identical)
N13 No automatic clearing of partial DBs anywhere
    → every refusal path above asserts insert_count == 0 AND
    begin/commit/rollback counts unchanged; the importer contains no
    DELETE/TRUNCATE/DROP statement (test_importer_write_policy); LIVE residue
    checks after interruption and after refused runs show untouched state

── K1007-001..003 regressions (all configs, all pass) ──

T1 kepler_positive_sdk_integration      (application execution + SDK success marker)
T2 kepler_negative_host_failure         (SDK failure path)
T3 kepler_negative_package_discovery    (disabled REQUIRED discovery fails config)
T4 kepler_negative_database_configuration (deterministic DB config rejection, no DB)
K1007-003 kepler_validation_orbit_rules (orbit rules + migration-runner semantics)
K1007-003 kepler_schema_live_integration (opt-in; V001–V003 + full schema/store
   surface vs kepler1007; fixture-scoped residue checks per D-N23 — passed
   against the INITIALIZED production DB with zero residue)
T6 kepler_live_db_acceptance            (opt-in; read-only connectivity)

── Substitution note (owner directive supersedes assignment.md §6 item 3) ──

assignment.md §6 live item 3 ("re-import the identical snapshot; assert no
duplicates; document update/unchanged counts") is SUPERSEDED by the
initialization-only conversion: a re-import is now a second-init refusal
(N12/N5). Because the importer never modifies an initialized database, no
duplicate systems/planets/aliases/observations can be produced by any
re-run, and there are no update/unchanged counters any more. The old
idempotency evidence (evidence/live3-reimport.txt) predates the conversion
and is retained as historical record only.

── Integrity / hygiene (executed after the suites) ──

See phase6-hygiene.txt for git status, git diff --check, secret scans and
orphan-process checks (recorded with that file).