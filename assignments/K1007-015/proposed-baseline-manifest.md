# Proposed Git baseline manifest — K1007-015

**Snapshot:** 2026-12-18; branch `master`; HEAD `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`.
**Purpose:** proposed baseline only. No path is staged or committed by this audit. Owner approval of this path list does not authorize a Git state change.
**Tracked modified:** 16; **untracked:** 316; **total paths:** 332; staged paths: 0.

## Proposed disposition

Propose **INCLUDE** for each of the following currently modified or untracked paths. All represent application implementation, permanent verification, assignment authorization/progress/final-report material, or run-specific acceptance evidence for K1007-006 through K1007-015. Rationale is recorded per path. Do not remove exact duplicates solely because their bytes match; prior reports associate them with separate runs/checks. The two standalone K1007-007/008 authorization sources are retained alongside their byte-identical folder copies because reports cite the standalone paths.

No currently changed/untracked path is proposed for exclusion. Ignored build products, local configuration/credentials, session exports, and the explicitly excluded assignment SQL backup are outside the changed/untracked set and are not baseline candidates; they remain untouched. Review `.gitignore` and the audit report before approval.

| Proposed action | Repository path | Reason |
|---|---|---|
| INCLUDE | `AGENTS.md` | Project-level K1007 assignment guardrails; preserve authorized policy changes. |
| INCLUDE | `CMakeLists.txt` | Build integration for the implemented application and its permanent tests. |
| INCLUDE | `assignments/K1007-006/K1007-006-design-revision-assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/architecture-proposal.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/data-gap-analysis.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/evidence/design-revision-preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-006/evidence/design-revision-verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-006/evidence/phase-0-preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-006/evidence/phase-1-gap-statistics.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-006/evidence/scripts/gap-analysis-hosts.py` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-006/evidence/scripts/gap-analysis.py` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-006/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/generation-rules.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/implementation-roadmap.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/reference-frame-and-provenance.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-006/schema-review.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-007-assignment.md` | Owner-supplied authorization source; byte-identical folder copy, retained because existing records cite it. |
| INCLUDE | `assignments/K1007-007/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-007/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-007/contracts.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-007/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-007/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-007/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-008-assignment.md` | Owner-supplied authorization source; byte-identical folder copy, retained because existing records cite it. |
| INCLUDE | `assignments/K1007-008/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-008/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-008/evidence/mu-classification.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/mu-classification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/mu-inventory.csv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/11-com-b-planet.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/14-and-b-planet.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/1rxs-j160929-1-210524-b-planet.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/README.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/bd-plus-15-2375-b-planet.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/excluded-host-2mass-j11011926-7732383.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/excluded-planet-kointreau-4-b.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/hip-41378-system.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/kepler-1007-b-planet.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/kepler-1007-system-text.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/kepler-1007-system.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/summary-json.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/preview-samples/summary-text.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/scripts/classify_mu_mismatches.py` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/scripts/mu_inventory_probe.cpp` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-008/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-008/preview-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-008/reference-frame-and-epoch.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-008/scientific-audit.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/current-state-inventory.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/evidence/design-review.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-009/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-009/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/frame-epoch-compatibility.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/hybrid-observation-policy.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/migration-proposal.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/persistence-contracts.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-009/verification-plan.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-010/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-010/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-010/database-acceptance-plan.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-010/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-010/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-010/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-010/persistence-implementation-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-010/schema-implementation-notes.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-011/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-011/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-011/evidence/build-debug.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/build-release.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/comparison-dump-run2.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/comparison-dump-run3.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/constraints-run.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/ctest-debug.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/ctest-release.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/database-acceptance.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/db-connect.out` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/faults-run.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/gated-livedb-ctest.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/gated-testdb-ctest.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/persistence-run.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/rebuild-run-1.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/rebuild-run-2.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/rebuild-run-2.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/rebuild-run-3.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-011/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-011/rebuild-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-012/activation-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-012/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-012/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-012/evidence/activation-decisions-v1.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/activation-tests.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/comparison-dump-run-2.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/comparison-dump-run-3.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/orbits-activated.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/positions-uptime.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/rebuild-comparison.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/rebuild-run-1.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/rebuild-run-2.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/rebuild-run-3.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/review-manifest-v1.json` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/evidence/simulation-tests.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-012/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-012/generate-activation-decisions.py` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-012/review-candidates.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-012/scientific-activation-policy.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-013/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-013/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-013/evidence/database-acceptance.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/generation-preview.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/integration-ctest.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-debug-ctest.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-orbits-828.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-out-hier-uptime.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-rb1-moons-canonical.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-rb1-orbits-828.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-rb1-outcomes-canonical.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-rb1-planet-orbits.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-rb1-positions-t0.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-rb1-positions-uptime.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-rb1-warning-dist.tsv` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-release-ctest.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/k13-server-load.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/rebuild-comparison.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/rebuild-run-1.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/rebuild-run-2.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/simulation-acceptance.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-013/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-013/moon-generation-policy.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-013/schema-and-identity-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014/asteroid-generation-policy.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014/evidence/asteroid-cli-help.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/asteroid-cli-identity-negatives.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/asteroid-cli-negative.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/database-acceptance-existing-readonly.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/database-acceptance.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/debug-build.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/debug-ctest.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/final-cli-preview-after-negatives.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/final-cli-preview.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/final-git-status.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/final-new-paths.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/final-tracked-diff-files.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/mining-and-simulation.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/pre-existing-git-status.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/pre-rebuild-canonical-dump.txt.gz` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/pre-rebuild-database-metrics.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/prior-science-preservation.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/pure-generation.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-1-canonical-dump.txt.gz` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-1-database-metrics.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-1-dump.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-1-live-verify.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-1-time.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-1.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-101-database-metrics.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-101-live-verify.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-101-time.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-101.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-2-canonical-dump.txt.gz` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-2-dump.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-2-live-verify.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-2-time.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-2.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/rebuild-comparison.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/release-build.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/release-ctest.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/toolchain.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014/generation-dependency-and-compatibility.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014/mining-state-and-respawn-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014/schema-and-apply-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014A/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014A/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014A/cardinality-audit.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014A/evidence/benchmarks.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/live-db-constraints.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/pre-change-scientific-dump.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/rebuild-1000-dump.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/rebuild-1000.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/rebuild-101-run-2-dump.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/rebuild-101-run-2.log` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/rebuild-and-expansion.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/scale-tests.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014A/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014A/generation-dependency-map.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014A/remediation-plan.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014A/scale-and-identity-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014B/assignment-progress.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014B/assignment.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014B/evidence/database-acceptance.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014B/evidence/moon-and-simulation.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014B/evidence/pre-existing-git-status.txt` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014B/evidence/preflight.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014B/evidence/pure-generation.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014B/evidence/rebuild-comparison.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014B/evidence/verification.md` | Assignment-specific execution/acceptance evidence; retain run provenance even when byte-identical to another run. |
| INCLUDE | `assignments/K1007-014B/final-report.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014B/generation-dependency-and-compatibility.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014B/schema-and-apply-contract.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-014B/stellar-and-planetary-policy.md` | Assignment-specific authorization, progress, contract, policy, or final-report record supporting accepted work. |
| INCLUDE | `assignments/K1007-015/assignment-progress.md` | Requested K1007-015 audit deliverable; includes the progress register, final report, and proposed manifest. |
| INCLUDE | `assignments/K1007-015/assignment.md` | Requested K1007-015 audit deliverable; includes the progress register, final report, and proposed manifest. |
| INCLUDE | `assignments/K1007-015/final-report.md` | Requested K1007-015 audit deliverable; includes the progress register, final report, and proposed manifest. |
| INCLUDE | `assignments/K1007-015/proposed-baseline-manifest.md` | Requested K1007-015 audit deliverable; includes the progress register, final report, and proposed manifest. |
| INCLUDE | `migrations/V004__orbit_solutions.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V005__orbit_element_provenance.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V006__orbit_scientific_warnings.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V007__catalog_eligibility.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V008__orbit_apply_ledger.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V009__moon_population.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V010__universe_expansion.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V011__synthetic_population.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `migrations/V012__asteroid_fields.sql` | Versioned schema migration required by the accepted application/database implementation. |
| INCLUDE | `src/CMakeLists.txt` | Build integration for the implemented application and its permanent tests. |
| INCLUDE | `src/activation/activate_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/activation/activation_engine.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/activation/activation_engine.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/activation/activation_json.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/activation/activation_json.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/asteroid_apply.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/asteroid_apply.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/asteroid_generation.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/asteroid_generation.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/asteroid_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/mining_state.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/mining_state.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/position_projection.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/asteroids/position_projection.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/catalog/importer.hpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/catalog/sdk_connection.cpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/generation/canonical.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/canonical.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/completion.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/completion.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/config.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/eligibility.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/eligibility.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/observations.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/observations.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/orbital_math.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/generation/rng.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/moons/config.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/moons/moon_apply_engine.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/moons/moon_apply_engine.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/moons/moon_apply_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/moons/moon_plan.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/moons/moon_plan.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/moons/moon_preview_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/persistence/apply_engine.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/persistence/apply_engine.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/persistence/apply_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/persistence/persistence.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/persistence/persistence.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/preview/preview.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/preview/preview.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/preview/preview_main.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/review/review_policy.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/review/review_policy.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/review/review_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/server/example-server.conf` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/server/server_application.cpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/server/server_config.cpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/server/server_config.hpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/server/universe_loader.cpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/server/universe_loader.hpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/sim/hierarchical_positions.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/sim/hierarchical_positions.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/sim/kepler_propagation.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/sim/kepler_propagation.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/sim/universe.hpp` | Application source/configuration changes required by accepted K1007 implementation. |
| INCLUDE | `src/universe_generation/moon_apply.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/moon_apply.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/moon_population_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/population.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/population.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/population_apply.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/population_apply.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/population_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/universe_apply.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/universe_apply.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/universe_expand_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/universe_generation.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/universe_generation/universe_generation.hpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `src/verification/orbit_positions_tool.cpp` | Application implementation source required by accepted K1007 work. |
| INCLUDE | `tests/CMakeLists.txt` | Permanent tests and test registration/fixture updates for the implemented application. |
| INCLUDE | `tests/asteroid-live-acceptance.sh` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/live-db-comparison-dump.sh` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/live-db-constraints.sh` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/live-db-faults.sh` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/live-db-persistence.sh` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/live-synthetic-population.sh` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/orbit_preview_acceptance.cmake` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/rebuild-dev-db.sh` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/snapshot_generation_acceptance.cmake` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/synthetic_moon_cli_acceptance.cmake` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/synthetic_population_cli_acceptance.cmake` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_activation.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_asteroid_generation.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_asteroid_live_acceptance.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_asteroid_mining_state.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_asteroid_scale.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_generation.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_moon_apply.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_moons.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_orbit_preview.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_orbit_rules.cpp` | Permanent tests and test registration/fixture updates for the implemented application. |
| INCLUDE | `tests/test_persistence.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_review.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_schema_live.cpp` | Permanent tests and test registration/fixture updates for the implemented application. |
| INCLUDE | `tests/test_server_core.cpp` | Permanent tests and test registration/fixture updates for the implemented application. |
| INCLUDE | `tests/test_server_orbits.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_snapshot_generation.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_synthetic_population.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_synthetic_population_scale.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |
| INCLUDE | `tests/test_universe_scalability.cpp` | Permanent automated test or acceptance harness for accepted K1007 work. |

## Approval gate

The owner approved this path list on 2026-12-18. That approval is not authorization to stage, commit, consolidate, or delete. Obtain separate explicit authorization before any such action.
