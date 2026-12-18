# K1007-014B — Phase 0 Preflight Evidence

Date: 2026-12-17  
Database policy: pre-LIVE; only the existing local `kepler1007` database was
queried. No database was rebuilt or changed in this preflight.

## Repository state

- Repository: `/home/smithkt/git/Kepler-1007`
- Branch: `master`
- HEAD: `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`
- Staged diff: empty.
- Before design-document edits, `git status --porcelain=v2
  --untracked-files=all` contained 15 modified tracked paths, 226 untracked
  paths (including this assignment's untracked `assignment.md` and
  `assignment-progress.md`), and no other entries. These are pre-existing
  repository changes except for the two assignment files created for this
  work; none was staged or overwritten.
- Full raw status snapshot: `evidence/pre-existing-git-status.txt`.
- `.local/` was not read into output or copied; no credentials appear in this
  evidence.

## SDK and toolchain

- Installed HishaFramework version: 0.2.1.
- Prefix: `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`.
- Components used by this project include `Core`, `DatabaseHost`, `MariaDB`,
  and `Runtime`; package discovery comes from the externally supplied prefix.
- Installed package config, `SDK_VARIANT.md`, `PUBLIC_API_REFERENCE.md`,
  database recipe/index and prepared-CRUD example, `AI_ASSISTED_DEVELOPMENT.md`,
  `include/hisha/database/Database.hpp`, and MariaDB provider header were
  inspected. The explicit `Database` connection/result/transaction contracts
  are used; connections and transactions are thread-bound, so worker threads
  must own separate connections.
- Existing Debug, Release and integration builds use the installed SDK. An
  independent temporary HishaFramework DB probe also configured and built
  against this prefix and the externally supplied MariaDB Connector/C prefix.

## Protected inputs and migrations

| Input | SHA-256 |
|---|---|
| V001 `foundation` | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` |
| V002 `bodies_and_orbits_core` | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` |
| V003 `provenance_and_clock` | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` |
| V004 `orbit_solutions` | `ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed` |
| V005 `orbit_element_provenance` | `0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690` |
| V006 `orbit_scientific_warnings` | `0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a` |
| V007 `catalog_eligibility` | `3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980` |
| V008 `orbit_apply_ledger` | `3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6` |
| V009 `moon_population` | `bcf1bda7b87b1a2bf701a158c12166a9d536e98910d4e27634b7bb1ebefe0110` |
| V010 `universe_expansion` | `9456e4da56f9be656991f1820af30749f9264d599de45eb81207fc36a7984a7c` |
| Retained compressed NASA snapshot | `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` |
| Cached uncompressed NASA snapshot | `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c` |
| Retained and cached snapshot metadata | `a3e0657e2549788e6c4d661efb595303d4e5d30a349f4309047deb24d450622c` |
| K1007-012 activation decisions | `07d8e14d4ffe46c2e12e958e74165e986870ad3bdf1a59721b6ae7d28a3b8566` |
| K1007-012 review manifest | `46819d6ea3a6cfce019613e94556a9f7b247a0288afff2308e2ce940c65fcab6` |
| K1007-013 canonical moon fixture | `a78bd0e4609af60bbebadbed39e5e593fe551bc0ada969eb99bc6ad6957abf49` |

All V001–V010 bytes match the existing `tests/rebuild-dev-db.sh` pins. The
retained `.csv.gz` matches its pin; cached CSV and metadata match retained
content. No migration, retained snapshot, activation artifact, or moon fixture
was modified during preflight.

## Authorized live DB baseline

Target identity was checked without displaying credentials:
`kepler1007` at `127.0.0.1:3306`, MariaDB `11.8.6-MariaDB-5ubuntu0.1`.
The independent SDK probe hard-refused any host/database other than that
target and issued SELECTs only.

| State | Baseline |
|---|---:|
| Systems | 10,000 |
| V010 synthetic system mappings | 9,899 |
| Observed systems | 101 |
| Celestial bodies | 10,832 |
| Stars | 10,000 |
| Observed planets | 215 |
| Existing moons | 617 |
| Barycenters | 0 |
| Active orbits | 828 |
| Active planetary orbits | 211 |
| Active lunar orbits | 617 |
| Applied orbit solutions | 211 |
| Deferred draft orbit solutions | 2 |
| Body provenance rows | 10,832 |
| Catalog observations | 7,679 |
| Applied migrations | 10 |

The deterministic pre-change scientific-content dump reported:

`537e3e185ff2afe71e8e95304f16e34112bd8465798d291791a476f8ce393a61`

with the following normalized table-section counts and hashes:

| Section | Rows | SHA-256 |
|---|---:|---|
| `schema_migrations` | 10 | `7b071d6a210b5e2ce0d2ee59350cd1a22c86d3f43843df9dee432b86f3feb711` |
| `catalog_sources` | 1 | `77aa4846199a1c5484687103034d6d6e22fa7c60aef0fe05dcdf737b52cd7856` |
| `generation_runs` | 3 | `856ab776cfca361404060d3c9f8c209d610047026a45172ed96c7d5eae9807d2` |
| `orbit_apply_batches` | 2 | `a66ec49e882c8098db3c8bbc895edf64efb26013f993ae6571b9a6eebf882fe0` |
| `systems` | 10,000 | `9988b5dccb5832cd0e0c5193a9e1c81d183eecf7312b3dc26c773ad45d6c7553` |
| `celestial_bodies` | 10,832 | `6bdfe3acf8f8c18c382c675be7da22f8047966c5d269d42ff5627c774cd76995` |
| `catalog_observations` | 7,679 | `4ce5996480804dc3b0374738e4da8a65fc7b2f9f8fc402fade58a9d4110aa27b` |
| `body_provenance` | 10,832 | `65626c475365c5526c28c8829640bd67c2362c0ac7e205c9dfaf62b93a942c3e` |
| `catalog_eligibility` | 101 | `03f35d17334cc2c37e98e2494ee89f186961f1766e160ff888f73b583db42089` |
| `orbit_solutions` | 213 | `7a1c912020460bff2135b793a92a926041074149e6316bf4e8cee1eed0996f56` |
| `orbit_element_provenance` | 1,704 | `2f2ccfc0992bddf4fe593fc806a1c74711d29ddad4b1b4c3564d39084767a973` |
| `orbit_scientific_warnings` | 22 | `46d6fb431453f335a9822c204fe11c982bcdd7b5a4bcb178009a21beae9ff14f` |
| `orbit_apply_entries` | 2,462 | `3a7e734ae7e2b0824fde59565b4a821bcc71fd3d9a8a60346b683658d5cf81e2` |
| `orbits` | 828 | `9818f66cdcc85bb80e19c2ce0b825c41eabbfebe5cc0f0da72f229fa37306388` |
| `counts` | 15 | `9810ab49f59a2baad423f6e0a7b3458505ec483cdad47ebdc0ab963e532858c6` |

The complete normalized dump excludes only documented nonsemantic surrogate
IDs and write timestamps; it is available during this session at
`/tmp/opencode/k14b-prechange-dump.txt`. The read-only SDK moon verification
reproduced the K1007-013 identity: 215 planet inputs; 144 generated, 43 zero,
28 skipped; 617 existing moon bodies; pinned config and batch identities.

## Baseline execution

All commands used explicit outer and per-test timeouts.

| Command | Result |
|---|---|
| `timeout --kill-after=30s 900s ctest --test-dir build/debug --output-on-failure --timeout 120` | Exit 0; 18/18 passed; 47.06 s |
| `timeout --kill-after=30s 900s ctest --test-dir build/release --output-on-failure --timeout 120` | Exit 0; 18/18 passed; 6.83 s |
| `timeout --kill-after=30s 1800s ctest --test-dir build/integration --output-on-failure --timeout 300` with authorized `.local/database.env` sourced | Exit 0; 20/20 passed; 8.76 s, including `kepler_schema_live_integration` |
| `timeout --kill-after=5s 120s ./build/debug/src/kepler1007-moon-apply` with authorized DB environment | Exit 0; read-only verification only; exact pinned K1007-013 identity and counts |
| `timeout --kill-after=5s 120s tests/live-db-comparison-dump.sh /tmp/opencode/k14b-prechange-dump.txt` | Exit 0; 10,000 systems, 10,832 bodies, 828 orbits; dump hash above |

The schema-live integration suite may create and clean prefixed fixtures. To
verify that it left baseline science unchanged, the normalized dump was run
again to `/tmp/opencode/k14b-post-integration-dump.txt`; `cmp` succeeded and
both dump hashes were exactly
`537e3e185ff2afe71e8e95304f16e34112bd8465798d291791a476f8ce393a61`.
No pre-existing test failure was observed.

## Compatibility conclusions

- V010 supports deterministic incremental growth and batching but generates
  only one star and no planets; the 9,899 current synthetic systems are
  eligible for an explicit, separately versioned completion pass.
- V002/V003 already support `barycenter`, multiple stars, parent-child
  generated planets/moons, physical properties, provenance and active
  Keplerian orbits; no historical migration needs modification.
- The K1007-013 moon core is pure and already enforces parent-relative
  stability. Its existing apply identity is one global pinned observed batch,
  so generated moons need a distinct chunked persistence identity while
  reusing its generator.
- The server loader retains bounded system loading. Hierarchical positions
  currently require a top-level `star` anchor; binary systems require
  barycenter-anchor support and permanent tests.

No mutation or implementation was started before this evidence and the
compatibility design were recorded.
