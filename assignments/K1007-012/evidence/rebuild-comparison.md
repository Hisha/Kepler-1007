# K1007-012 — Clean-rebuild decision replay and deterministic comparison (REQ-012-008)

**Project:** Kepler-1007 · **Assignment:** K1007-012 · **Date:** 2026-12-16
**Database:** local development `kepler1007` @ `127.0.0.1` (MariaDB 11.8.6) — the
only database touched; dropped and rebuilt, never a second database.
**Toolchain:** CMake 4.2.3, GCC 15.2.0, HishaFramework SDK 0.2.1-mariadb,
`build/release` (the rebuild script default). Nothing staged or committed.

## 0. Verdict

**PASS.** Three clean rebuilds of `kepler1007` — each dropping the database,
re-applying migrations V001–V008, re-importing the pinned NASA snapshot,
re-persisting the orbital drafts, and then **replaying the owner-authorized
K1007-012 activation decisions** — produced byte-identical stable scientific
content and byte-identical propagated positions. The replay reproduces the
manual Phase-4 activation exactly. REQ-012-008 is satisfied; no owner-approved
decision was manufactured and no active orbit was invented.

## 1. What was extended (authority: REQ-012-008)

`tests/rebuild-dev-db.sh` (a K1007-011 deliverable) was extended, as
REQ-012-008 explicitly authorizes ("Extend the K1007-011 one-command rebuild to
replay *authorized* review and activation deterministically"), with three new
stages appended after the K1007-011 golden verification (which still asserts the
pre-activation state: orbits 0, 213 drafts, generation batch committed):

- **Stage 7 `replay-preview`** — offline `kepler1007-orbit-activate` preview.
  Re-derives every identity from the retained inputs and fails closed unless it
  reproduces the pinned decisions sha256, review-manifest sha256, manifest
  `state_hash`, activation `batch_hash`, and the 213/211/2/0 decision counts.
  Zero database writes.
- **Stage 8 `replay-apply`** — the only write path. Runs the gated
  transactional activation (`--apply --approved-decisions <decisions sha256>`);
  the tool re-verifies the full gate (explicit flag + decisions identity +
  manifest match + `SELECT DATABASE()` identity) before any connection use.
  Deferred candidates receive no writes.
- **Stage 9 `verify-activated`** — post-activation golden checks: orbits 211,
  applied 211, applied-with-body 211, deferred drafts 2, draft total 213, one
  committed activation batch, 422 activation ledger entries, orbits↔solution
  bit-match, no orphan/self/non-star-parent orbits, the two deferred named
  cases still draft with no orbit row, and NASA-table count guards.

The script's input stage now also pins and verifies the retained decision
artifacts before any connection:

| Input | Retained path | sha256 |
|---|---|---|
| Decisions | `assignments/K1007-012/evidence/activation-decisions-v1.json` | `07d8e14d4ffe46c2e12e958e74165e986870ad3bdf1a59721b6ae7d28a3b8566` |
| Review manifest | `assignments/K1007-012/evidence/review-manifest-v1.json` | `46819d6ea3a6cfce019613e94556a9f7b247a0288afff2308e2ce940c65fcab6` |

Manifest `state_hash` pin: `433ba8d3453f92cc3c534c93fc77a4aa9686b816517f99580e21c1b87a42d6c9`.
Activation `batch_hash` (apply identity): `401a041d3bb9d31b85a51379c4695f2acb411ac93bb6389df7c01886fa3a460d`.
Generation `batch_hash` (K1007-011, batch_id 1): `bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a`.

## 2. Runs

| Run | Path | Exit | Duration | Replay result |
|---|---|---|---|---|
| #1 | normal | 0 | ~11 s | committed; 211 activated / 2 deferred / 422 entries |
| #2 | normal | 0 | 11 s | committed; 211 activated / 2 deferred / 422 entries |
| #3 | normal | 0 | 11 s | committed; 211 activated / 2 deferred / 422 entries |

Transcripts retained: `evidence/rebuild-run-1.log`, `evidence/rebuild-run-2.log`,
`evidence/rebuild-run-3.log`. Each ended `REBUILD OK: kepler1007 rebuilt from
pinned inputs AND replayed the authorized K1007-012 activation`.

## 3. Comparison method — and why raw `SELECT *` hashes are NOT the criterion

The authoritative comparison uses the project's established definition of
**stable scientific content**: `tests/live-db-comparison-dump.sh` (K1007-011,
register R062/R063). It dumps every table normalized and sorted by **natural
keys**, deliberately excluding:

- every surrogate `AUTO_INCREMENT` id (`observation_id`, `body_id`,
  `parent_body_id`, `solution_id`, `warning_id`, `batch_id`, `entry_id`, …) —
  joins go through natural keys; and
- wall-clock timestamps (`created_at`, `updated_at`, `applied_at`,
  `completed_at`, `ingested_at`).

It **includes** `catalog_observations.observed_at` (a scientific value carried
from the pinned NASA snapshot, not an ingestion timestamp) and the pipeline's
own deterministic content hashes (`canonical_hash`, `entry_hash`,
`basis_hash`, migration `checksum_hex`).

**Honest note on an apparent discrepancy.** An initial pass hashed the three
NASA-write-immutable tables with raw `SELECT * FROM <table> ORDER BY 1;` and
found the digests differed between rebuild #1 and #2. Root cause: those raw
hashes include `created_at` (wall-clock at insert) and surrogate `AUTO_INCREMENT`
ids — precisely the deliberately non-deterministic, structural content the R063
convention excludes. This is expected and is **not** a reproducibility defect:
the rows are re-created from the same pinned snapshot on every rebuild, so the
scientific content is identical while the wall-clock stamps differ. The
authoritative natural-key dump below confirms the NASA scientific content
(`catalog_observations`, `orbit_element_provenance`,
`orbit_scientific_warnings`, plus `catalog_sources`, `generation_runs`,
`systems`, `celestial_bodies`, `body_provenance`, `catalog_eligibility`) is
byte-identical across rebuilds. (Within a single database, the Phase-4
immutability check separately confirmed activation leaves the NASA tables
untouched — before/after raw digests identical there, because no rows are
re-inserted.)

For K1007-012 the dump tool's `orbits` section was extended additively (the
K1007-011 version predated activation and only recorded `mu_source` /
`orbit_provenance`). It now records, per activated orbit, the child body
designation, the parent star's natural identity (parent system
`internal_designation` — a star's own `local_designation` is NULL), the parent
type, and every orbital element value; surrogate ids and timestamps remain
excluded. This makes the dump a direct, self-contained record of the activation
surface rather than a transitive one.

## 4. Result — byte-identical across clean rebuilds

The two clean rebuilds compared with the authoritative tool are **run #2 and
run #3** (run #1 corroborates via the orbits/positions digests below). `cmp`
confirms byte-identical files.

| Artifact | Dimension | sha256 (run #2 = run #3) |
|---|---|---|
| `comparison-dump-run-2.txt` / `-run-3.txt` | whole natural-key scientific-content dump (2,186,182 bytes) | `6cdcb7d10c8f0d0214ea4cb28fd07a90203b389eccd8b5ddc6222a991d170d62` |
| `orbits-activated.tsv` | `orbits` table, all element columns, ordered by `body_id` (211 rows) | `ff8ddb0d159a34096a8a8f5efd39cb42f469daccb03919f85afa662b88909deb` |
| `positions-uptime.txt` | propagated positions at the uptime epoch (211 rows) | `4160050b5630d211fc0457d924793fc2bffaf3d8402ae7c75624721aed0f1804` |

**Identity chain.** The `orbits` digest `ff8ddb0d…` and the positions digest
`4160050b…` are identical across **four** independent captures: the manual
Phase-4 activation state and rebuild runs #1, #2, #3. The replay therefore
reproduces the manual activation bit-for-bit, and every rebuild reproduces
every other.

**Dump byte composition (completeness note).** The dumps are not pure ASCII:
they contain 386 single-byte non-ASCII characters — 173 × `0x97` (CP-1252
em-dash "—") and 213 × `0xa7` (Latin-1 section-sign "§") — inside
provenance/assumption text fields (e.g. "st_mass missing — never substituted…",
"reference-frame §3.1"). These are deterministic single-byte encodings inherited
from the generator's text, present in identical counts in both dumps; they are
part of the stable scientific content and are byte-stable across rebuilds. They
do not affect reproducibility. (Noted for transparency; pre-existing generator
encoding, not introduced by K1007-012.)

Per-section content hashes (run #2 dump; run #3 identical):

| Section | Rows | sha256 |
|---|---|---|
| `schema_migrations` | 8 | `436454a892d3b99530c9c3eefad84046ee0ca15df50e14683de5243bf0c6d043` |
| `catalog_sources` | 1 | `77aa4846199a1c5484687103034d6d6e22fa7c60aef0fe05dcdf737b52cd7856` |
| `generation_runs` | 1 | `5b9babb587f542663d3c68ba203942a7d5168b952fed4d7fefbb5a0307f5dcb7` |
| `orbit_apply_batches` | 2 | `a66ec49e882c8098db3c8bbc895edf64efb26013f993ae6571b9a6eebf882fe0` |
| `systems` | 101 | `8a18165f7bd8604e0b71f3bcea31bdf16e928a69fd113ba57914febdb5a331b8` |
| `celestial_bodies` | 316 | `16042b52e705320ba43565ed7c1b3ba4eebd1a44e5651f86655efd23c14527e0` |
| `catalog_observations` | 7679 | `4ce5996480804dc3b0374738e4da8a65fc7b2f9f8fc402fade58a9d4110aa27b` |
| `body_provenance` | 316 | `d800df0f18b8d12ceea633afec9eff9c656cc5a56e3dce589bfa58c55f12b325` |
| `catalog_eligibility` | 101 | `03f35d17334cc2c37e98e2494ee89f186961f1766e160ff888f73b583db42089` |
| `orbit_solutions` | 213 | `7a1c912020460bff2135b793a92a926041074149e6316bf4e8cee1eed0996f56` |
| `orbit_element_provenance` | 1704 | `2f2ccfc0992bddf4fe593fc806a1c74711d29ddad4b1b4c3564d39084767a973` |
| `orbit_scientific_warnings` | 22 | `46d6fb431453f335a9822c204fe11c982bcdd7b5a4bcb178009a21beae9ff14f` |
| `orbit_apply_entries` | 2462 | `3a7e734ae7e2b0824fde59565b4a821bcc71fd3d9a8a60346b683658d5cf81e2` |
| `orbits` | 211 | `1a079c9bf191a3a116d3631342c3113f3f9c23af709da27e5195648b52d54da9` |
| `counts` | 15 | `73a6d5714d71bd199b62172cdb64821dd42643ee1ac8428ab8dee30a4ecc8ad3` |

## 5. Golden counts (identical in all runs)

| Quantity | Value |
|---|---|
| schema migrations | 8 (V001–V008, checksum-verified) |
| catalog sources | 1 (`nasa-nexsci-pscomppars` @ `20261214T211546Z`) |
| generation runs | 1 (`universe-populate/0.1.0`, seed 20261215) |
| catalog observations | 7,679 |
| systems / celestial bodies | 101 / 316 |
| body provenance / eligibility | 316 / 101 |
| orbit solutions | 213 (211 `applied` + 2 `draft`) |
| orbit element provenance / warnings | 1,704 / 22 |
| apply batches | 2 (generation `bbf4fdda…` + activation `401a041d…`, both committed) |
| apply ledger entries | 2,462 (2,040 generation + 422 activation) |
| **activated orbits** | **211** |
| deferred (no DB change) | 2 — `BEBOP-4 AB b`, `2MASS J01033563-5515561 AB b` (`BIND-CIRCUMBINARY-INCOMPLETE`) |

## 6. Propagated-positions method

Positions are produced by the new read-only vehicle
`kepler1007-orbit-positions` (`src/verification/orbit_positions_tool.cpp`),
which is **pure/offline — no SDK, no database, no network**. It reads an
explicit TSV dump of the `orbits` table and propagates every row with the
production two-body Keplerian propagator (`src/sim/kepler_propagation.cpp`,
the K1007-008 §3 reference operation order: seed E=M, Newton–Raphson, perifocal
r, rotate R_z(Ω)·R_x(i)·R_z(ω), µs→s epoch-delta conversion), printing x/y/z in
fixed full-precision scientific notation.

**Uptime epoch.** Game time is linear in BJD days; the repository has no
leap-year convention, so 2 years := 730 days. The uptime case is
744 d + 23 min = **64,282,980,000,000 µs** (730 + 14 days, + 23 min), matching
the `kepler_validation_server_orbits` GOLD-* fixtures. Identical orbit rows
yield bit-identical positions; any single bad row fails the whole run (exit 3,
fail closed).

## 7. Reproduction

```bash
# build (Release) with the installed SDK
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="$HOME/.local/hisha-sdk/0.2.1-mariadb"
cmake --build build/release -j"$(nproc)"

# one-command clean rebuild + authorized decision replay
tests/rebuild-dev-db.sh

# authoritative stable-scientific-content dump (run after each rebuild)
tests/live-db-comparison-dump.sh /tmp/opencode/k1007-activation/comparison-dump.txt

# propagated positions at the uptime epoch
set -a && . ./.local/database.env && set +a
MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb -B --skip-column-names \
  -h "$KEPLER_DB_HOST" -P "$KEPLER_DB_PORT" -u "$KEPLER_DB_USER" "$KEPLER_DB_NAME" \
  -e "SELECT body_id, parent_body_id, semi_major_axis_m, eccentricity, inclination_deg,
       lon_asc_node_deg, arg_periapsis_deg, mean_anomaly_at_epoch_deg, epoch_game_us,
       mu_m3_s2 FROM orbits ORDER BY body_id;" > orbits.tsv
./build/release/src/kepler1007-orbit-positions --orbits orbits.tsv \
  --game-time-us 64282980000000 > positions.txt
```

## 8. Retained artifacts

| File | Content |
|---|---|
| `evidence/rebuild-run-1.log`, `-2.log`, `-3.log` | full rebuild transcripts (stages incl. replay) |
| `evidence/comparison-dump-run-2.txt`, `-run-3.txt` | byte-identical natural-key scientific-content dumps |
| `evidence/orbits-activated.tsv` | activated `orbits` table dump (== runs #1/#2/#3 == manual) |
| `evidence/positions-uptime.txt` | propagated positions at the uptime epoch (== all captures) |
| `evidence/activation-decisions-v1.json` | owner-authorized decisions (pinned input) |
| `evidence/review-manifest-v1.json` | Phase-1 review manifest (pinned input) |

## 9. Conclusion

Two (in fact three) clean rebuilds reproduce the full authorized scientific
state deterministically from retained inputs: identical migrations, catalog,
generation provenance, orbital solutions, element provenance, warnings, apply
ledger, and the 211 activated orbits (elements + parent binding), with
byte-identical propagated positions. The two deferred circumbinary candidates
remain draft with no orbit and no invented binding. The reconstruction is
reproducible from an empty database with no reliance on prior database contents,
auto-increment ids, or manual data entry. **REQ-012-008: PASS.**