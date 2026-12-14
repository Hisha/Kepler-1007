---
name: HishaFramework Consumer
description: Build or change an independent application using an installed HishaFramework 0.2.x SDK; choose components and recipes, verify public contracts, and report real results.
---

# HishaFramework 0.2.x consumer workflow

Use for application code that consumes HishaFramework. The installed SDK is the
authority; this skill is a router, not an API manual.

## Establish the SDK

1. Find the SDK prefix supplied by the project (`CMAKE_PREFIX_PATH` or
   `HishaFramework_DIR`). Confirm that its installed CMake package is version
   0.2.x and note the exact prefix. Never guess a system or home-directory SDK.
2. Locate that SDK's `HishaFrameworkConfig.cmake`, `include/`, installed
   `SDK_VARIANT.md`, and the examples directory listed there. A custom
   GNUInstallDirs layout may move these: follow the selected prefix and package
   directory, not assumed absolute paths.
3. Check that the task's recipe and example actually exist in this installation.
   The standard 0.2.0 SDK need not contain later P008 recipes/examples. If a
   current recipe is absent, use available installed guidance and public
   headers; do not fall back to a producer checkout in an independent consumer.

For a producer checkout explicitly in scope, the source layout is `docs/`,
`core/include/`, `modules/*/include/`, `database/*/include/`, `runtime/*/include/`,
and `examples/sdk/` / `applications/`. This source layout is not a consumer
fallback. Installed applications use only `<prefix>/include/`,
`<prefix>/share/doc/HishaFramework/`, and
`<prefix>/share/examples/HishaFramework/`.

## Route task to the smallest sufficient component

Start at the installed documentation directory's `recipes/README.md` and follow
one of the recipes actually listed there. Consult `PUBLIC_API_REFERENCE.md` for
exact component/target names and the installed header for signatures and
contracts; inspect an example listed by `SDK_VARIANT.md` when one is available.

| Task | Start with | Typical explicit component |
|---|---|---|
| Host lifecycle, services, events | `recipes/core/host-services-events.md` | `Core` |
| Logger or Host logging adapter | Recipe index, if installed | `Logging` or `LoggingModule` |
| TCP/UDP and connection manager | Recipe index, if installed | `Networking` or `NetworkingModule` |
| Typed settings | Recipe index, if installed | `RuntimeConfig` |
| Run loop and cooperative shutdown | Recipe index, if installed | `Runtime` |
| Database | Recipe index; choose Host-configured or standalone connection first | Only the required `Database*` / `MariaDB` components |

Use `find_package(HishaFramework 0.2 CONFIG REQUIRED COMPONENTS ...)` and
`HishaFramework::` targets from the installed package only. Request only the
capability used; let CMake provide documented dependency closure. Verify that
the requested components exist in this particular SDK.

For Database, distinguish the configured zero-argument `connect()` on the
Host-published factory from explicit
`connect(options, limits, credentials)` on a standalone provider factory.
`DatabaseModule::start()` is lazy; it proves neither connectivity nor readiness.
Use `TlsMode::VerifyIdentity` for real database TLS. Never reveal credentials,
automatically replay an unknown commit, or claim automatic schema migration.
Use the prepared/CRUD, transaction, or pool recipe only when that task needs it.

## Implement and verify

- Inspect the relevant installed public header(s), recipe, example and
  `AI_ASSISTED_DEVELOPMENT.md` before coding. Do not infer signatures or config
  keys from names or examples alone.
- Check every returned status/result, ownership and lifecycle boundary, startup
  rollback, cleanup, and failure path relevant to the task.
- Build an independent consumer with `find_package` against the installed SDK;
  do not use `add_subdirectory`, producer build paths, private headers, or
  producer-only targets.
- Run it and verify an observable positive outcome plus a meaningful negative
  or failure-path outcome. Keep those checks active in Release (do not rely on
  `assert`). Check and report actual command exit codes; a success message or
  placeholder is not evidence.
- Report the exact SDK version/prefix, selected components, inspected installed
  references, Debug/Release configuration as applicable, outcomes and any
  unverified behavior.

## Boundaries

Do not claim capabilities absent from the installed public contracts. In 0.2.x
there is no Networking TLS/authentication, general executor/worker-pool API,
dynamic plugin loading, Windows support, or binary ABI guarantee. Database
migrations are application policy, not an automatic framework capability.
Application schemas, protocols, authentication and readiness policy are not
framework guarantees.
