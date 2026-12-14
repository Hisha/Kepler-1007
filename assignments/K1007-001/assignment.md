# K1007-001 — HishaFramework Environment Setup

## Status

Authorized for **Phase A (investigation and design) only**. Phase B implementation requires explicit owner approval after reviewing the Phase A report.

## Objective

Establish a minimal, reproducible Kepler-1007 C++20 development environment consuming the installed HishaFramework SDK. The finished work must prove real SDK integration without starting gameplay or database development.

## Governing instructions

Read repository `AGENTS.md`, this assignment, and `.opencode/skills/hishaframework/SKILL.md` before work. Follow the installed SDK's actual public contracts. Maintain `assignment-progress.md` during all phases.

## Boundaries

- Do not modify or rebuild HishaFramework; consume its installed SDK only.
- Do not use the previous Kepler-1007 architecture, database migrations, or application code as a blueprint.
- Do not read or use `.local/database.env`; no database access, schema, migrations, or connectivity tests.
- Do not add networking, rendering, Unreal integration, gameplay, or unrelated dependencies.
- Do not modify `sessions/`, `.local/`, the SDK, or previous assignment folders.
- Keep the root clean; assignment reports and evidence belong under `assignments/K1007-001/`.
- Do not commit or stage changes.

## Phase A — Investigation and design (authorized)

1. Inspect repository state and relevant instructions without destructive operations. Confirm `.gitignore` coverage for local secrets, sessions, and proposed build directories; report any gaps rather than editing it yet.
2. Inspect compiler, CMake, build tooling, and available CTest support; record actual versions.
3. Identify the SDK prefix supplied by the environment or project configuration. If no prefix is supplied, stop and request it; do not guess paths or fall back to a producer checkout.
4. Inspect installed `HishaFrameworkConfig.cmake`, package version, `SDK_VARIANT.md`, recipes index, `PUBLIC_API_REFERENCE.md`, `AI_ASSISTED_DEVELOPMENT.md`, relevant public headers, and installed examples where present. Report absent documents accurately.
5. Identify the smallest component and public API suitable for an observable, deterministic positive integration test and a meaningful negative/failure-path test. Verify target names and dependencies against the installed SDK.
6. Propose only the minimum required files and directory layout, build commands, Debug/Release verification, negative package-discovery check, and acceptance tests. Do not assume APIs.
7. Write `phase-a-proposal.md` in this assignment directory, documenting findings, evidence, proposed file changes, test design, risks, and questions requiring owner decision.
8. Update `assignment-progress.md` and **STOP for owner approval**. Do not create or modify application source, CMake configuration, `.gitignore`, or test code during Phase A.

## Phase B — Implementation and verification (not yet authorized)

After explicit owner approval of the Phase A proposal:

1. Implement only the approved minimal CMake consumer and application/test files in appropriate project directories.
2. Use the installed HishaFramework CMake package and verified required components; never hardcode the SDK prefix in tracked files.
3. Create distinct Git-ignored Debug and Release build directories. Keep generated artifacts out of the root.
4. Build and execute both configurations; run CTest with `--output-on-failure` for each.
5. Demonstrate a real observable SDK-backed positive behavior and a meaningful negative/failure-path outcome with explicit checks that remain active in Release.
6. Confirm configuration fails appropriately when HishaFramework package discovery is deliberately disabled, without affecting the normal build configuration.
7. Confirm installed SDK headers/libraries are used, not producer-tree artifacts; record actual resolved paths and versions.
8. Check repository hygiene (`git status`, `git diff --check`, ignored/generated files) and verify no unrelated files were changed.
9. Save commands, exit codes, results, and evidence under this assignment directory. Update `assignment-progress.md` with PASS/FAIL/NOT RUN for each criterion.
10. Stop and report completion or blockers; do not start another assignment.

## Acceptance criteria

- [ ] Owner approved Phase A proposal before implementation.
- [ ] Minimal, uncluttered project structure; no unnecessary root files.
- [ ] HishaFramework discovered from explicitly supplied installed SDK prefix.
- [ ] Only documented, installed components/targets used.
- [ ] Debug configuration, build, application execution, and CTest pass.
- [ ] Release configuration, build, application execution, and CTest pass.
- [ ] Observable positive and meaningful negative SDK behavior verified.
- [ ] Deliberately disabled package discovery produces expected configure failure.
- [ ] SDK headers and linked libraries resolve to installed SDK.
- [ ] Actual toolchain/SDK versions and command exit codes recorded.
- [ ] No database operations, unrelated features, or destructive operations.
- [ ] `git diff --check` clean; no unauthorized staging or commits.

A criterion that was not actually exercised must be marked NOT RUN, never PASS. Blocked or failing criteria prevent declaring full acceptance.

## Deliverables

- `assignments/K1007-001/phase-a-proposal.md` (Phase A)
- `assignments/K1007-001/assignment-progress.md` (continuous)
- Minimal approved project CMake/application/tests (Phase B only)
- `assignments/K1007-001/evidence/` as needed for actual verification artifacts (Phase B)
