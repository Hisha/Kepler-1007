# K1007-015 — Repository Housekeeping and Assignment Closure Audit

**Project:** Kepler-1007  
**Repository:** `~/git/Kepler-1007`  
**Authorization:** Owner-requested read-only housekeeping and closure audit.

## Objective and boundaries

Close accepted work safely and prepare a proposed, reproducible Git baseline
before further Kepler-1007 development.

1. Add an owner-acceptance addendum dated 2026-12-18 to
   `assignments/K1007-014/assignment-progress.md` and `final-report.md`, while
   preserving original verification evidence and results.
2. Inventory K1007-006 through K1007-014, including K1007-014A and K1007-014B.
   Identify missing standard documents, redundant standalone assignment files,
   duplicate evidence and temporary artifacts. Do not infer redundancy from
   filenames.
3. Compare `assignments/K1007-007-assignment.md` and
   `assignments/K1007-008-assignment.md` with their folder specifications.
   Report exact differences before proposing removal.
4. Inspect all modified and untracked files, including source, migrations,
   tests, documentation and generated artifacts. Preserve accepted work.
5. Review `.gitignore` for build products, credentials, local configuration,
   temporary files and generated test outputs. Do not hide legitimate source or
   acceptance evidence.
6. Run existing full Debug and Release test suites and applicable read-only
   MariaDB acceptance checks. Do not rebuild, reset or modify the existing
   database.
7. Prepare a proposed Git baseline commit manifest identifying every file to
   include or exclude, with reasons. Report unresolved differences or risks.
8. Do not delete, move, rename, stage, commit, reset, clean or restore files
   without explicit owner approval.
9. Do not implement new features or refactor unrelated code.

Create `assignments/K1007-015/assignment-progress.md` and
`assignments/K1007-015/final-report.md`. Stop with
**STOP — AWAITING OWNER APPROVAL**.
