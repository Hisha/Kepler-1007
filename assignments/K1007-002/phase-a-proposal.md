# K1007-002 — Phase A Proposal: HishaFramework Database Integration

Date: 2026-12-14
Status: **FOR OWNER REVIEW — Phase B not started**
Baseline: HEAD `46ab98d` (accepted baseline; verified unchanged before work)

## 1. Scope and authority

This proposal covers **Phase A only** of
`assignments/K1007-002/assignment.md`: investigation and design of reliable
MariaDB connectivity through the installed HishaFramework 0.2.1-mariadb SDK.
No application code, tests, CMake, `.gitignore`, or credentials were modified.
Phase B begins only after explicit owner approval (decision D1, §12).

## 2. Instructions read

- `AGENTS.md` (project instructions)
- `assignments/K1007-002/assignment.md` (Phase A authorization and steps)
- `assignments/K1007-001/assignment-progress.md` (baseline verification record)
- `.opencode/skills/hishaframework/SKILL.md` (installed-SDK consumer routing)
- Installed SDK references (authoritative for this design):
  `SDK_VARIANT.md`, `recipes/README.md`,
  `recipes/database/generic-contracts-pool-host.md`,
  `recipes/database/host-configured-connection.md`,
  `recipes/database/standalone-explicit-connection.md`,
  `PUBLIC_API_REFERENCE.md` (targets/dependency closure),
  `AI_ASSISTED_DEVELOPMENT.md`, `OPERATIONS.md` (database guidance),
  `examples/HishaFramework/database-minimal-connect/` (CMakeLists, README,
  main.cpp), and public headers `hisha/database/Database.hpp`,
  `hisha/database/host/DatabaseModule.hpp`,
  `hisha/database/mariadb/MariaDbProvider.hpp`,
  `hisha/database/pool/ConnectionPool.hpp` (structure only; pooling out of
  scope).

## 3. Repository baseline (actual, recorded)

- Branch `master`; HEAD `46ab98d1b64820c61e105538f988dbba3f2d2b09`, equal to
  the accepted baseline named in the assignment. Working tree clean except the
  untracked `assignments/K1007-002/` directory (this assignment's files).
- Existing project state (from K1007-001, all verified passing):
  - Root `CMakeLists.txt`: `find_package(HishaFramework 0.2 CONFIG REQUIRED
    COMPONENTS Core)`; C++20, extensions off; `enable_testing()`.
  - `src/`: `kepler1007` executable (Core Host lifecycle, services, events).
  - `tests/`: T1 `kepler_positive_sdk_integration` (runs the app binary),
    T2 `kepler_negative_host_failure` (SDK startup-failure/rollback path),
    T3 `kepler_negative_package_discovery` (WILL_FAIL configure check).
- Baseline re-run (non-destructive, 2026-12-14):
  - `ctest --test-dir build/debug --output-on-failure` → **3/3 passed, exit 0**
  - `ctest --test-dir build/release --output-on-failure` → **3/3 passed, exit 0**
  - Both caches already use
    `-DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`.
- Toolchain (per K1007-001 records, reconfirmed via smoke build): CMake 4.2.3,
  GCC 15.2.0, Linux x86-64.

## 4. Installed SDK inspection (0.2.1-mariadb)

Prefix: `~/.local/hisha-sdk/0.2.1-mariadb` (owner-selected in K1007-001;
package version 0.2.1 per `HishaFrameworkConfigVersion.cmake` /
`SDK_VARIANT.md`).

### 4.1 Components relevant to this assignment

| Component | Target | Closure (PUBLIC_API_REFERENCE) |
|---|---|---|
| `Core` | `HishaFramework::Core` (STATIC) | none (already used) |
| `Database` | `HishaFramework::Database` | none |
| `DatabasePool` | `HishaFramework::DatabasePool` | Database, Threads |
| `DatabaseHost` | `HishaFramework::DatabaseHost` (STATIC) | DatabasePool, Database, Core |
| `MariaDB` | `HishaFramework::MariaDB` (STATIC) | Database, Threads, **external shared Connector/C >= 3.4.11** |

`HishaFrameworkConfig.cmake` handles the `MariaDB` component by loading
Database + Threads and then running the bundled `FindMariaDBConnectorC.cmake`
module (`find_package(MariaDBConnectorC 3.4.11 QUIET MODULE)`). That module:

- accepts **only a shared** `libmariadb` (static Connector/C is explicitly not
  a supported contract);
- reads `MARIADB_PACKAGE_VERSION` from `mariadb_version.h` and enforces
  `>= 3.4.11`;
- requires headers and library to come from **one prefix**;
- accepts an override via `MariaDBConnectorC_ROOT` (passed to the consumer's
  configure; ignored by unrelated components).

If the connector is missing or too old, the `MariaDB` component is reported
unavailable and a `REQUIRED` `find_package` fails with an actionable
diagnostic (verified empirically, §6).

### 4.2 Public API contracts verified in installed headers

- `Database.hpp`: typed `Result<T>`/`Error` contracts (code, classification,
  operation, `safe_message`, sqlstate, native code, retryable);
  `SecretValue` (move-only, zeroizing); `ICredentialSource::load(reference)`;
  `TlsMode::{VerifyIdentity, VerifyCa, DisabledForLoopbackTest}`;
  `ConnectionOptions` (host, port 3306 default, database, user,
  `credential_reference`, TLS options, finite timeouts, charset/time zone);
  `DatabaseLimits` defaults; `IConnection` (`prepare`, `begin`, `ping`,
  `close`, `is_usable`), `IStatement::query`, `IResult` (`next`/`cell`).
- `IConnectionFactory`: the **configured zero-argument `connect()`** is the
  Host-adapter path; the base default implementation **rejects** it on
  unconfigured provider factories (`InvalidState`, "Connection factory is not
  configured"); the explicit 3-argument `connect(options, limits, credentials)`
  belongs to standalone provider factories only.
- `host/DatabaseModule.hpp`: `DatabaseModuleConfig` = connection options +
  limits + `shared_ptr<ICredentialSource>` + optional pool config.
  `initialize()` validates local configuration and publishes an
  `IConnectionFactory` service; `start()` is **lazy** (no auth/network I/O);
  module id `"database"`; already-returned connections are independently owned
  and never closed by the module.
- `mariadb/MariaDbProvider.hpp`: `create_factory()`,
  `compiled_connector_version()`, `runtime_connector_version()`,
  `minimum_connector_version = "3.4.11"`.

### 4.3 Installed documentation/examples relevant to the design

- Recipe `database/host-configured-connection.md` — "first database step":
  `DatabaseModule` + configured zero-argument `connect()`. Readiness evidence
  must be **real query results** (`SELECT DATABASE()` matching the configured
  database; non-empty `SHOW SESSION STATUS LIKE 'Ssl_cipher'` proves reported
  session encryption, not identity verification). `DatabaseModule::start()`
  is explicitly NOT connectivity evidence. Release statements/results/
  connection before Host shutdown.
- Recipe `database/standalone-explicit-connection.md` — direct provider use
  without Host (alternative design; see §8 rationale).
- Example `database-minimal-connect` — installed reference implementation of
  the Host-configured path, including an `EnvironmentCredentialSource`
  pattern, env-driven `ConnectionOptions`, session verification, and ordered
  release. Required environment variable names documented there:
  `HISHA_DB_HOST`, `HISHA_DB_PORT`, `HISHA_DB_NAME`, `HISHA_DB_USER`,
  `HISHA_DB_PASSWORD` (via credential source, never command line),
  `HISHA_DB_CA_FILE`.
- `AI_ASSISTED_DEVELOPMENT.md` — database invariants; secrets only through
  `ICredentialSource`/environment injection; Connector/C supplied
  via `-DMariaDBConnectorC_ROOT`; source secrets in the same shell as
  execution.

## 5. MariaDB Connector/C: requirements and available installs

- **Requirement**: shared Connector/C **>= 3.4.11**, one prefix containing
  `include/mariadb/mariadb_version.h` and `lib/mariadb/libmariadb.so`. The SDK
  itself was compiled against 3.4.11 (smoke probe reports
  `compiled_connector_version=3.4.11`).
- **System default is non-compliant**: `libmariadb-dev` reports
  `MARIADB_PACKAGE_VERSION "3.4.9"` (< 3.4.11). Verified rejected: configure
  without `MariaDBConnectorC_ROOT` fails (exit 1) with
  "HishaFramework component MariaDB requires shared MariaDB Connector/C >=
  3.4.11; set MariaDBConnectorC_ROOT to its installation prefix".
- **Two compliant installs found** (both `MARIADB_PACKAGE_VERSION "3.4.11"`):

  | Prefix | Shared lib | Notes |
  |---|---|---|
  | `~/.local/mariadb-connector-c/3.4.11` | `lib/mariadb/libmariadb.so.3` (559,808 B) | matches producer build-tree name `hisha-build-3.4.11`; **recommended (D4)** |
  | `~/.local/mariadb-connector-c/3.4.11-manual` | `lib/mariadb/libmariadb.so.3` (455,368 B) | different build; fallback if owner prefers |

- **Runtime dependencies** of the shared library (ldd, all satisfied):
  `libssl.so.3`, `libcrypto.so.3`, `libz.so.1` from the system.
- Prefixes are machine-specific and will be supplied **only** via
  `-DMariaDBConnectorC_ROOT` on the configure command line — never hardcoded
  in tracked files (AGENTS.md rule).

## 6. Smoke-test evidence (Phase A, outside the repository)

Throwaway probe at `/tmp/opencode/k1007-db-smoke` (removed after owner review;
no repo content involved):

| Step | Command (abridged) | Exit | Result |
|---|---|---|---|
| 1 | `cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/.local/hisha-sdk/0.2.1-mariadb -DMariaDBConnectorC_ROOT=$HOME/.local/mariadb-connector-c/3.4.11 -DCMAKE_BUILD_TYPE=Release` | 0 | `HishaFramework` found with `COMPONENTS Core DatabaseHost MariaDB` |
| 2 | `cmake --build build` | 0 | links `libhisha_database_host.a`, `libhisha_database_pool.a`, `libhisha_database_mariadb.a`, `libframework_core.a` — all from the installed prefix; includes `-isystem <prefix>/include` |
| 3 | `./build/smoke` | 0 | `compiled_connector_version=3.4.11`, `runtime_connector_version=3.4.11`, `minimum_connector_version=3.4.11`; `ldd` resolves `libmariadb.so.3` to the chosen prefix |
| 4 | negative: configure WITHOUT `MariaDBConnectorC_ROOT` | **1** | documented "requires shared MariaDB Connector/C >= 3.4.11" diagnostic; system 3.4.9 correctly refused |

Conclusion: the component selection, dependency closure, and connector
override all work against the installed package as documented. No database
access occurred in any smoke step.

## 7. Database configuration contract and `.local/database.env`

- `.local/database.env` **exists** (290 bytes, stat metadata only). Its
  contents were **never read, printed, or copied**, per the assignment.
- The installed example README pairs `source /path/to/.local/database.env`
  with the documented variable names
  `HISHA_DB_HOST / HISHA_DB_PORT / HISHA_DB_NAME / HISHA_DB_USER /
  HISHA_DB_PASSWORD / HISHA_DB_CA_FILE`. This strongly suggests the env file
  uses those names, **but that is unverified evidence, not a guarantee** —
  the assignment forbids inventing variable names, so this must be resolved
  by owner decision D2 before live acceptance:
  - (a) owner confirms the env file uses exactly the documented names; or
  - (b) owner authorizes a **redacted, name-only inspection** that prints
    variable names and never values, e.g.:
    `sed -n 's/^[[:space:]]*export[[:space:]]*\([A-Za-z_][A-Za-z0-9_]*\)=.*/\1/p' .local/database.env`
    (optionally also plain `NAME=` lines; output is a list of names only); or
  - (c) owner supplies the authoritative names.
- Until D2 is resolved, Phase B can still implement everything **except**
  verified live acceptance: deterministic tests do not read the env file, and
  the integration executable will use the documented names with a clear
  runtime diagnostic when a variable is missing. Live acceptance stays
  **NOT RUN** if names cannot be confirmed.
- Planned secure usage: the integration executable reads configuration only
  from environment variables at runtime; the password is loaded through an
  `ICredentialSource` implementation (example pattern) and wrapped in
  `SecretValue`; nothing is logged, committed, or echoed. The env file is
  sourced by the operator in the execution shell only.

## 8. Selected integration design

**Chosen path: Host-configured `DatabaseModule` + zero-argument `connect()`**
(recipe `host-configured-connection.md`, example `database-minimal-connect`).

Rationale:
- The Kepler-1007 application is already Host-managed (K1007-001); the
  recipe designates this as the "first database step" and the project should
  exercise the same Host lifecycle pattern it already uses.
- It keeps module lifecycle validation (config validation at `initialize()`),
  service publication, and ordered shutdown inside the verified Core model.
- The standalone explicit-factory path (`standalone-explicit-connection.md`)
  is a viable smaller alternative but bypasses the Host adapter the project
  is built around; it remains a documented fallback if the owner prefers it.

Explicitly **out of scope** (per assignment): connection pooling,
transactions, CRUD beyond read-only verification, schema/migrations, user or
permission changes, server configuration, any non-database features.

### Application behavior (new executable `kepler1007-db-connect`)

1. Build `ConnectionOptions` from environment variables (documented names,
   pending D2) with `TlsMode::VerifyIdentity` + CA file and finite timeouts
   (5 s defaults, per recipe).
2. Construct `DatabaseModuleConfig` with default `DatabaseLimits{}` and an
   environment-backed `ICredentialSource` for the password reference.
3. Register a consumer module (depends on `"database"`) and
   `hisha::database::host::DatabaseModule(config,
   hisha::database::mariadb::create_factory())` with `framework::Host`.
4. `initialize_modules()` / `start_modules()`; then call the configured
   zero-argument `factory->connect()` and check the `Result`. **`start()`
   alone is never reported as connectivity.**
5. Prove real communication read-only: `SELECT DATABASE()` must return the
   configured database name (exactly one row); `SHOW SESSION STATUS LIKE
   'Ssl_cipher'` is checked per recipe (cipher-presence semantics as
   documented; TLS policy for the live endpoint is owner decision D3).
6. Release statement/result/connection in order, then `host.shutdown()` and
   report its status (clean-disconnect evidence).
7. Print a success marker only after all checks pass; any failure prints a
   safe diagnostic (no credentials, no raw connection strings) and exits
   non-zero. No `assert` anywhere (Release-safe), matching project style.

The existing `kepler1007` executable and T1–T3 remain **unchanged**, so K1007-001
behavior and tests are preserved verbatim.

## 9. Test design

### Default suite (deterministic, database-independent — always runs)

| ID | Test | Content | DB access |
|---|---|---|---|
| T1 | `kepler_positive_sdk_integration` | existing app execution (unchanged) | none |
| T2 | `kepler_negative_host_failure` | existing Core failure-path test (unchanged) | none |
| T3 | `kepler_negative_package_discovery` | existing WILL_FAIL discovery check (unchanged) | none |
| T4 | `kepler_negative_database_configuration` (new) | deterministic database failure paths: (a) `DatabaseModule` with invalid `ConnectionOptions` → `initialize_modules()` fails with a Configuration-classified error and no connection is produced; (b) zero-argument `connect()` on a raw, unconfigured provider factory → `InvalidState` rejection per the `Database.hpp` contract; (c) provider version contract: `compiled_connector_version() >= minimum_connector_version` and `runtime_connector_version()` matches the compiled version (proves provider linkage resolves to a compliant connector) | none |
| T5 | (folded into T4 unless owner prefers separate) | — | — |

**Important honesty constraint for T4(a):** the exact validation error code of
`DatabaseModule::initialize()` is an implementation detail of the installed
static library, not documented in the public header. Phase B will first run a
small probe against the installed SDK to record the actual contract (as
K1007-001 did for Host rollback semantics), then write assertions matching
observed behavior. No error code will be guessed. **NOT RUN** in Phase A.

### Live acceptance (opt-in, separately authorized — never implicit)

| ID | Test | Gating | Behavior |
|---|---|---|---|
| T6 | `kepler_live_db_acceptance` (new) | Registered **only** when the project is configured with `-DKEPLER_ENABLE_LIVE_DB_TESTS=ON` (default `OFF`). Default Debug/Release suites never contain it. Execution additionally requires explicit owner authorization and the environment sourced from `.local/database.env` (names per D2); the executable refuses to run (non-zero exit, before any network I/O) if any required variable is missing. | Runs `kepler1007-db-connect`: read-only `SELECT DATABASE()` (+ TLS cipher check per D3), verifies configured database match and clean `host.shutdown()`. **No writes, no schema, no mutations of any kind.** |

Proposed gating mechanism (owner decision D5 to confirm): a CMake option in
the root `CMakeLists.txt` plus runtime environment enforcement. A dedicated
Git-ignored `build/live-db/` directory will be used for the live build so
routine `build/debug`/`build/release` never register T6.

## 10. Proposed minimal file changes (Phase B, on approval)

```
CMakeLists.txt                          (modify)
  - COMPONENTS Core DatabaseHost MariaDB
  - option(KEPLER_ENABLE_LIVE_DB_TESTS ... OFF)
src/CMakeLists.txt                      (modify)
  - add kepler1007-db-connect (links DatabaseHost, MariaDB, Threads)
src/db_connect.cpp                      (new, ~250 lines, example-pattern)
tests/CMakeLists.txt                    (modify)
  - T4 kepler_negative_database_configuration (always)
  - T6 kepler_live_db_acceptance (gated by KEPLER_ENABLE_LIVE_DB_TESTS)
tests/negative_database_configuration.cpp (new)
```

Unchanged: `src/main.cpp`, `tests/negative_host_failure.cpp`, `.gitignore`
(`build/` and `/.local/` rules already cover everything needed), all K1007-001
files and evidence, `.local/database.env` (never touched).

### Build/test commands (Phase B)

```bash
# Debug (reconfigure existing ignored directory with the new components)
cmake -S . -B build/debug \
  -DCMAKE_PREFIX_PATH="$HOME/.local/hisha-sdk/0.2.1-mariadb" \
  -DMariaDBConnectorC_ROOT="$HOME/.local/mariadb-connector-c/3.4.11" \
  -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure        # T1–T4; no T6

# Release (same flags, -DCMAKE_BUILD_TYPE=Release, build/release)

# Live acceptance ONLY after separate explicit authorization (D1–D3 resolved):
cmake -S . -B build/live-db \
  -DCMAKE_PREFIX_PATH="$HOME/.local/hisha-sdk/0.2.1-mariadb" \
  -DMariaDBConnectorC_ROOT="$HOME/.local/mariadb-connector-c/3.4.11" \
  -DKEPLER_ENABLE_LIVE_DB_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/live-db --parallel 2
set -a; source .local/database.env; set +a
ctest --test-dir build/live-db -R kepler_live_db_acceptance --output-on-failure
```

Note: adding the `DatabaseHost`/`MariaDB` components makes
`MariaDBConnectorC_ROOT` (or a compliant system connector) mandatory for
**every** configure of this project, including routine Debug/Release. The
existing caches in `build/debug`/`build/release` will be reconfigured with
the flags above in Phase B.

### Evidence and rollback

- Evidence (commands, exit codes, outputs, resolved SDK/connector paths) goes
  under `assignments/K1007-002/evidence/` in Phase B.
- Rollback is trivially additive: revert the 3 modified files and delete the
  2 new files; nothing is committed or staged, and no existing behavior
  changes. The `/tmp/opencode/k1007-db-smoke` probe is removed after review.

## 11. Acceptance criteria mapping (Phase B obligations preview)

| Assignment criterion | How Phase B satisfies it |
|---|---|
| Proposal approved before implementation | Gate D1 (§12) |
| Database components/APIs verified | Done in Phase A (§4–§6); Phase B re-verifies resolved paths |
| No secrets exposed; env file unchanged | Env-only injection via `ICredentialSource`; file never opened by code except operator `source` at run time; D2 controls any inspection |
| K1007-001 Core behavior/tests preserved | T1–T3 untouched; `kepler1007` binary unchanged; regression re-run in both configs |
| Debug+Release configure/build/run/CTest pass | Commands in §10 |
| Deterministic failure-path tests in both configs | T4 (§9) |
| Live acceptance authorized/read-only/passed or NOT RUN | T6 gating + separate authorization (D3); otherwise reported NOT RUN |
| SDK origin + negative discovery check | Resolved-path inspection (link.txt/ldd) + existing T3 |
| No schema/writes/unrelated features | Read-only `SELECT DATABASE()` only; scope list §8 |
| Evidence/progress self-contained; root clean | `evidence/` + progress file; no root files |
| No unauthorized staging/commits/destructive ops | git discipline per AGENTS.md |

## 12. Owner decisions required

- **D1 — Phase B approval:** Approve this proposal (including the §10 file
  changes, §8 design, §9 test design) and authorize Phase B? Or request
  revisions.
- **D2 — `.local/database.env` variable names:** Choose one:
  (a) confirm the file defines exactly `HISHA_DB_HOST`, `HISHA_DB_PORT`,
  `HISHA_DB_NAME`, `HISHA_DB_USER`, `HISHA_DB_PASSWORD`, `HISHA_DB_CA_FILE`
  (the names documented by the installed example);
  (b) authorize the redacted **name-only** inspection in §7 (prints names,
  never values);
  (c) supply the authoritative names.
  Without this, live acceptance remains NOT RUN; deterministic tests are
  unaffected.
- **D3 — Live TLS/endpoint policy:** The recipe requires
  `TlsMode::VerifyIdentity` with a readable CA and forbids dropping
  verification as a workaround. Provide the CA file (and confirm the live
  endpoint offers TLS), **or** explicitly approve `DisabledForLoopbackTest`
  for a loopback-only acceptance run, **or** defer live acceptance (it will
  be reported NOT RUN).
- **D4 — Connector/C prefix:** Confirm `~/.local/mariadb-connector-c/3.4.11`
  (recommended; matches the producer build name) or the `3.4.11-manual`
  alternative. Both satisfy >= 3.4.11.
- **D5 — Live-test gating:** Confirm the `KEPLER_ENABLE_LIVE_DB_TESTS` CMake
  option (default OFF) + runtime environment enforcement + dedicated
  `build/live-db/` directory design (§9).

## 13. Risks and uncertainties

1. **Env-name mismatch (D2).** If `.local/database.env` uses different
   names, the integration executable must be adjusted before live runs.
   Mitigation: runtime diagnostic lists missing variables by name; no values.
2. **Validation contract unknown until probe.** `DatabaseModule::initialize`
   error codes are implementation details; T4(a) assertions will be written
   only after a Phase B probe against the installed library. NOT RUN now.
3. **TLS availability on the live server.** If the server lacks TLS, options
   are limited to D3 (CA, explicit loopback opt-in, or NOT RUN).
4. **Two 3.4.11 Connector builds.** Using the wrong one is possible but both
   report 3.4.11; D4 pins the choice; `ldd` evidence pins resolution.
5. **Connector prefix portability.** Binaries resolve `libmariadb.so.3` from
   the configured prefix's recorded location; moving the prefix requires
   reconfigure/rebuild (no ABI guarantee anyway per SDK docs).
6. **Reconfigure impact.** Existing `build/debug`/`build/release` caches need
   the new `-D` flags in Phase B; stale caches would fail configure with the
   documented diagnostic (fail-closed, acceptable).
7. **Live server availability.** If the server is unreachable or
   unauthorized, the assignment requires reporting NOT RUN, not PASS.

## 14. Boundaries observed during Phase A

- No application code, tests, CMake, or `.gitignore` changes; repository
  untouched except this assignment's two documents.
- `.local/database.env` never opened (only `stat` metadata: exists, 290
  bytes); no credential values appear anywhere in these documents.
- No database connection or server access of any kind; the smoke probe is
  link/run-only (`SELECT` never executed).
- Producer trees (`/home/smithkt/git/HishaFramework`,
  `/home/smithkt/src/mariadb-connector-c`) identified during searches and
  explicitly excluded; all verification used installed prefixes only.
- No staging, commits, or destructive cleanup; smoke artifacts confined to
  `/tmp/opencode/k1007-db-smoke` (pending removal after review).
- Unrun items are marked NOT RUN / PENDING throughout; nothing is claimed
  without executed evidence.