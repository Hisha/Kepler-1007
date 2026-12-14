# K1007-002 — HishaFramework Database Integration

## Authorization
Phase A (investigation and design) only. **Do not implement Phase B without explicit owner approval of the Phase A proposal.**

## Objective
Extend the verified K1007-001 independent C++20 HishaFramework consumer to support reliable MariaDB connectivity through the installed HishaFramework SDK, without designing a game database schema or adding unrelated features.

## Governing instructions
Read `AGENTS.md`, this assignment, `assignments/K1007-001/assignment-progress.md`, and `.opencode/skills/hishaframework/SKILL.md` before work. Follow installed SDK public contracts and applicable engineering-discipline instructions. Maintain `assignment-progress.md` throughout the assignment, including before context compaction. Treat Git commit `46ab98d` as the initial accepted baseline; inspect actual current repository state rather than assuming it remains unchanged.

## Scope and preservation
- Use the installed **HishaFramework 0.2.1-mariadb** SDK as an external dependency. Confirm the exact installed prefix and package contents; do not use the producer checkout or modify the SDK.
- Preserve existing Core functionality and all K1007-001 integration tests.
- Do not modify `.local/database.env`, `.local/`, `sessions/`, or earlier assignment directories. Do not display, log, copy into evidence, or commit credentials.
- Do not create or modify database schemas, tables, migrations, users, permissions, or server configuration without a later explicit assignment. Use only read-only database operations for live verification.
- Do not download NASA data or add astronomy, gameplay, networking, rendering, procedural generation, orbital calculations, or a simulation clock.
- Keep project root uncluttered. Put assignment-only reports, test logs, and evidence under `assignments/K1007-002/`; put approved application code and permanent tests in their existing project directories; keep builds under Git-ignored `build/`.
- Do not stage or commit changes. No destructive repository-wide cleanup.

## Phase A — Investigation and proposal (AUTHORIZED)
1. Inspect the current repository, Git state, existing CMake targets, application entry point, test suite, and K1007-001 verification results. Establish a non-destructive baseline.
2. Verify installed HishaFramework 0.2.1-mariadb package, relevant components/targets and dependency closure, CMake integration, installed documentation, public headers, and relevant database recipes/examples. Identify actual MariaDB Connector/C runtime requirements and versions.
3. Investigate the database configuration contract. The preserved `.local/database.env` exists, but do not print its values or copy secrets. Determine whether and how the existing file can be used securely; if inspecting its contents is essential, request explicit owner authorization and propose a redacted inspection method. Do not invent variable names or credentials.
4. Determine the smallest real positive operation that proves connection and database communication through the SDK (e.g., a read-only query if the public contract supports it), plus meaningful negative tests for invalid configuration/connection and safe cleanup. Do not mistake module startup for proof of connectivity.
5. Design deterministic database-independent default CTest coverage and a separately identified, opt-in **live** database acceptance check. Live tests must never run implicitly in routine CTest, require explicit owner approval before accessing the server, and must not mutate persistent data.
6. Propose exact minimal file changes, dependency selection, configuration strategy, commands for Debug and Release, negative tests, evidence collection, and rollback/cleanup. Do not assume that SDK APIs or credentials work until verified.
7. Record requirements with stable IDs and verification methods in `assignment-progress.md`. Write `phase-a-proposal.md` with findings, uncertainties, risks, proposed file tree, and owner decisions needed. Mark any unrun checks NOT RUN/PENDING.
8. **STOP.** Present the proposal and wait for owner approval. Do not edit application code, tests, CMake, `.gitignore`, or credentials during Phase A.

## Phase B — Implementation and verification (NOT AUTHORIZED)
Only after explicit approval:
1. Implement the approved minimal database integration using installed public SDK interfaces and components; do not hardcode an SDK prefix or credentials in tracked files.
2. Preserve existing Core behavior and tests. Add deterministic negative-path tests and any minimal positive unit/integration checks possible without live database access. Keep actual live connectivity verification separately opt-in.
3. Verify proper status/error handling, ownership, startup/teardown, failure cleanup, and no accidental credential disclosure. Do not rely on `assert` for Release verification.
4. Configure, build, execute, and run default CTest in separate `build/debug` and `build/release` directories; record commands, exit codes, and outputs.
5. After separate explicit owner authorization, run the approved read-only live MariaDB acceptance test, verifying a real query result and clean disconnect. If not authorized or unavailable, report **NOT RUN**, not PASS, and do not declare full live acceptance.
6. Verify that the SDK headers and linked libraries resolve to the selected installed SDK, not the producer checkout; verify a deliberately disabled package-discovery configure fails appropriately.
7. Inspect all changed, new, ignored, and untracked files; run `git diff --check` and additional hygiene checks for untracked files. Preserve protected directories and prior assignment records.
8. Save evidence and results under `assignments/K1007-002/evidence/`, update the requirements register, and stop. Do not start another assignment or commit.

## Acceptance criteria
- [ ] Phase A proposal explicitly approved before implementation.
- [ ] Selected HishaFramework database components and installed public APIs verified.
- [ ] No secrets exposed or committed; preserved `.local/database.env` unchanged.
- [ ] Existing K1007-001 Core behavior and tests remain passing.
- [ ] Debug and Release configuration/build/application/default CTest pass.
- [ ] Deterministic failure-path tests verify errors and cleanup in both configurations.
- [ ] Live database acceptance explicitly authorized, executed read-only, and passed, **or** clearly reported NOT RUN with full live acceptance outstanding.
- [ ] Installed SDK origin and negative package-discovery test verified.
- [ ] No schema, migrations, database writes, or unrelated features added.
- [ ] Assignment evidence and progress self-contained; project root clean.
- [ ] No unauthorized modifications, staging, commits, or destructive operations.

Do not mark unexecuted checks as PASS. Report COMPLETE only when all mandatory acceptance criteria are verified or explicitly owner-waived; otherwise report INCOMPLETE/BLOCKED and list outstanding items.

## Deliverables
- `assignments/K1007-002/phase-a-proposal.md` (Phase A)
- `assignments/K1007-002/assignment-progress.md` (continuous)
- Approved minimal application/build/test changes (Phase B only)
- `assignments/K1007-002/evidence/` (Phase B verification)
