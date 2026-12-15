# K1007-004 — Astronomical Catalog Acquisition and Import

## 1. Authorization and objective

Implement, test, and execute a reusable **C++20** astronomical-catalog acquisition and MariaDB import pipeline for **Kepler-1007 plus 100 other distinct confirmed-exoplanet host systems** (101 systems total), using the installed HishaFramework SDK and existing local **`kepler1007` development database**. Import every confirmed planet associated with each selected host system, subject to accurate catalog identity and relationship mapping. Preserve source observations and uncertainty without fabricating game-ready properties.

**Authorized:** inspect source/docs and current development schema; research provider policies; make minimal, policy-compliant live catalog requests; implement code/tests/docs; write the selected catalog data to `kepler1007` after the preflight checks below; run repeatability and cleanup-safe acceptance. **Not authorized:** modify HishaFramework or existing K1007-003 migrations; create another database; alter DB accounts/server configuration; drop/truncate tables or delete preexisting non-test data; perform large-scale scraping; implement orbital simulation, procedural generation, gameplay, or K1007-005; stage or commit changes.

The previous assignments and actual checked-in source/schema are authoritative for existing contracts. Do not assume column names, database API behavior, catalog identities, or provider quotas from this assignment. If a required mapping cannot be represented without a schema migration or other architectural change, document the precise incompatibility and stop that portion for owner review; do not silently modify the existing schema.

## 2. Required preflight

1. Read repository `AGENTS.md`, applicable engineering and HishaFramework skills, `assignments/K1007-003/assignment.md`, its final progress/evidence, and the current implementation. Verify branch/HEAD, Git status, installed SDK, builds, migration checksums and live schema. Expected accepted K1007-003 baseline is commit `96e6544` (verify actual HEAD, do not silently reset if different).
2. Use existing `.local/database.env` without printing or copying credentials. Before any write, verify the selected database with `SELECT DATABASE()` = `kepler1007`, required tables/migrations and baseline row counts. Never use a production DB. Preserve any existing data and source identifiers.
3. Inspect the actual 13-table model, keys, constraints, nullability, coordinate/orbit conventions, provenance and simulation-clock contracts. Write a source-to-target field mapping before implementation; explicitly identify fields that cannot be represented.
4. Determine the official NASA Exoplanet Archive interfaces and relevant published policies from authoritative provider documentation. Confirm the actual host/planet identifiers and the available measurements for Kepler-1007; do not infer missing values.
5. Record baseline tests and database state. If any prerequisite is inconsistent, stop and report rather than repairing unrelated state.

## 3. Dataset selection and identity

- Include **Kepler-1007** as one selected system. Select **exactly 100 other distinct host systems** from confirmed exoplanet systems, using a documented deterministic algorithm and stable selection snapshot. Favor diversity in stellar and planetary characteristics, multiplanet systems, missing values, and multi-star systems where unambiguous. Never invent a binary hierarchy from a host name alone.
- Count **systems**, not planet records or star aliases. A host system may contain multiple stellar components; resolve catalog identity and alias ambiguity conservatively. If a host cannot be unambiguously modeled, select a deterministic replacement and record the reason.
- Include **all confirmed planets associated with the 101 selected systems** according to the pinned source snapshot. Record the selection date, catalog query, ordering/tie-breakers, identifiers and source version or retrieval timestamp. Save a manifest of exactly 101 unique system identities and their expected planet membership; reruns using the same snapshot must select the same systems.
- Do not conflate catalog existence with playable-universe membership. Preserve Kepler-1007's existing coordinate-origin semantics; do not assign made-up precise 3D coordinates to unknown objects.
- Prefer official catalog source IDs; aliases are not primary identities. Define matching/upsert keys, source conflict rules, and how later catalog revisions are handled. Never overwrite player-modified or generated game state with catalog updates.

## 4. Provider compliance — mandatory gate before live requests

Create and maintain `assignments/K1007-004/provider-access-and-scaling.md` documenting, **per provider actually used**:

- Official service and documentation URLs, access date, published quotas/rate limits, concurrency, bulk-access guidance, query/result-size limits, caching, attribution/licensing/redistribution rules and any applicable terms; quote only short necessary passages and link to the authoritative pages.
- Clearly separate **published restrictions** from **conservative project defaults** and **unknowns**. An unpublished limit does not mean unlimited access. Do not claim a numerical NASA quota without source verification.
- Choose an approved API/bulk interface for the required 101 systems, minimizing transferred data and avoiding per-object requests when efficient documented queries are available.
- Provide conservative, configurable **per-provider** request rate, concurrency (default one in-flight request per provider), request timeout, maximum response bytes, batch size and maximum records per run. Enforce a hard cap for this assignment; no automatic escalation beyond 101 selected systems and their confirmed planets.
- Implement bounded exponential backoff with jitter, respect `Retry-After` (seconds or HTTP-date), handle 429/503/transient failures, and stop or defer on repeated throttling. Do not evade limits by rotating endpoints, identities or IPs. Avoid unbounded retry loops.
- Cache raw responses or durable snapshots with source URL/query, retrieval time, checksum and relevant metadata. Provide resume/checkpoint behavior that avoids repeated requests and handles partial downloads safely. Do not store secrets in cache or logs.
- Document attribution, licensing and redistribution implications for a future publicly distributed/commercial game; do not assume all public scientific data share one license.
- Model expansion scenarios at **10,000 / 100,000 / 1,000,000+ systems**: expected requests, bytes, elapsed acquisition time and storage, distinguishing measured values from explicit assumptions. Evaluate approved bulk catalogs and when provider coordination/permission would be needed.
- If provider policies are unclear in a way that materially affects the proposed request pattern, stop live acquisition and ask for owner review; offline fixture development may continue.

## 5. Implementation requirements

Implement a maintainable C++20 pipeline using project conventions and the installed HishaFramework SDK for DB access. Prefer a small number of cohesive components over a speculative framework.

### 5.1 Acquisition

- Official NASA Exoplanet Archive query interface (investigate `ps` versus `pscomppars`, their semantics and row multiplicity; select and document the correct representation of composite values and original reference-specific measurements).
- Deterministic query construction with explicitly selected fields, stable ordering, escaping/encoding, bounded result sizes and response validation. Record source URLs and query parameters in evidence, without secrets.
- Download-only command, local-cache/offline validation mode, and explicit DB-import mode. Display an accurate dry-run plan (selected systems, expected planets, inserts/updates/skips/conflicts) without DB mutation.
- Fail closed on malformed responses, missing mandatory identity fields, ambiguous duplicate hosts, unexpected row counts, incomplete pagination or inconsistent source snapshots. Report individual rejected records and reasons without silently dropping them.

### 5.2 Normalization and mapping

- Create a documented mapping from every used source field into existing tables such as `catalog_sources`, `systems`, `system_catalog_ids`, `celestial_bodies`, `catalog_observations`, `body_provenance`, and any other necessary approved tables. Confirm actual names and contracts in source/DDL.
- Preserve source values, units, uncertainty/error bounds, missing/unknown states, provenance/reference, retrieval time and original identifiers wherever schema supports them. Convert units explicitly with tests. Do not treat NULL as zero.
- Distinguish confirmed planet observations from synthesized game-ready orbits. **Do not manufacture masses, eccentricities, inclinations, orbital epochs, 3D positions, barycenters or binary relationships.** An incomplete observed orbit must not be inserted as a validated complete game-ready orbit.
- Reconcile duplicate/alias identities deterministically; use uniqueness constraints and transactional upserts; preserve existing rows and unrelated data. Never delete records merely because they are absent from a later catalog snapshot.
- Define treatment for host-star physical parameters, unknown component structure, multiple planets and cases that cannot yet be represented. Surface blocking cases rather than inventing data.

### 5.3 Database write and operations

- Require explicit `--import` (or equivalent) and verified target DB identity before writes. No automatic import during normal application startup or default tests.
- Apply changes in bounded transactions with appropriate rollback behavior. Respect HishaFramework connection thread ownership and statement/result lifetimes. Do not modify SDK code.
- Make imports idempotent: importing the same pinned snapshot twice creates **zero duplicate systems, planets, aliases or provenance records**; updates must follow documented source/version policy.
- Support safe interruption and resume, durable import-run audit metadata where existing schema permits, actionable error reporting, and a summary of created/updated/unchanged/rejected entities.
- No changes to the existing V001–V003 migration SQL. If new persistence is essential, submit a separate proposed migration and stop for approval before executing it.

## 6. Verification and acceptance

Maintain `assignments/K1007-004/assignment-progress.md` with stable requirement IDs, methods, observed results, evidence paths and status. Store evidence in `assignments/K1007-004/evidence/`. Distinguish deterministic/mocked from real provider and live MariaDB evidence.

**Automated deterministic tests (no network or live DB by default):**

1. Provider query construction, selection ordering and exact 101-system manifest (Kepler-1007 + 100 distinct others).
2. Multi-planet grouping, alias/cross-identification and ambiguous-host rejection.
3. Null/missing values, uncertainty, units, numeric bounds, malformed records and provenance preservation.
4. Retry limits, exponential backoff, jitter bounds, `Retry-After` integer/date handling, 429/503, timeouts, network failure and response-size caps with mocked HTTP and deterministic clock/sleeper.
5. Rate and concurrency limits, maximum record cap, cache hit behavior, resume after interrupted download and safe checksum validation.
6. Dry-run performs no DB writes; explicit import guard refuses incorrect database identity; no credentials in logs.
7. Conflict handling, repeat-import idempotency, rollback on error, and no fabricated game-ready orbital values.

**Controlled live-provider tests:** minimal, policy-compliant requests only after documented policy review; verify source identity, response fields, source timestamp and manifest reproducibility. Never stress-test provider limits against its live service.

**Live development MariaDB acceptance:**

1. Verify target `kepler1007`, migration history, seed data and pre-import counts; record evidence without exposing credentials.
2. Import pinned 101-system dataset, including all confirmed planets associated with the selected systems; verify **101 distinct selected systems**, exact Kepler-1007 identity, planet membership, FK integrity, provenance, missing-value semantics and catalog identifiers. If existing unrelated systems are present, report selected count separately from total database count.
3. Re-import the identical snapshot and assert no duplicate systems, planets, aliases or observations; document legitimate update/unchanged counts.
4. Run an interrupted/resumed import scenario using a controlled local fixture or safe transaction boundary; verify no partial corrupt records or unintended deletions.
5. Confirm no modifications to preexisting unrelated data, migrations or seed values; capture before/after counts and referential-integrity checks.
6. Rebuild Debug and Release and run full default CTest plus opt-in integration tests; preserve K1007-001 through K1007-003 behavior.
7. Review `git status`, `git diff --check`, ignored/untracked artifacts, source/evidence scans for secrets, and complete requirement coverage. Do not stage/commit.

**Completion criteria:** all mandatory checks VERIFIED with observed evidence, or clearly report INCOMPLETE/BLOCKED with exact unmet requirements. Do not label an incomplete or policy-blocked import successful. Do not weaken assertions to force a pass.

## 7. Phases and approval boundaries

**Phase A — investigation and mapping:** verify repository/schema, provider terms, selection algorithm, sample API responses, mapping, and operational safeguards. Write concise design and policy/scaling documents. Proceed to Phase B without a routine approval stop if the design fits the existing schema and verified provider policy. Stop for owner review if a provider restriction, legal ambiguity, schema incompatibility, or destructive operation requires a new decision.

**Phase B — implementation:** downloader, cache, manifest, normalizer, CLI, importer, unit/mocked tests. Build and fix issues autonomously within scope.

**Phase C — controlled acquisition and live development import:** acquire only the approved 101 systems and their confirmed planets, run dry-run, import to verified `kepler1007`, rerun for idempotency, check integrity and record evidence. This assignment explicitly authorizes these bounded development-data writes; no separate routine approval is needed when all gates pass.

**Phase D — regression, documentation and handoff:** Debug/Release verification, evidence, updated progress, provider scaling analysis, changed-file list, final DB counts, remaining issues. Stop. **Do not stage or commit; do not start K1007-005.**

## 8. Required deliverables

- `assignments/K1007-004/assignment.md` (this document).
- `assignments/K1007-004/assignment-progress.md` (maintained continuously).
- `assignments/K1007-004/provider-access-and-scaling.md` (policy, licensing, expansion forecasts).
- `assignments/K1007-004/catalog-mapping-and-selection.md` (source fields, target schema, identity rules, deterministic 101-system manifest strategy).
- `assignments/K1007-004/evidence/` (policy references, command/test output, live import and idempotency results, before/after DB checks).
- Production-quality C++20 acquisition/import code, CLI/help and automated tests integrated with project build system.
- A reproducible, appropriately sized manifest/snapshot or instructions for rebuilding it from the recorded source snapshot, without committing large raw data dumps or secrets.

## 9. Final report format

Report actual branch/HEAD and Git status; provider(s) and access-policy findings; source snapshot and selection method; **101 selected system identities** (manifest path), imported system/star/planet/observation counts; insert/update/skip/reject counts; exact rerun idempotency results; database integrity and baseline preservation; Debug/Release/default/live test results; file changes; policy/scaling risks; and any blocked cases. Clearly separate observed results from estimates and proposed future work.

## 10. Owner decisions addendum (final closeout, 2026-12-14; packaging
## approval 2026-12-15)

The following owner decisions supersede or clarify earlier sections and
are recorded here so the assignment document reflects the shipped
architecture:

1. **Initialization-only lifecycle.** The NASA importer is a one-time
   server initialization tool. It runs against an empty astronomical
   catalog during server installation; once initialization succeeds the
   importer is retired for that installation. There is no catalog
   updating, revision reconciliation, ongoing synchronization, or
   incremental import (this supersedes the idempotent re-import/upsert
   expectations of §5.3/§6; see `assignment-progress.md`
   "Initialization-only conversion" and `catalog-mapping-and-selection.md`
   §7). Future astronomical catalog updates will be implemented in a
   separate future assignment.
2. **Final dataset.** The corrected development database import
   (101 systems / 101 host stars / 215 confirmed planets / 316 bodies,
   snapshot `0ce2537e…`, manifest `23c181ec…`) is the final import. It
   must not be reset or reimported; the importer refuses a second
   initialization by design.
3. **Installation artifacts — Option B approved (2026-12-15).** The pinned
   NASA snapshot is committed to the repository as a gzip-compressed
   installation artifact
   (`assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` +
   checksum sidecar), with the uncompressed snapshot, source metadata,
   selection manifest and offline initialization procedure documented in
   `installation-artifacts.md`. The uncompressed snapshot, temporary
   extraction files and database backups remain excluded from Git; the
   pre-initialization backup is kept locally but never committed or
   deleted.
