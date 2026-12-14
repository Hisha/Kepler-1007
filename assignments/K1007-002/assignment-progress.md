# K1007-002 — Assignment Progress

## Current state
- Phase: B — Implementation and verification
- Authorization: Phase B **APPROVED** by owner 2026-12-14 (decisions D1–D5,
  recorded under "Decisions and approvals" below)
- Status: **Phase B COMPLETE — all 10 verification requirements satisfied;
  live acceptance PASSED (read-only); no blocker; nothing staged/committed.**
  Stopped here. K1007-003 NOT started.
- Baseline: HEAD `46ab98d` (unchanged); working tree shows only the intended
  Phase B changes (3 modified CMakeLists, 2 new source files) plus this
  assignment's directory.
- Next action: Owner review. See `evidence/phase-b-verification.md` for the
  full command/exit-code/result transcript.

## Phase checklist
- [x] Phase A: Inspect repository, baseline, installed SDK and database contracts.
- [x] Phase A: Design minimal database integration and separate live acceptance.
- [x] Phase A: Write `phase-a-proposal.md` and present owner decisions.
- [x] Phase A: Stop at approval gate.
- [x] Phase B: Owner approval recorded (D1–D5, 2026-12-14).
- [x] Phase B: Implement approved changes (5 files; K1007-001 preserved).
- [x] Phase B: Verify Debug, Release, negative paths and regression suite (4/4 each).
- [x] Phase B: Perform separately authorized live acceptance (PASSED, read-only).
- [x] Phase B: Record evidence, final hygiene checks and handoff.

## Requirements register (Phase A)

| ID | Assignment section | Requirement / case | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|---|
| R001 | Governing | Read AGENTS.md, K1007-002 assignment, K1007-001 progress, HishaFramework skill | file reads | done | done before work began | conversation; proposal §2 | VERIFIED |
| R002 | Phase A.1 | Inspect repo/Git state/targets/entry/tests; non-destructive baseline | git + ctest re-run | baseline recorded, tests pass | HEAD `46ab98d` = accepted baseline; clean except assignment dir; Debug 3/3 exit 0, Release 3/3 exit 0 | proposal §3; commands #1–3 below | VERIFIED |
| R003 | Phase A.2 | Verify installed 0.2.1-mariadb package, components/targets/closure, docs, headers, recipes, examples; identify Connector/C runtime requirements/versions | package + header + recipe reads; /tmp smoke configure/build/run | verified with evidence | prefix `~/.local/hisha-sdk/0.2.1-mariadb` (package 0.2.1); components Core/Database/DatabasePool/DatabaseHost/MariaDB present; smoke exit 0/0/0; Connector/C >= 3.4.11 shared-only required; two 3.4.11 installs found; system 3.4.9 rejected (negative configure exit 1) | proposal §4–§6; commands #4–9 | VERIFIED |
| R004 | Phase A.3 | Database configuration contract; `.local/database.env` values never printed/copied; secure-use determination; request authorization if inspection essential | metadata-only stat + installed example/recipe evidence | no values read; contract determined or approval requested | file exists (290 bytes), contents NEVER read; SDK example documents `HISHA_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE`; mismatch risk with actual env file flagged as owner decision D2 with redacted name-only inspection option | proposal §7, §12 D2 | VERIFIED (design); live-name match PENDING owner |
| R005 | Phase A.4 | Smallest real positive operation + meaningful negative tests; module startup not treated as connectivity | recipe/header/example analysis | designed positive/negative set | positive: zero-arg `connect()` + read-only `SELECT DATABASE()` per recipe step 9; negatives: invalid-config validation, unconfigured-factory rejection, (live opt-in) bad endpoint; exact validation error contract to be probed in Phase B | proposal §8–§9; API behavior probes NOT RUN (Phase B) | VERIFIED (design) |
| R006 | Phase A.5 | Deterministic DB-independent default CTest + separately identified opt-in live acceptance; live never implicit, owner-approved, non-mutating | design | documented design | default suite T1–T5 DB-independent; T6 live gated by `KEPLER_ENABLE_LIVE_DB_TESTS=ON` (default OFF) + env requirements + separate owner authorization | proposal §9 | VERIFIED (design) |
| R007 | Phase A.6 | Exact minimal file changes, dependency selection, config strategy, Debug/Release commands, negative tests, evidence, rollback | proposal | documented | 3 files modified + 2 added (proposal §10); prefixes via CLI only | proposal §10–§11 | VERIFIED |
| R008 | Phase A.7 | Requirements register with IDs/methods; `phase-a-proposal.md` with findings/uncertainties/risks/owner decisions; unrun checks marked NOT RUN | files | both written | this register + `phase-a-proposal.md` | both files | VERIFIED |
| R009 | Phase A.8 | STOP at approval gate; no app/test/CMake/.gitignore/credential edits in Phase A | git status at end | only assignment docs changed | verified 2026-12-14: `git status --short` shows only `?? assignments/K1007-002/`; `git diff --check` exit 0; `.local/database.env` mtime unchanged (2026-12-09); smoke work confined to `/tmp/opencode/k1007-db-smoke` | proposal §14; command #10 | VERIFIED |
| R010 | Scope/preservation | No secrets displayed, logged, copied into evidence, or committed | self-check | honored | `.local/database.env` never opened (only `stat` metadata); no credential values anywhere in this register/proposal | proposal §13 | VERIFIED |
| R011 | Scope/preservation | No producer-checkout fallback; SDK used as installed dependency | self-check | honored | all verification against installed prefix; producer trees (`/home/smithkt/git/HishaFramework`, `/home/smithkt/src/mariadb-connector-c`) identified and excluded | proposal §5, §13 | VERIFIED |
| R012 | Scope/preservation | No staging, commits, destructive cleanup | git status | clean | none performed | commands #1, #10 below | VERIFIED |

Allowed statuses: PENDING, IMPLEMENTED, VERIFIED, FAILED, BLOCKED, OWNER-WAIVED.
Nothing unrun is marked VERIFIED; R005/R006 are design-only and their runtime
behavior probes are explicitly deferred to Phase B.

## Requirements register (Phase B)

Allowed statuses: PENDING, IMPLEMENTED, VERIFIED, FAILED, BLOCKED, OWNER-WAIVED.
Nothing unrun is marked VERIFIED. Full command/exit-code/result transcript in
`evidence/phase-b-verification.md`; contract probe output in
`evidence/phase-b-contract-probe.txt`.

| ID | Source | Requirement / case | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|---|
| R013 | D1 | Phase B approval recorded before any implementation | file read | recorded | owner approved 2026-12-14 | this file, Decisions | VERIFIED |
| R014 | Phase B.1 | Implement approved minimal DB integration via installed public SDK (Host-configured DatabaseModule + zero-arg connect + read-only SELECT DATABASE()) | source review + build + live run | minimal, installed API only | `src/db_connect.cpp` uses `DatabaseModule`+`create_factory()`+zero-arg `connect()`; read-only `SELECT DATABASE()`+`Ssl_cipher`; builds Debug/Release | transcript §1–§3,§8 | VERIFIED |
| R015 | Phase B.1 / D2 / D4 | No hardcoded SDK prefix or credentials in tracked files | grep tracked files | no absolute SDK/connector paths, no secrets | grep for `/home/`,`.local/...`,`hisha-sdk/0.2` → NONE; credential-value scan → NONE; prefixes only via `-D` flags | transcript §11 | VERIFIED |
| R016 | D1 / acceptance | Preserve K1007-001 Core behavior and tests T1–T3; kepler1007 binary unchanged | git diff + CTest | T1–T3 pass unchanged | `src/main.cpp`,`tests/negative_host_failure.cpp` unmodified; T1–T3 pass in Debug and Release | transcript §4–§5; git status | VERIFIED |
| R017 | D2 / acceptance | `.local/database.env` unchanged; no credential value printed/logged/copied/committed | stat + self-check + git | file untouched; no secret anywhere | size 290, mtime 2026-12-09 unchanged; values never displayed; no secret in evidence/source | transcript §11 | VERIFIED |
| R018 | D2 | Use existing KEPLER_DB_* configuration; no invented credentials/semantic change | source review | app reads KEPLER_DB_* names | `db_connect.cpp` reads `KEPLER_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE`; password via `ICredentialSource`/`SecretValue` | transcript §6,§11; source | VERIFIED |
| R019 | D3 | Loopback 127.0.0.1; TLS per inspection (VerifyIdentity selected); no server change | source review + live run | TLS enforced, server untouched | `TlsMode::VerifyIdentity`; server `require_secure_transport=ON` satisfied; `tls_cipher_present=yes`; no server config changed; no privilege escalation | transcript §8 | VERIFIED |
| R020 | D4 | Connector/C 3.4.11 at chosen prefix; connector/SDK unmodified | ldd + runtime version | resolves chosen prefix; 3.4.11 | `ldd` → `libmariadb.so.3` from `~/.local/mariadb-connector-c/3.4.11`; compiled=runtime=minimum=3.4.11 | transcript §10; probe | VERIFIED |
| R021 | Verification 3 / acceptance | Deterministic negative-path tests verify DB failure handling without a running database | T4 CTest (both configs) | fails deterministically, no DB needed | T4 passes Debug+Release; runs with all `KEPLER_DB_*` unset (exit 0); no network I/O | transcript §4–§5 | VERIFIED |
| R022 | Verification 1 / acceptance | Debug configure/build/application/default CTest pass | CLI | exit 0, T1–T4 pass | configure 0, build 0, ctest 0 → 4/4 passed | transcript §3–§4 | VERIFIED |
| R023 | Verification 1 / acceptance | Release configure/build/application/default CTest pass | CLI | exit 0, T1–T4 pass | configure 0, build 0, ctest 0 → 4/4 passed | transcript §5 | VERIFIED |
| R024 | D5 | Default CTest excludes live test (KEPLER_ENABLE_LIVE_DB_TESTS default OFF) | CTest listing | no live test in debug/release | `ctest -N` lists 4 tests in Debug and Release; cache `KEPLER_ENABLE_LIVE_DB_TESTS=OFF` | transcript §4–§5,§10 | VERIFIED |
| R025 | Verification 4 / D5 | Live acceptance in dedicated build/live-db, deliberate selection, read-only only | gated CTest run | runs only when explicitly enabled | T6 registered only in `build/live-db` (=ON); 1/1 passed; read-only statements only | transcript §8–§9 | VERIFIED |
| R026 | Verification 5 | Live test verifies returned database name is `kepler1007` | live run output | database=kepler1007 | `database=kepler1007`; T6 `PASS_REGULAR_EXPRESSION "database=kepler1007"` | transcript §8 | VERIFIED |
| R027 | Verification 6 | Live test verifies clean connection shutdown | live run | connection closed + shutdown ok | `connection_close=ok`, `host_shutdown=ok`; connection released before `host.shutdown()` | transcript §8 | VERIFIED |
| R028 | Verification 7 / acceptance | Confirm no persistent DB objects/data modified (read-only only) | code review + read-only queries | only SELECT/SHOW executed | `table_count=0` after run; app issues only `SELECT DATABASE()`+`SHOW SESSION STATUS`; no DDL/DML in source | transcript §9 | VERIFIED |
| R029 | Verification 8 / acceptance | Installed SDK + Connector/C dependencies resolve to installed prefix, not producer | link.txt/ldd/CMakeCache | installed prefix paths | link.txt+ldd resolve SDK libs and connector from installed prefixes; no producer tree referenced | transcript §10 | VERIFIED |
| R030 | acceptance / Phase B.6 | Deliberately disabled package discovery → configure fails appropriately | CMake WILL_FAIL + manual | exit 1 + diagnostic | manual configure exit 1 "A REQUIRED package cannot be disabled"; T3 WILL_FAIL passes both configs | transcript §7 | VERIFIED |
| R031 | Verification 9 | Record actual commands, exit codes, results, evidence | evidence files | complete record | `evidence/phase-b-verification.md` + `phase-b-contract-probe.txt` | evidence/ | VERIFIED |
| R032 | Verification 10 / assignment | Update assignment-progress.md and stop; no K1007-003, no staging/commit | file + git | updated; stopped | this file updated; git status shows nothing staged/committed; K1007-003 not started | git status; this file | VERIFIED |
| R033 | Phase B.7 | Repo hygiene: git diff --check; inspect changed/untracked/ignored; preserve protected dirs | git commands | clean; protected intact | `git diff --check` clean; single newline/no trailing ws; `sessions/`,`build/`,`.local/` ignored+preserved | transcript §12 | VERIFIED |
| R034 | Phase B.3 | No `assert` for Release checks; explicit status/error handling, ownership, teardown | source review + Release run | no assert; Release-safe | grep finds only "no assert" comments; explicit `Result`/`Status` checks; Release T4 exit 0 | transcript §5; grep | VERIFIED |

## Investigation notes

### Repository baseline (2026-12-14)
- Branch `master`; HEAD `46ab98d1b64820c61e105538f988dbba3f2d2b09` equals the
  accepted baseline named in the assignment. Working tree clean except the
  untracked `assignments/K1007-002/` directory (this assignment's own files).
- Existing targets: `kepler1007` (src/main.cpp, links `HishaFramework::Core`),
  tests T1 `kepler_positive_sdk_integration` (runs the app), T2
  `kepler_negative_host_failure`, T3 `kepler_negative_package_discovery`
  (WILL_FAIL discovery check). Root `find_package(HishaFramework 0.2 CONFIG
  REQUIRED COMPONENTS Core)`.
- K1007-001 verification records confirm Phase B complete with all criteria
  PASS against SDK `~/.local/hisha-sdk/0.2.1-mariadb` (package 0.2.1).
- Baseline re-run (non-destructive): `ctest --test-dir build/debug` 3/3 exit 0;
  `ctest --test-dir build/release` 3/3 exit 0. Existing caches already use
  `-DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`.

### Installed SDK (0.2.1-mariadb) — database-relevant facts
- Prefix `~/.local/hisha-sdk/0.2.1-mariadb`; `SDK_VARIANT.md` at
  `share/doc/HishaFramework/SDK_VARIANT.md`; package version 0.2.1.
- Components built in: Core, Logging(+Module), Networking family,
  RuntimeConfig, Runtime, Database, DatabasePool, DatabaseHost, MariaDB.
- `HishaFrameworkConfig.cmake` loads the `MariaDB` component only when
  `Threads::Threads` AND `MariaDBConnectorC::MariaDBConnectorC` exist; it runs
  the bundled `FindMariaDBConnectorC.cmake` module (`find_package(MariaDBConnectorC
  3.4.11 QUIET MODULE)`), which accepts ONLY a shared `libmariadb` whose
  headers+library share one prefix and reports `MARIADB_PACKAGE_VERSION`.
- Documented closures (PUBLIC_API_REFERENCE.md §"Targets and dependency
  closure"): Database = none; DatabasePool = Database+Threads; DatabaseHost =
  DatabasePool+Database+Core; MariaDB = Database+Threads+external shared
  Connector/C >= 3.4.11. `HishaFramework::MariaDB` and `::DatabaseHost` are
  STATIC IMPORTED targets.
- Installed database recipes: generic-contracts-pool-host, host-configured-connection,
  standalone-explicit-connection, prepared-statements-and-crud,
  transactions-and-failure-handling, bounded-connection-pooling. Database
  examples installed: database-minimal-connect, -standalone-connect,
  -prepared-crud, -transactions, -pool.
- Key contracts verified directly in installed headers: `Database.hpp`
  (Result/Error/SecretValue/ICredentialSource/TlsMode/ConnectionOptions/
  IConnectionFactory with configured zero-arg `connect()` whose base default
  rejects unconfigured use; IConnection/IStatement/IResult read APIs),
  `host/DatabaseModule.hpp` (lazy `start()`, initialize validates config and
  publishes the factory; `database_module_id = "database"`),
  `mariadb/MariaDbProvider.hpp` (`create_factory()`,
  `compiled_connector_version()`, `runtime_connector_version()`,
  `minimum_connector_version = "3.4.11"`).
- Recipe `host-configured-connection.md` readiness evidence: real
  `SELECT DATABASE()` matching the configured database plus non-empty
  `SHOW SESSION STATUS LIKE 'Ssl_cipher'`; `DatabaseModule::start()` is NOT
  connectivity evidence; release connections before Host shutdown.

### MariaDB Connector/C (consumer-supplied runtime requirement)
- System default `libmariadb-dev` = Connector/C **3.4.9** — BELOW the required
  3.4.11; verified it is correctly rejected: configure without
  `MariaDBConnectorC_ROOT` fails exit 1 with "HishaFramework component MariaDB
  requires shared MariaDB Connector/C >= 3.4.11".
- Two compliant installs found (both report `MARIADB_PACKAGE_VERSION "3.4.11"`):
  - `~/.local/mariadb-connector-c/3.4.11` (shared `libmariadb.so.3`; matches
    producer build-tree name `hisha-build-3.4.11`) — RECOMMENDED.
  - `~/.local/mariadb-connector-c/3.4.11-manual` (different build bytes).
- Runtime deps of the shared library: `libssl.so.3`, `libcrypto.so.3`,
  `libz.so.1` — all present system-wide (`ldd`, no "not found").
- Smoke probe (outside repo, `/tmp/opencode/k1007-db-smoke`; removed after
  Phase B): configure with `-DMariaDBConnectorC_ROOT=.../3.4.11` exit 0;
  build exit 0; run exit 0 printing
  `compiled_connector_version=3.4.11`, `runtime_connector_version=3.4.11`,
  `minimum_connector_version=3.4.11`; `ldd` resolves `libmariadb.so.3` to the
  chosen prefix; all SDK static libs resolve inside the installed prefix.

### `.local/database.env`
- Exists; 290 bytes (stat metadata only). **Contents never read, printed, or
  copied**, per assignment. The installed example README pairs
  `source /path/to/.local/database.env` with the documented variable names
  `HISHA_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE`, which strongly suggests the
  env file uses those names, but this is NOT verified. Owner decision D2 in the
  proposal covers confirmation or redacted name-only inspection.

## Decisions and approvals
- Phase A investigation/design: AUTHORIZED (this assignment).
- **Phase B implementation: APPROVED by owner 2026-12-14 (D1).** Implement the
  minimal HishaFramework database integration described in the Phase A proposal;
  preserve all K1007-001 functionality and existing tests.
- **D2 — Database configuration: APPROVED with restrictions.** Inspecting
  `.local/database.env` to identify variable names/structure is authorized;
  credential values must never be printed, logged, copied into evidence, or
  exposed; the file must not be modified; existing configuration is used where
  compatible; no invented credentials and no silent semantic changes.
  - Executed: name-only inspection confirmed the file defines exactly
    `KEPLER_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE` (6 `export NAME=` lines,
    unquoted). Values were never displayed. Compatibility checked by equality
    test only: HOST=127.0.0.1, NAME=kepler1007, PORT=3306, USER/PASSWORD
    non-empty, CA_FILE non-empty and readable. The application reads these
    existing `KEPLER_DB_*` names (no invented names, no semantic changes).
- **D3 — Database location and TLS: APPROVED.** MariaDB runs locally on
  Nitro5Laptop; database `kepler1007` has no tables/data; use loopback
  127.0.0.1; a local-loopback TLS verification exception is permitted if
  required by the SDK and existing server configuration; do not disable server
  TLS enforcement or weaken server security; inspect actual SDK/server
  requirements before selecting settings; stop and report a blocker if a
  connection cannot be established without unauthorized changes.
  - Server inspected (read-only): `mariadbd` listening on 127.0.0.1:3306;
    `/etc/mysql/mariadb.conf.d/99-local-tls.cnf` sets ssl_ca/ssl_cert/ssl_key,
    `require_secure_transport = ON`, `tls_version = TLSv1.2,TLSv1.3`. Server
    key/cert are root-owned (not readable; not escalated). Client CA
    (`KEPLER_DB_CA_FILE`) readable, CN=Nitro5Laptop Development Database CA.
    Because the server enforces TLS, `DisabledForLoopbackTest` is not viable.
  - Connectivity inspected with an authorized read-only throwaway probe:
    `TlsMode::VerifyIdentity` connects successfully and `SELECT DATABASE()`
    returns `kepler1007` (also works with `VerifyCa`). **Selected:
    `TlsMode::VerifyIdentity`** — the recipe-recommended, strongest mode, and
    it works, so no loopback TLS exception is needed and no server setting is
    changed. No blocker encountered.
- **D4 — Connector/C: APPROVED.** Use installed MariaDB Connector/C 3.4.11 at
  `~/.local/mariadb-connector-c/3.4.11`; do not modify the connector or the SDK.
  Supplied only via `-DMariaDBConnectorC_ROOT` at configure time, never
  hardcoded in tracked files.
- **D5 — Live database acceptance: APPROVED.** Authorized to connect to local
  `kepler1007` and run read-only verification queries (incl. `SELECT
  DATABASE()`); no schema/table/migration/insert/update/delete/user/server
  changes. Live acceptance kept separate from routine CTest via a dedicated
  `build/live-db/` configuration with `KEPLER_ENABLE_LIVE_DB_TESTS` default OFF,
  so live tests require deliberate selection and never run with unrestricted
  CTest.
- Owner also directed: do not begin K1007-003; do not stage or commit; report
  deviations/unresolved issues/unverified requirements explicitly.

## Commands and actual results

### Phase A (baseline investigation)

| # | Command (abridged) | Exit | Result |
|---|---|---|---|
| 1 | `git status --short --branch; git log --oneline -5; git rev-parse HEAD` | 0 | HEAD `46ab98d` = baseline; only untracked `assignments/K1007-002/` |
| 2 | `timeout 120s ctest --test-dir build/debug --output-on-failure` | 0 | 3/3 passed (baseline) |
| 3 | `timeout 120s ctest --test-dir build/release --output-on-failure` | 0 | 3/3 passed (baseline) |
| 4 | `stat .local/database.env` | 0 | exists, 290 bytes; contents not read |
| 5 | `grep MARIADB_PACKAGE_VERSION /usr/include/mariadb/mariadb_version.h` | 0 | system Connector/C = 3.4.9 (< 3.4.11) |
| 6 | filesystem search for mariadb_version.h / libmariadb.so outside /usr | 0 | two 3.4.11 installs under `~/.local/mariadb-connector-c/` |
| 7 | smoke: `cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/.local/hisha-sdk/0.2.1-mariadb -DMariaDBConnectorC_ROOT=$HOME/.local/mariadb-connector-c/3.4.11` (/tmp/opencode) | 0 | MariaDB component resolved |
| 8 | smoke: `cmake --build build` + `./build/smoke` | 0/0 | compiled=runtime=minimum=3.4.11; `smoke-ok`; ldd resolves chosen prefix; SDK libs from installed prefix |
| 9 | smoke negative: configure WITHOUT `MariaDBConnectorC_ROOT` | 1 | "requires shared MariaDB Connector/C >= 3.4.11" diagnostic |
| 10 | final hygiene: `git status --short`; `git diff --check`; newline/whitespace byte checks; `stat .local/database.env` | 0/0 | only `?? assignments/K1007-002/`; no trailing whitespace; single final newline both docs; env file untouched (mtime 2026-12-09) |

### Phase B (implementation and verification)

Full transcript with complete outputs: `evidence/phase-b-verification.md`.

| # | Command (abridged) | Exit | Result |
|---|---|---|---|
| B1 | contract probe build+run (`/tmp/opencode/k1007-db-probe`, real CA + dummy CA) | 0/0 | validation contract recorded (see `evidence/phase-b-contract-probe.txt`); dummy readable CA satisfies validation; factory service absent on failure / published on success |
| B2 | read-only TLS/connectivity probe (`/tmp/opencode/k1007-tls-probe`, D3/D5) | 0 | `VerifyIdentity` and `VerifyCa` both connect; `SELECT DATABASE()` → `kepler1007`; server cert not readable (no escalation) |
| B3 | `cmake -S . -B build/debug` (new components + connector root) | 0 | Debug reconfigured with `COMPONENTS Core DatabaseHost MariaDB` |
| B4 | `cmake --build build/debug --parallel 2` | 0 | all targets built (after 2 compile fixes recorded in transcript §3) |
| B5 | `ctest --test-dir build/debug --output-on-failure` | 0 | **4/4 passed** (T1–T4); `ctest -N` → 4 tests, no live test |
| B6 | T4 direct run with all `KEPLER_DB_*` unset (Debug + Release) | 0 | env-independent deterministic negative test |
| B7 | `cmake -S . -B build/release` + build + `ctest` | 0/0/0 | **4/4 passed**; no live test registered |
| B8 | `kepler1007-db-connect` with no/partial env | 1/1 | refuses to run, names only, before any network I/O |
| B9 | `cmake -S . -B build/negative-discovery-check -DCMAKE_DISABLE_FIND_PACKAGE_HishaFramework=ON` | 1 | "A REQUIRED package cannot be disabled"; scratch removed |
| B10 | `cmake -S . -B build/live-db ... -DKEPLER_ENABLE_LIVE_DB_TESTS=ON` + build | 0/0 | dedicated live config; `-N` lists 5 tests incl. T6 |
| B11 | `set -a; . .local/database.env; set +a; ctest --test-dir build/live-db -R kepler_live_db_acceptance` | 0 | **1/1 passed**; `database=kepler1007`, `tls_cipher_present=yes`, `connection_close=ok`, `host_shutdown=ok` |
| B12 | post-run read-only table count probe | 0 | `table_count=0` — no persistent objects created (V7) |
| B13 | link.txt + ldd + CMakeCache inspection | 0 | SDK libs + connector resolve to installed prefixes; no producer trees; live option OFF in debug/release, ON only in live-db |
| B14 | grep tracked files for hardcoded prefixes / credential values | 0 | NONE found; env file size/mtime unchanged |
| B15 | final hygiene: `git status --short`; `git diff --check`; assert scan; whitespace/newline checks | 0 | only intended changes; `git diff --check` clean; no assert usage; single final newlines |

## Blockers and open questions
- No Phase A blockers. Open owner decisions D1–D5 recorded in
  `phase-a-proposal.md` §12 (approval gate, env variable names, live TLS
  policy, Connector/C prefix choice, live-test gating mechanism).
- Phase B must probe the exact `DatabaseModule::initialize` validation error
  contract against the installed static library before asserting specific
  error codes in the deterministic negative test (implementation is not in
  public headers). Marked NOT RUN here.
  - **RESOLVED in Phase B (B1):** contract probed before assertions were
    written; T4 asserts only observed behavior. See
    `evidence/phase-b-contract-probe.txt`.
- No outstanding blockers or open questions after Phase B.

## Handoff / next action
Phase B complete: implementation, Debug/Release verification (4/4 each),
deterministic negative paths, negative discovery check, and the separately
authorized read-only live acceptance (PASSED: `database=kepler1007`, TLS
cipher present, clean close/shutdown, `table_count=0`). All evidence under
`evidence/`. Stopped at the assignment boundary — K1007-003 NOT started,
nothing staged or committed. All throwaway probes and temp logs this
assignment created under `/tmp/opencode/` (`k1007-db-smoke`,
`k1007-db-probe`, `k1007-tls-probe`, `k1007-probe`, and Phase A/B scratch
logs) were removed after their outputs were recorded in evidence.
