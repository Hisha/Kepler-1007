# K1007-001 — Phase A Proposal: HishaFramework Environment Setup

Date: 2026-12-13
Status: **PROPOSED — design questions Q1–Q3 answered by owner (see §12);
explicit Phase B approval still pending. No Phase B work performed.**

## 1. Scope and authority

Phase A of `assignments/K1007-001/assignment.md`: investigation and design only.
This document records findings, evidence, the proposed minimal project design,
risks, and questions requiring owner decision. No application source, CMake
configuration, `.gitignore`, or test code was created or modified.

## 2. Instructions read

- Repository `AGENTS.md` (root instructions for Kepler-1007).
- `assignments/K1007-001/assignment.md` (Phase A authorized only).
- `.opencode/skills/hishaframework/SKILL.md` (HishaFramework consumer workflow).
- Engineering discipline procedure (requirements register maintained in
  `assignment-progress.md`).

## 3. Environment and toolchain (actual, recorded)

| Item | Version / value | Source |
|---|---|---|
| OS / arch | Linux x86-64 (Ubuntu) | environment |
| CMake | 4.2.3 | `cmake --version` |
| CTest | 4.2.3 | `ctest --version` |
| Compiler | GNU GCC 15.2.0 (Ubuntu 15.2.0-16ubuntu1), `/usr/bin/c++` | `g++ --version`; smoke-test compiler ID |
| Make | GNU Make 4.4.1 | `make --version` |
| Ninja | 1.13.2 (available, not required) | `ninja --version` |

Notes:

- `CMAKE_PREFIX_PATH` and `HishaFramework_DIR` were **not** set in the
  environment, and no project configuration (no `CMakePresets.json`,
  `CMakeUserPresets.json`, or other file) supplied an SDK prefix. Per the
  assignment, work stopped and the owner was asked; the owner supplied
  `~/.local/hisha-sdk` (see §4).
- GCC 15.2.0 is the exact toolchain the 0.2.1 SDK static archives were built
  with (verified from the archive `.comment` section and confirmed by
  `GETTING_STARTED.md`: "GNU C++ 15.2 is the accepted toolchain").

## 4. SDK prefix and variants

The owner-supplied prefix `~/.local/hisha-sdk` is a **parent directory
containing four distinct variant installations**:

| Variant dir | `SDK_VARIANT.md` | Docs (`share/doc`) | Examples (`share/examples`) | Database libs |
|---|---|---|---|---|
| `0.2.0` | **absent** | **absent** (only `share/licenses/HishaFramework/LICENSE`) | **absent** | no |
| `0.2.0-mariadb` | **absent** | present (GETTING_STARTED, PUBLIC_API_REFERENCE, recipes index, etc.) but **no database recipes/examples** | counter-observer, embedded, network-echo, persistent-server | yes (`libhisha_database_*.a` present) |
| `0.2.1` | **present** | **complete** (see below) | embedded, counter-observer, logging-basic, config-runtime-basic, network-echo | no |
| `0.2.1-mariadb` | **present** | complete incl. 6 database recipes | all of 0.2.1 plus 5 database examples | yes |

Absent documents are reported accurately as required; no document was
fabricated or substituted.

### Selected prefix (owner decision, 2026-12-13)

**`~/.local/hisha-sdk/0.2.1-mariadb`** — chosen by the owner over the
proposed Standard variant (Q1 answer: "Use 0.2.1-mariadb instead").

Implications and rationale:

- Package version `0.2.1`; accepts the mandated
  `find_package(HishaFramework 0.2 CONFIG REQUIRED COMPONENTS ...)` request.
- Complete installed documentation, including `SDK_VARIANT.md`, recipe
  index (with database recipes), `PUBLIC_API_REFERENCE.md`, and
  `AI_ASSISTED_DEVELOPMENT.md`.
- Built-in components additionally include `Database`, `DatabasePool`,
  `DatabaseHost`, and `MariaDB`. **This proposal requests only `Core`**; no
  database component is requested, loaded, or linked, and the assignment's
  no-database boundary (no access, schema, migrations, or connectivity
  tests) remains fully honored.
- The `MariaDB` component would require an externally supplied shared
  Connector/C >= 3.4.11; it is only probed when explicitly requested, so it
  does not affect this project. If a later assignment needs it, the
  Connector/C prefix must be supplied by the owner then.
- The 0.2.x variants lack `SDK_VARIANT.md`; the 0.2.0-mariadb variant's
  documentation set is internally inconsistent with its libraries. Both are
  recorded above for accuracy but are not selected.

The prefix is **not** hardcoded in any tracked file; Phase B passes it via
`-DCMAKE_PREFIX_PATH=...` at configure time (per AGENTS.md and
`PUBLIC_API_REFERENCE.md`).

## 5. Installed SDK inspection (0.2.1-mariadb, owner-selected; 0.2.1 Standard inspected as well)

### 5.1 CMake package

- `lib/cmake/HishaFramework/HishaFrameworkConfig.cmake`: known components
  `Core Logging LoggingModule NetworkingBuffers Networking NetworkingModule
  RuntimeConfig Runtime Database DatabasePool DatabaseHost MariaDB`;
  Database-family availability flags are `OFF` in this variant.
- Unknown components produce a clear configuration error listing supported
  components.
- `HishaFrameworkConfigVersion.cmake`: `PACKAGE_VERSION "0.2.1"`, compatible
  with a `0.2` request (same major/minor).
- Exported targets verified in `HishaFrameworkCoreTargets.cmake`:
  `HishaFramework::Core` is `STATIC IMPORTED`,
  `INTERFACE_COMPILE_FEATURES cxx_std_20`,
  `INTERFACE_INCLUDE_DIRECTORIES ${prefix}/include`,
  `IMPORTED_LOCATION_RELEASE ${prefix}/lib/libframework_core.a`.
- The exported target files use `cmake_policy(VERSION 2.8.3...4.0)`; smoke
  testing (§6) confirms they load correctly under CMake 4.2.3.

### 5.2 Components available in the selected variant

`0.2.1-mariadb` (`HishaFrameworkConfig.cmake` availability flags, confirmed
identically by its `SDK_VARIANT.md`): `Core`, `Logging`, `LoggingModule`,
`NetworkingBuffers`, `Networking`, `NetworkingModule`, `RuntimeConfig`,
`Runtime`, **plus** `Database`, `DatabasePool`, `DatabaseHost`, `MariaDB`
(all `ON`). Database-family libs are present
(`libhisha_database_*.a`) but are **not requested or used** by this
proposal. The Standard `0.2.1` variant (inspected for comparison) has the
Database-family flags `OFF`. Dependency closure is supplied by the package
(e.g. `Runtime` → `RuntimeConfig` → `Core` + Threads).

### 5.3 Documentation and examples inspected

Read from the Standard `0.2.1` documentation set; verified present and
byte-identical (or superset) in the owner-selected `0.2.1-mariadb` prefix —
`diff -rq` shows the only include difference is the additional
`hisha/database` headers, and the Core recipe and `counter-observer` example
are identical:

- `SDK_VARIANT.md` — variant matrix, installed recipes and examples list.
- `recipes/README.md` — recipe index (Core, Logging, Networking,
  typed-configuration, standalone-runtime recipes; the mariadb variant
  additionally lists six database recipes, not used by this proposal).
- `recipes/core/host-services-events.md` — selected recipe (§7).
- `PUBLIC_API_REFERENCE.md` — component/target table, header index,
  package/producer configuration.
- `AI_ASSISTED_DEVELOPMENT.md` — consumer verification workflow, invariants.
- `GETTING_STARTED.md` — prerequisites, consumer project template, example
  build commands.
- Public headers inspected (signatures verified, not inferred):
  `framework/Host.hpp`, `framework/IModule.hpp`,
  `framework/ModuleContext.hpp`, `framework/ServiceRegistry.hpp`,
  `framework/EventBus.hpp`, `framework/SubscriptionToken.hpp`,
  `framework/Result.hpp`.
- Installed examples inspected: `embedded` (minimal Host lifecycle) and
  `counter-observer` (service + event + dependency ordering; its
  `CMakeLists.txt` shows the canonical `find_package`/link pattern).

### 5.4 Libraries

Static archives under `lib/` (e.g. `libframework_core.a`), built with
GCC 15.2.0, Linux x86-64. No shared-library ABI guarantee applies; the
consumer must be rebuilt whenever the toolchain changes (noted as a risk).

## 6. Discovery smoke-test evidence (Phase A, outside the repository)

To de-risk Phase B without touching project files, a throwaway consumer was
configured/built/run in `/tmp/opencode/k1007-phasea-smoke` and removed
afterwards. Results:

| Check | Command (abridged) | Result |
|---|---|---|
| Configure against installed SDK | `cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/.local/hisha-sdk/0.2.1` | exit 0; reported `HishaFramework found: 0.2.1`, include dir resolved to `<prefix>/include` |
| Build | `cmake --build build --parallel 2` | exit 0 |
| Run | `./build/smoke` | printed `smoke-ok`, exit 0; binary links only libstdc++/libgcc/libc (SDK statically linked) |
| Negative package discovery | `cmake -S . -B build-neg -DCMAKE_DISABLE_FIND_PACKAGE_HishaFramework=ON` | **exit 1** with `find_package for module HishaFramework called with REQUIRED, but CMAKE_DISABLE_FIND_PACKAGE_HishaFramework is enabled. A REQUIRED package cannot be disabled.` |

This verifies: (a) the installed package is discoverable by the project's
CMake 4.2.3; (b) `HishaFramework::Core` resolves to installed paths; (c) the
negative discovery check mandated by AGENTS.md fails with a clear diagnostic
when discovery is deliberately disabled. These are environment proofs, not
project acceptance tests.

After the owner selected the `0.2.1-mariadb` variant (Q1), the same positive
smoke sequence was re-run against `-DCMAKE_PREFIX_PATH=$HOME/.local/hisha-sdk/0.2.1-mariadb`:
configure exit 0 (reported `HishaFramework found: 0.2.1`), build exit 0,
run printed `smoke-ok` with exit 0. The throwaway directory was removed.

## 7. Selected integration design (smallest sufficient)

**Component: `Core` only.** It is the smallest component that provides an
observable, deterministic, SDK-backed behavior with both a positive path and
a meaningful failure path, with no external services (no network, no files
required at runtime, no database).

- Recipe: `recipes/core/host-services-events.md` ("Use Core alone when the
  application needs only module lifecycle, service discovery, and/or
  in-process events").
- Public API used (all verified in installed headers):
  - `framework::Host` — `register_module`, `validate_dependencies`,
    `initialize_modules`, `start_modules`, `shutdown`, `is_closed`.
  - `framework::IModule` — `id`, `dependencies`, `initialize`, `start`,
    `stop`, `cleanup`.
  - `framework::ModuleContext` — `register_service<T>`, `get_service<T>`,
    `subscribe<T>`, `events()`.
  - `framework::Status` / `framework::Result<T>` / `framework::ErrorCode`
    (`Ok`, `MissingDependency`, `ModuleStartFailure`, `InvalidLifecycleOperation`, …).
  - `framework::SubscriptionToken` (move-only cancellation).
- Design pattern mirrors the installed `counter-observer` example: a provider
  module publishes a service and raises a typed event; a dependent module
  looks up the service, subscribes, and observes a deterministic value.
  All checks use explicit `Status` inspection and exit codes — no `assert`,
  so behavior is identical in Release.

### Why not larger components

- `Runtime`/`RuntimeConfig` add config-file and stepping machinery not needed
  to prove SDK integration; they remain available if the owner later wants
  typed-configuration coverage (out of current scope).
- `Logging`/`Networking` add sinks/sockets/threads; larger surface, no
  benefit for this assignment's objective.

## 8. Proposed file layout and build/test plan (Phase B, on approval)

Minimal layout consistent with root `AGENTS.md` (no new root clutter):

```
CMakeLists.txt                  # root: project, C++20, CXX_EXTENSIONS OFF,
                                # find_package(HishaFramework 0.2 CONFIG
                                # REQUIRED COMPONENTS Core), enable_testing(),
                                # add_subdirectory(src), add_subdirectory(tests)
src/CMakeLists.txt              # application target kepler1007
src/main.cpp                    # minimal embedded Host composition;
                                # observable marker output; explicit shutdown
tests/CMakeLists.txt            # test executables + add_test registrations
tests/positive_sdk_test.cpp     # CTest: SDK-backed positive behavior
tests/negative_host_failure.cpp # CTest: meaningful SDK failure path
```

No `include/` directory is needed yet (no public application headers).
No `.gitignore` change is needed if build directories are named as below.

### Build commands (Debug and Release, separate ignored directories)

```bash
export HISHA_SDK_PREFIX="$HOME/.local/hisha-sdk/0.2.1-mariadb"   # owner-selected

cmake -S . -B build/debug    -DCMAKE_PREFIX_PATH="$HISHA_SDK_PREFIX" -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure

cmake -S . -B build/release  -DCMAKE_PREFIX_PATH="$HISHA_SDK_PREFIX" -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 2
ctest --test-dir build/release --output-on-failure
```

`build/` is already covered by the existing `.gitignore` rule (`build/`
matches directories named `build` at any depth, including their contents), so
`build/debug/` and `build/release/` stay out of source control without
editing `.gitignore` (see Question Q2).

### Negative package-discovery check

```bash
cmake -S . -B build/disabled-discovery \
  -DCMAKE_PREFIX_PATH="$HISHA_SDK_PREFIX" \
  -DCMAKE_DISABLE_FIND_PACKAGE_HishaFramework=ON
# expected: non-zero exit; "A REQUIRED package cannot be disabled."
```

Proposed registration as a CTest test (`negative_package_discovery`) that
invokes this configure against a scratch directory under `build/` and asserts
non-zero exit plus the documented diagnostic, so it is part of the
reproducible suite. The scratch directory is Git-ignored via `build/`.
(Alternative if the owner prefers: run manually in Phase B and record in
evidence only.)

## 9. Test design

All tests are deterministic, offline, single-threaded (Host is
caller-thread-only), and use explicit result checks active in Release.

### T1 — Positive SDK integration (application execution)

- Run the `kepler1007` application (or a dedicated positive test executable,
  see Q3): Host with provider module (registers `ICounter`-style service,
  publishes `CounterChanged` event) and dependent module (dependency on
  provider module ID; service lookup; subscription).
- Positive assertions: registration/initialize/start/shutdown all return
  success; dependent observes the deterministic published value; explicit
  `shutdown()` succeeds; `is_closed()` true afterwards; process exit 0 and
  documented output marker present.
- Evidence level: actual CLI subprocess with captured stdout/stderr and exit
  code, in both Debug and Release.

### T2 — Negative SDK failure path (meaningful, SDK-behavior)

- Dedicated test program: provider module starts successfully; a second
  module's `start()` returns a structured failure
  (`ModuleStartFailure` with a message).
- Assertions against real `HishaFramework::Core` behavior (documented in
  `Host.hpp` and the Core recipe):
  - `start_modules()` returns failure preserving the module's error code and
    message (and the failing module ID);
  - rollback occurred: the successfully started provider module received
    `stop()` and `cleanup()` exactly once (observable via test-side flags);
  - the failed module did **not** receive `stop()`/`cleanup()` beyond its
    initialization-attempt cleanup eligibility per Host contract;
  - after failed startup, further `register_module` is rejected with
    `InvalidLifecycleOperation` (startup-attempt restriction).
- Exit 0 only if all assertions hold; non-zero with a diagnostic otherwise.
  No `assert`; works in Release.

### T3 — Negative package discovery (build-level)

- As in §8: configure with `CMAKE_DISABLE_FIND_PACKAGE_HishaFramework=ON`;
  expect non-zero exit and the documented "REQUIRED package cannot be
  disabled" diagnostic. Already smoke-verified (§6) against the real package.

### Explicitly excluded

- No database connectivity/schema/migration tests (assignment boundary).
- No network tests (assignment boundary).
- Framework-internal regression suites named in the recipe are producer-side
  artifacts, not part of this consumer's suite.

## 10. Acceptance criteria mapping (Phase B obligations preview)

| Assignment criterion | How satisfied by proposal |
|---|---|
| Owner approved Phase A proposal | This document; stop before Phase B |
| Minimal structure, no root clutter | §8 layout (5–6 files) |
| SDK discovered from supplied prefix | `CMAKE_PREFIX_PATH` at configure time; never hardcoded |
| Only documented components/targets | `Core` only; `HishaFramework::Core` verified in package |
| Debug/Release build + run + CTest | §8 commands, both configurations |
| Positive + negative SDK behavior | T1 + T2, Release-active checks |
| Disabled discovery → configure failure | T3 (smoke-verified) |
| Installed headers/libs used | Imported target properties (§5.1); Phase B records resolved paths |
| Versions/exit codes recorded | Progress file + evidence directory |
| No DB/unrelated/destructive ops | Boundaries honored throughout; `.local/database.env` untouched |
| `git diff --check` clean; no staging | Phase B hygiene step |

## 11. Risks

1. **Variant selection (resolved by owner)** — the owner supplied the parent
   directory `~/.local/hisha-sdk` and, when asked (Q1), chose the
   `0.2.1-mariadb` variant over the recommended Standard one. Only one
   variant is used; mixing variants in one prefix is explicitly warned
   against by `GETTING_STARTED.md`.
2. **Database components present but unused** — the selected variant ships
   `Database*`/`MariaDB` components. This proposal requests only `Core`, so
   no database code is compiled, linked, or exercised, and the
   assignment's no-database boundary holds. Risk note: a future assignment
   using `MariaDB` would need an owner-supplied shared Connector/C
   >= 3.4.11 prefix.
3. **Static-archive ABI** — no binary ABI guarantee; SDK archives were built
   with GCC 15.2.0, which matches the installed toolchain today. Any
   compiler/stdlib change requires rebuilding the SDK consumer (and possibly
   a new SDK install). Documented, not mitigable within this assignment.
4. **CMake 4.x compatibility** — the installed package exports pre-3.5-era
   policy ranges; smoke testing (§6) confirms CMake 4.2.3 handles it, for
   both the Standard and mariadb prefixes. If a future CMake breaks it, that
   is a producer packaging issue to report, not to patch locally.
5. **`.gitignore` coverage** — current rules cover `build/` (any depth);
   owner confirmed the `build/debug` + `build/release` naming (Q2), so no
   `.gitignore` edit is needed. Any future different naming would require an
   authorized `.gitignore` change.
6. **Empty repository** — the repo has no commits; everything is untracked.
   Phase B does not stage or commit (assignment boundary); the owner decides
   when to commit.

## 12. Owner decisions (answered 2026-12-13)

- **Q1 (SDK prefix) — ANSWERED:** owner chose **`~/.local/hisha-sdk/0.2.1-mariadb`**
  ("Use 0.2.1-mariadb instead"), overriding the proposed Standard variant.
  Design consequence: still `Core`-only; database components remain
  unrequested (see §4 and risk 2). Re-smoke-tested against this prefix (§6).
- **Q2 (build directory naming) — ANSWERED:** confirmed `build/debug/` +
  `build/release/`; no `.gitignore` edit required.
- **Q3 (test structure) — ANSWERED:** confirmed the three-test CTest suite;
  T1 runs the application binary itself.
- **Phase B approval:** still pending explicit owner approval of this
  proposal (acceptance criterion 1).

## 13. Boundaries observed during Phase A

- No application source, CMake configuration, `.gitignore`, or test code
  created or modified in the repository.
- No database access; `.local/database.env` was not read (only listed by
  name during directory inspection).
- No producer checkout used: the only `HishaFrameworkConfig.cmake` files
  found inside `/home/smithkt/git/HishaFramework` were identified and
  explicitly excluded as producer build-tree artifacts.
- No git staging, commits, or destructive operations.
- The discovery smoke test lived entirely under `/tmp/opencode` and was
  removed after use.
- Phase B has **not** started.