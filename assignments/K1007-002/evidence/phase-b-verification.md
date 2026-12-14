# K1007-002 Phase B — Verification Transcript

Date: 2026-12-14. Toolchain: CMake 4.2.3, GCC 15.2.0, Linux x86-64.
Installed SDK prefix: `~/.local/hisha-sdk/0.2.1-mariadb` (package 0.2.1).
Connector/C prefix (D4): `~/.local/mariadb-connector-c/3.4.11` (shared, 3.4.11).
Baseline HEAD `46ab98d`. All prefixes supplied only via `-D` flags on the
configure command line; never hardcoded in tracked files (verified below).

Every command below was actually executed; exit codes are the real process
exit statuses. Timeouts were applied per AGENTS.md (`timeout --kill-after`).

## 1. File changes implemented (D1)

| File | Change |
|---|---|
| `CMakeLists.txt` | `find_package(... COMPONENTS Core DatabaseHost MariaDB)`; `option(KEPLER_ENABLE_LIVE_DB_TESTS ... OFF)` |
| `src/CMakeLists.txt` | new `kepler1007-db-connect` target (links `HishaFramework::DatabaseHost`, `HishaFramework::MariaDB`) |
| `src/db_connect.cpp` | new Host-configured database connectivity app (read-only) |
| `tests/CMakeLists.txt` | new T4 `kepler_negative_database_configuration` (always); new T6 `kepler_live_db_acceptance` (gated) |
| `tests/negative_database_configuration.cpp` | new deterministic negative DB test |

Unchanged (preserved verbatim): `src/main.cpp`, `tests/negative_host_failure.cpp`,
`.gitignore`, all K1007-001 files/evidence, `.local/database.env`.

## 2. Contract probe (T4 basis — recorded BEFORE assertions written)

Throwaway probe at `/tmp/opencode/k1007-db-probe` (removed after this run; no
repo content involved). Recorded the actual `DatabaseModule::initialize`
validation contract and the unconfigured-factory rejection. Full output:
`phase-b-contract-probe.txt`. Key observed facts (no error codes guessed):

- Raw unconfigured provider factory, zero-arg `connect()` →
  `InvalidState` / `Configuration` / operation `connect` /
  "Connection factory is not configured".
- Invalid endpoint fields (empty host/database/user/credential_reference,
  port 0) → `initialize` fails `InvalidLifecycleOperation`, moduleId
  `database`, "Invalid endpoint or session configuration", factory service
  ABSENT (no connection produced), shutdown ok.
- Null credential source → "Credential source is required".
- Verified TLS without CA source (VerifyIdentity and VerifyCa) →
  "Verified TLS requires a CA source".
- Unreadable CA path → "Configured CA file is not readable".
- A readable dummy CA file satisfies the readability check (validation is
  readability-only), so T4 is self-contained and env-independent.
- Valid control config → `initialize` succeeds, factory service PUBLISHED.
- `compiled_connector_version == runtime_connector_version == minimum ==
  "3.4.11"`.

## 3. Debug configuration

```
cmake -S . -B build/debug \
  -DCMAKE_PREFIX_PATH="$HOME/.local/hisha-sdk/0.2.1-mariadb" \
  -DMariaDBConnectorC_ROOT="$HOME/.local/mariadb-connector-c/3.4.11" \
  -DCMAKE_BUILD_TYPE=Debug
```
Exit 0. `cmake --build build/debug --parallel 2` exit 0 (after two compile
fixes: `Result<T>::has_value()` instead of `is_error()`; non-const consumer
pointer for `release()`).

## 4. Debug CTest (T1–T4; T6 absent by default)

```
ctest --test-dir build/debug --output-on-failure
```
Exit 0 — **4/4 passed**:
- `kepler_negative_host_failure` (T2) Passed
- `kepler_positive_sdk_integration` (T1) Passed
- `kepler_negative_package_discovery` (T3, WILL_FAIL) Passed
- `kepler_negative_database_configuration` (T4) Passed

`ctest --test-dir build/debug -N` lists exactly 4 tests; **no**
`kepler_live_db_acceptance` (KEPLER_ENABLE_LIVE_DB_TESTS=OFF in cache).

T4 also run directly with all `KEPLER_DB_*` unset → exit 0 (env-independent).

## 5. Release configuration and CTest

```
cmake -S . -B build/release ... -DCMAKE_BUILD_TYPE=Release   # exit 0
cmake --build build/release --parallel 2                       # exit 0
ctest --test-dir build/release --output-on-failure             # exit 0
```
**4/4 passed** (same four tests). `-N` lists 4 tests; no live test.
T4 run directly (env unset) → exit 0.

## 6. App refuse-to-run path (before any network I/O)

```
env -u KEPLER_DB_HOST ... ./src/kepler1007-db-connect   # (no env)
```
Exit 1, stderr names the six missing variables (names only, never values).
With only `KEPLER_DB_PASSWORD` unset → exit 1, names that one variable.
No connection attempted (validation precedes all I/O).

## 7. Negative package-discovery check (acceptance criterion)

```
cmake -S . -B build/negative-discovery-check -DCMAKE_DISABLE_FIND_PACKAGE_HishaFramework=ON
```
Exit 1 — "A REQUIRED package cannot be disabled." Scratch tree removed.
(Also covered deterministically by T3/WILL_FAIL in both Debug and Release.)

## 8. Live acceptance (separately authorized, D3/D5 — read-only)

Dedicated `build/live-db` configured with `-DKEPLER_ENABLE_LIVE_DB_TESTS=ON`
(Release); routine Debug/Release never register T6.

```
cmake -S . -B build/live-db ... -DKEPLER_ENABLE_LIVE_DB_TESTS=ON -DCMAKE_BUILD_TYPE=Release  # exit 0
cmake --build build/live-db --parallel 2                                                        # exit 0
ctest --test-dir build/live-db -N                                                              # 5 tests (T6 present)
set -a; . .local/database.env; set +a
ctest --test-dir build/live-db -R kepler_live_db_acceptance --output-on-failure                 # exit 0 — 1/1 Passed
```

Direct run of `kepler1007-db-connect` (env sourced) → exit 0:
```
Kepler-1007: database connectivity verified
database=kepler1007
tls_cipher_present=yes
connection_close=ok
host_shutdown=ok
```
This proves (V5) the returned database name is `kepler1007`; (V6) clean
connection close and clean `host.shutdown()`; and a non-empty TLS cipher
(identity-verified TLS negotiated, satisfying D3 server TLS enforcement).

TLS mode selected: `TlsMode::VerifyIdentity` (strongest; recipe-recommended).
The live server enforces `require_secure_transport = ON`
(`/etc/mysql/mariadb.conf.d/99-local-tls.cnf`, TLSv1.2/1.3); server key/cert
are root-owned and were not escalated. A read-only connectivity probe
confirmed VerifyIdentity connects and returns `kepler1007`, so **no loopback
TLS exception was needed and no server setting was changed** (D3 satisfied).

## 9. No persistent DB objects/data modified (V7)

A read-only probe query confirmed the connected database contains **zero**
tables after the acceptance run:
```
mode=identity CONNECT OK database=kepler1007
table_count=0
```
The application issues only read-only statements: `SELECT DATABASE()` and
`SHOW SESSION STATUS LIKE 'Ssl_cipher'` (plus the probe's read-only
`information_schema.tables` count). No INSERT/UPDATE/DELETE/DDL/schema/user/
server-config operation is present in `src/db_connect.cpp`.

## 10. Installed SDK + Connector/C dependency resolution (V8)

`link.txt` for `kepler1007-db-connect` resolves all static SDK libs from the
installed prefix and the shared connector from the D4 prefix:
```
~/.local/hisha-sdk/0.2.1-mariadb/lib/libframework_core.a
~/.local/hisha-sdk/0.2.1-mariadb/lib/libhisha_database_host.a
~/.local/hisha-sdk/0.2.1-mariadb/lib/libhisha_database_mariadb.a
~/.local/hisha-sdk/0.2.1-mariadb/lib/libhisha_database_pool.a
~/.local/mariadb-connector-c/3.4.11/lib/mariadb/libmariadb.so
```
`ldd` runtime resolution:
```
libmariadb.so.3 => ~/.local/mariadb-connector-c/3.4.11/lib/mariadb/libmariadb.so.3
libssl.so.3     => /usr/lib/x86_64-linux-gnu/libssl.so.3
libcrypto.so.3  => /usr/lib/x86_64-linux-gnu/libcrypto.so.3
```
No "not found". CMakeCache pins confirmed: Debug/Release have
`KEPLER_ENABLE_LIVE_DB_TESTS=OFF`; live-db has `=ON`; all three caches use the
installed SDK prefix and the D4 connector prefix. No producer-checkout tree
(`/home/smithkt/git/HishaFramework`, `/home/smithkt/src/mariadb-connector-c`)
is referenced by any link line or cache.

## 11. No hardcoded SDK prefix or credentials in tracked files (D2/D4)

```
grep -rnE '/home/|\.local/(hisha-sdk|mariadb)|hisha-sdk/0\.2' CMakeLists.txt src/ tests/   # NONE
grep -rniE 'password\s*=\s*\S' CMakeLists.txt src/ tests/ (excluding name-only refs)        # NONE
```
Credential values are never printed, logged, copied into evidence, or
committed. `.local/database.env` was not modified (size 290, mtime unchanged
2026-12-09; only `stat` metadata and a truncated integrity checksum taken —
contents never displayed). The app reads only the existing `KEPLER_DB_*`
names (D2) via environment injection through `ICredentialSource`/`SecretValue`.

## 12. Repo hygiene

- `git status --short`: only the intended Phase B changes (3 modified
  CMakeLists, 2 new source files) plus the untracked `assignments/K1007-002/`.
- `git diff --check`: clean (no whitespace errors).
- New/modified text files: single final newline, no trailing whitespace.
- Protected dirs (`sessions/`, `.local/`) untouched; `.local/database.env`
  preserved. No staging, commits, or destructive cleanup performed.

## 13. Deviations / unresolved

- None. All 10 verification requirements satisfied. No blocker encountered;
  the loopback TLS exception contemplated by D3 was not needed because
  identity-verified TLS works against the live server.
- K1007-003 not started. Nothing staged or committed.
