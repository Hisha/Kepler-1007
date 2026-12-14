# K1007-001 — Phase B Verification Evidence

Date: 2026-12-13
Authorization: Phase B approved by owner ("Approve Phase B as proposed").
All commands executed from `/home/smithkt/git/Kepler-1007` unless noted.
All exit codes below were observed, not inferred.

## 1. Files created (approved minimal layout)

| File | Purpose |
|---|---|
| `CMakeLists.txt` | Root: C++20, `CXX_EXTENSIONS OFF`, `find_package(HishaFramework 0.2 CONFIG REQUIRED COMPONENTS Core)`, `enable_testing()`, subdirectories |
| `src/CMakeLists.txt` | Application target `kepler1007`, links `HishaFramework::Core` |
| `src/main.cpp` | Positive SDK integration: Host lifecycle, service registration/lookup, typed events, dependency-ordered startup, explicit shutdown |
| `tests/CMakeLists.txt` | T1/T2/T3 CTest registrations (TIMEOUT set on every test) |
| `tests/negative_host_failure.cpp` | Negative SDK failure path with explicit checks (no `assert`) |

No `.gitignore` edit was needed (Q2 decision); no other files touched.

## 2. Resolved SDK paths (installed SDK, not producer tree)

From `build/release/CMakeCache.txt`, `build/release/src/CMakeFiles/kepler1007.dir/flags.make`,
and both `link.txt` files:

- `CMAKE_PREFIX_PATH:UNINITIALIZED=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb` (supplied externally; never hardcoded in tracked files — verified by grep)
- `HishaFramework_DIR:PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb/lib/cmake/HishaFramework`
- Compile include: `-isystem /home/smithkt/.local/hisha-sdk/0.2.1-mariadb/include`
- Link (both binaries): `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb/lib/libframework_core.a`
- `HishaFramework_VERSION` reported at configure: `0.2.1`
- Component requested: `Core` only (the sole required component; Database family
  present in this variant is neither requested nor linked)

Runtime linkage (`ldd build/release/src/kepler1007`): only `libstdc++`,
`libgcc_s`, `libc`, `libm` — the SDK is statically linked; no shared SDK
libraries.

## 3. Toolchain

- CMake 4.2.3, CTest 4.2.3
- GNU GCC 15.2.0 (`/usr/bin/c++`), GNU Make 4.4.1
- SDK variant: `0.2.1-mariadb` (owner decision Q1), package version 0.2.1

## 4. Commands and observed results

| # | Command | Exit | Result |
|---|---|---|---|
| 1 | `cmake -S . -B build/debug -DCMAKE_PREFIX_PATH="$HISHA_SDK_PREFIX" -DCMAKE_BUILD_TYPE=Debug` | 0 | configured; found HishaFramework 0.2.1 |
| 2 | `cmake --build build/debug --parallel 2` | 0 | built after one fixture correction (§6) |
| 3 | `ctest --test-dir build/debug --output-on-failure` | 0 | 3/3 passed |
| 4 | `cmake -S . -B build/release -DCMAKE_PREFIX_PATH="$HISHA_SDK_PREFIX" -DCMAKE_BUILD_TYPE=Release` | 0 | configured |
| 5 | `cmake --build build/release --parallel 2` | 0 | built |
| 6 | `ctest --test-dir build/release --output-on-failure` | 0 | 3/3 passed |
| 7 | `./build/release/src/kepler1007` | 0 | stdout: `Kepler-1007: HishaFramework Core integration verified (observed probe: 1)`; stderr empty |
| 8 | `./build/debug/src/kepler1007` | 0 | same marker |
| 9 | `./build/release/tests/kepler_negative_host_failure` | 0 | stdout: `Kepler-1007: negative SDK test verified (startup failure preserved, rollback observed)` |
| 10 | `./build/debug/tests/kepler_negative_host_failure` | 0 | same marker |
| 11 | `cmake -S . -B /tmp/... -DCMAKE_PREFIX_PATH=... -DCMAKE_DISABLE_FIND_PACKAGE_HishaFramework=ON` | 1 | `find_package for module HishaFramework called with REQUIRED, but CMAKE_DISABLE_FIND_PACKAGE_HishaFramework is enabled. A REQUIRED package cannot be disabled.` |
| 12 | Re-run of #3 and #6 after final file state (trailing-newline fix) | 0/0 | 3/3 passed in both configurations |

CTest raw output (identical outcome in both configurations; final run):

```
1/3 Test #1: kepler_negative_host_failure ........   Passed
2/3 Test #2: kepler_positive_sdk_integration .....   Passed
3/3 Test #3: kepler_negative_package_discovery ...   Passed
100% tests passed, 0 tests failed out of 3
```

## 5. Test semantics verified against the installed contract

The negative test's assertions were checked against the installed
`framework/Host.hpp` documentation and confirmed empirically with a
throwaway probe program compiled against the installed SDK (run in
`/tmp/opencode`, removed afterwards). Observed ground truth for the
healthy/failing pair scenario:

- `start_modules()` failure preserves code `ModuleStartFailure` (7),
  message `injected start failure`, and `moduleId=failing`.
- Rollback: healthy (start succeeded) receives `stop()` + `cleanup()`
  exactly once; failing receives `cleanup()` (its `initialize()` was
  attempted) but never `stop()`.
- Registration after a startup attempt, second `initialize_modules()`, and
  second `start_modules()` all return `InvalidLifecycleOperation` (5).
- Rejected module ownership released (`unique_ptr` emptied).
- `shutdown()` after rollback succeeds, closes the Host, and does not
  re-invoke already-rolled-back callbacks.

Non-vacuity mutation check (isolated copy in `/tmp`, removed): flipping the
expected `healthy_ptr->stop_calls` value from 1 to 2 produced exit 1 with
diagnostic `kepler1007 negative test FAIL: MUTATED: ...` — the assertions
detect incorrect behavior.

All checks are explicit result inspections active in Release (no `assert`);
both configurations pass identically.

## 6. Corrections made during Phase B (recorded)

1. **Compile fix (fixture):** `std::make_unique<TrackingModule>("id", {}, fail)`
   failed template deduction (`{}` cannot deduce `std::vector<std::string>`).
   Changed to explicit `std::vector<std::string>{...}`. Intended mutation and
   expected outcome unchanged.
2. **Ownership check hardening:** replaced a dangling-pointer placeholder
   with `check(extra == nullptr, ...)` after rejected registration, per the
   documented contract "Rejected modules are destroyed immediately".
3. **Final newline:** all five new files initially lacked the trailing
   newline required by `AGENTS.md`; appended (whitespace-only), then
   re-ran both full builds and test suites (#12 above).

## 7. Repository hygiene

- `git status --short`: only intended untracked additions
  (`CMakeLists.txt`, `src/`, `tests/`, plus pre-existing untracked
  `.gitignore`, `.opencode/`, `AGENTS.md`, `assignments/`).
- `git check-ignore build/debug build/release`: both ignored (rule `build/`).
- `git status --ignored`: only `.local/` and `build/` ignored; no generated
  artifacts in the root.
- `git diff --check`: exit 0.
- Trailing whitespace: none in the five new files; single final newline
  verified byte-wise.
- No staging, commits, or destructive operations performed.
- No orphaned test/diagnostic processes remain.

## 8. Boundaries honored

- No SDK modification/rebuild; installed SDK only (producer checkout not used).
- No database access; `.local/database.env` never opened; Database family
  components not requested, linked, or exercised.
- No networking/gameplay/unrelated dependencies; Core only.
- `sessions/`, `.local/`, previous assignment folders untouched.
- Root contains no new clutter beyond the approved project files.
