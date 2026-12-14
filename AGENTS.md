# Agent Instructions for Kepler-1007

## Scope and authority

Kepler-1007 is a new, independent C++20 application intended to consume an installed HishaFramework 0.2.x SDK as an external dependency. Previous Kepler-1007 implementation decisions, schemas, and artifacts are not requirements. The currently owner-authorized assignment defines the scope of work. Do not create or authorize new assignments yourself.

Before HishaFramework work, read `.opencode/skills/hishaframework/SKILL.md`. The selected installed SDK, its documentation, and its public headers are authoritative. Do not guess an SDK location, version, component, or API.

## Project organization

- Keep the repository root minimal. Only essential project-wide files (for example, `AGENTS.md`, `.gitignore`, and eventually `CMakeLists.txt`) and necessary top-level directories belong there.
- Put production code in `src/`, public application headers in `include/` when needed, and project tests in `tests/` when needed. Do not create empty placeholder directories.
- All assignments live in `assignments/<assignment-id>/`. Every assignment has `assignment.md` and `assignment-progress.md`.
- Put assignment-only notes, investigation reports, plans, test transcripts, and evidence inside that assignment's folder, not in the root. Use an `evidence/` subdirectory when useful.
- Keep generated build outputs in dedicated Git-ignored build directories; use separate directories for Debug and Release. Check `.gitignore` before generating files.
- Do not create root-level reports, scratch files, temporary scripts, or extra documentation without explicit owner authorization.
- `sessions/` is owner-managed and Git-ignored. Never write, edit, rename, move, or delete its contents.
- `.local/` contains local configuration, potentially secrets. Preserve it, do not expose its contents in reports or logs, and do not commit it.
- Do not modify completed assignments or their evidence without explicit authorization.

## Assignment execution

- Read the authorized `assignment.md` and keep its `assignment-progress.md` current, including decisions, commands, actual results, blockers, and the next action. Update it before context compaction or handoff.
- Follow the assignment's phases and approval gates. When a phase requires owner approval, stop before the next phase. Silence is not approval.
- Investigate before implementing. Keep changes limited to the authorized scope. Document undecided matters as undecided.
- Do not modify HishaFramework, vendor it, rebuild it, use `FetchContent` for it, or add its source with `add_subdirectory`.
- Do not introduce database, game, networking, graphics, or other subsystems unless the current assignment authorizes them.

## Build and testing conventions

- Use CMake >= 3.20, C++20, and `CMAKE_CXX_EXTENSIONS OFF` unless a later approved assignment changes these requirements.
- Consume HishaFramework through the installed CMake package, with an externally supplied `CMAKE_PREFIX_PATH` or `HishaFramework_DIR`. Do not embed absolute machine-specific SDK paths in tracked files.
- Use `find_package(HishaFramework 0.2 CONFIG REQUIRED COMPONENTS ...)` with only verified, required installed components; link the documented `HishaFramework::` targets.
- Enable CTest. Test real installed SDK integration, not only mocks or a compilation-only placeholder.
- Verify both Debug and Release configurations, successful application execution, an observable positive result, and a meaningful negative/failure-path result. Do not rely on `assert` for Release checks.
- Include a negative CMake configuration check that fails when package discovery is deliberately disabled.
- Report actual commands, exit codes, compiler/CMake/SDK versions, resolved installed SDK paths, results, and remaining gaps. Do not claim unexecuted tests passed.
- Keep the default test suite deterministic and independent of external services, including databases.

## Preservation and source hygiene

- Preserve all existing, ignored, and untracked files. Do not assume any are disposable.
- Never run `git clean`, `git reset --hard`, or repository-wide destructive cleanup without explicit authorization.
- Restrict cleanup to newly created, clearly identified assignment-owned build artifacts; ask before deleting anything else.
- Do not stage or commit files without explicit owner authorization.
- Avoid trailing whitespace, use a single final newline in text files, and run `git diff --check` before reporting completion.
