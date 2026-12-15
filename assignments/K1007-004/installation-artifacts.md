# K1007-004 — Server Installation Artifacts

Final packaging deliverable: the smallest practical set of installation
artifacts that lets a future Kepler-1007 server installation initialize its
astronomical catalog **without contacting NASA**, using the one-time
initialization importer.

**Owner decision (2026-12-15): Option B approved** — the
gzip-compressed NASA snapshot is committed to the repository as a
versioned installation artifact.

## 1. Artifact inventory

### 1.1 Committed installation artifacts (versioned)

| Artifact | Content | Identity |
|---|---|---|
| `artifacts/pscomppars-k1007-004.csv.gz` | Gzip-compressed pinned NASA Exoplanet Archive `pscomppars` snapshot (6,477 data rows, 73 columns) | 1,085,150 bytes; sha256 `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` |
| `artifacts/pscomppars-k1007-004.csv.gz.sha256` | Checksum sidecar: machine-checkable line (`sha256sum -c`) for the compressed artifact + documented uncompressed identity + provenance summary | sha256 `927e7539f74d8969f22324ac13b81271391ad066c17948ac23b7ca1c297cc6cf` |
| `evidence/pscomppars-k1007-004.meta` | Full source metadata: endpoint, exact URL, query, `retrieved_utc=20261214T211546Z`, sha256, byte_count, row_count, precount | sha256 `a3e0657e2549788e6c4d661efb595303d4e5d30a349f4309047deb24d450622c` |
| `selection-manifest.csv` | Final deterministic selection manifest: the 101 selected systems (Kepler-1007 reserved slot 0) with expected planet membership | sha256 `23c181ecbd4dd1983ff690b3d0480dd985b0bd9a9f5eeb3c28a22e6ea57137a5`; 101 system rows; adopted by the owner 2026-12-14 |
| `evidence/selection-rejections.csv` | Selection rejection ledger (218 entries) for audit | sha256 `15e8fb49ca1f8da4965812feea6a3afed2a37104fd8a729e0dd447a2841064a9` |

The **uncompressed** snapshot (15,296,268 bytes; sha256
`0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`) is
**not** committed and stays in the Git-ignored snapshot cache
(`build/catalog-cache/` on the development machine, preserved). The
compressed artifact decompresses to exactly these bytes.

The importer never embeds snapshot data in application source code; it
reads the snapshot files from a cache directory at run time (`--cache-dir`).

### 1.2 Snapshot provenance

- Source: NASA Exoplanet Archive TAP service,
  `https://exoplanetarchive.ipac.caltech.edu/TAP/sync`, table `pscomppars`
  (Composite Parameters for Confirmed Planets & Host Stars), 73 explicit
  columns ordered by `pl_name`. Full exact URL and query:
  `evidence/pscomppars-k1007-004.meta`.
- Retrieved: `20261214T211546Z`; 6,477 data rows; TAP pre-count
  cross-check 6,477 = 6,477 (no drift between the count query and the
  snapshot query).
- Uncompressed identity: 15,296,268 bytes; sha256
  `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`.
- Compression: `gzip -9 -n` (deterministic: no embedded filename or
  timestamp), verified reproducible byte-for-byte — two independent
  compressions of the uncompressed snapshot are identical to the committed
  artifact (evidence `evidence/packaging-offline-install.txt`).

## 2. Offline installation procedure (no NASA contact)

Run on a fresh server installation against a **new, empty** `kepler1007`
database (created and migrated by the standard schema tooling; the importer
refuses to create or alter schema). All commands run from the repository
root. No network requests are made at any step.

```sh
# 1. Locate the packaged artifact.
ls assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz

# 2. Verify the compressed artifact's checksum against the sidecar.
(cd assignments/K1007-004/artifacts && sha256sum -c pscomppars-k1007-004.csv.gz.sha256)
#    Expected: "pscomppars-k1007-004.csv.gz: OK"

# 3. Decompress safely into the snapshot cache directory (never overwrite
#    an existing cache entry; the cache directory is Git-ignored).
mkdir -p build/catalog-cache
gzip -dc assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz \
    > build/catalog-cache/pscomppars-k1007-004.csv

# 4. Verify the uncompressed CSV checksum (pins source identity).
sha256sum build/catalog-cache/pscomppars-k1007-004.csv
#    Expected: 0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c

# 5. Validate the source metadata (place the committed copy as the
#    cache's .meta; the tool verifies the CSV sha256 against it).
cp assignments/K1007-004/evidence/pscomppars-k1007-004.meta \
    build/catalog-cache/pscomppars-k1007-004.meta
./build/release/src/kepler1007-catalog verify
#    Expected: "snapshot checksum, CSV contract and selection verified
#    (offline)"; systems=101; slot 0 (reserved): Kepler-1007

# 6. Verify the deterministic selection manifest reproducibility.
./build/release/src/kepler1007-catalog \
    --manifest=/tmp/recomputed-manifest.csv \
    --rejections=/tmp/recomputed-rejections.csv plan
cmp /tmp/recomputed-manifest.csv \
    assignments/K1007-004/selection-manifest.csv
cmp /tmp/recomputed-rejections.csv \
    assignments/K1007-004/evidence/selection-rejections.csv
#    Expected: both comparisons silent (byte-identical)

# 7. Execute the existing initialization-only importer.
#    Environment: KEPLER_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE
#    (NAME must be kepler1007; names only are ever reported).
./build/release/src/kepler1007-catalog import            # dry run, zero writes
./build/release/src/kepler1007-catalog import --import   # authorized one-time init

#    Expected result: source created; 101 systems, 101 catalog ids,
#    316 bodies (101 stars + 215 planets), 316 provenance rows,
#    7,679 observations, 0 orbits; 32 fail-closed property rejections.
#    A second `import --import` refuses with "already initialized"
#    (exit 1, zero changes, no transaction opened).
```

No code integration was needed: the tool's existing `--cache-dir` option
consumes the extraction directory directly. No general-purpose installer or
deployment framework was introduced — the procedure above is a documented
sequence of existing tool commands.

Integrity is verified **before any database write** by construction:
`import` calls `load_and_validate` (CSV sha256 against the `.meta` value,
full CSV contract parse, deterministic selection validation) before it even
reads the database environment or connects. The importer preflight then
verifies DB identity (`kepler1007`), schema, migration history (version +
name + SHA-256 of the repo migration files), seeded constants/body types,
and an EMPTY catalog — all before the transaction opens.

## 3. Exclusion policy

- **Uncompressed snapshot**: stays in `build/catalog-cache/` (Git-ignored
  via `build/`); never committed, never embedded in source.
- **Temporary extraction files**: installations extract to the cache
  directory or a temporary directory outside the repository; nothing
  extraction-related is committed. Verification of this pass used
  `/tmp/opencode/`.
- **Database backups**:
  `evidence/backup-kepler1007-preinit-20261215T001942Z.sql` (~2.0 MB,
  backup of the SUPERSEDED pre-correction import) is kept on the
  development machine but **excluded from Git** via `.gitignore`
  (`assignments/*/evidence/backup-*.sql`). It is evidence of the completed
  Phase 4 maintenance and is never deleted by tooling.

## 4. Explicit non-goals

- No automated installer or deployment framework: the procedure in §2 is a
  documented sequence of existing tool commands, nothing more.
- No catalog updating, revision reconciliation, incremental import, or
  scheduled synchronization — the importer is retired once initialization
  succeeds. Future catalog updates are a separate future assignment.
- No destructive cleanup: an initialized catalog is never modified,
  truncated or deleted by the importer.

## 5. Licensing note

Licensing/redistribution of the snapshot for any future publicly
distributed game remains governed by `provider-access-and-scaling.md` §6
(mixed third-party reference licenses; re-verify before commercial
distribution). Committing the compressed artifact to this repository is a
repository policy decision (owner-approved 2026-12-15); it does not resolve
that licensing question.
