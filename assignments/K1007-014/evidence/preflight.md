# K1007-014 — Preflight Evidence

Date: 2026-12-17. All database observations below were read-only and targeted
only the existing pre-LIVE `kepler1007` database on loopback. No schema or
database content was changed during preflight.

## Repository

- Branch: `master`.
- HEAD: `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`.
- Staged diff: empty.
- The repository had 15 modified tracked paths and extensive untracked
  assignments/source/migrations/tests before K1007-014 implementation; this is
  intentional prior work and has been preserved. The complete pre-implementation
  status is `pre-existing-git-status.txt`.
- No assignment-local `assignment.json` was present.

## Toolchain and installed SDK

- CMake caches use `/usr/bin/c++`, GNU Make, Debug and Release build trees.
- Installed HishaFramework package: 0.2.1, prefix
  `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`.
- The package config reports version 0.2.1. The application already requests
  `Core`, `DatabaseHost`, `MariaDB`, and `Runtime`; asteroid persistence uses
  the existing installed `DatabaseHost`/`MariaDB` dependency path and
  `catalog::SdkCatalogConnection`, not private SDK interfaces.
- Inspected installed `recipes/README.md`,
  `recipes/database/transactions-and-failure-handling.md`,
  `PUBLIC_API_REFERENCE.md`, `AI_ASSISTED_DEVELOPMENT.md`, and
  `include/hisha/database/Database.hpp`. The SDK requires explicit transaction
  result handling and reconciliation for unknown commit outcomes; database
  resources are connection-affine/thread-bound.

## Protected inputs and migration inventory

The current migration inventory is V001–V011; the next additive migration is
V012. Verified SHA-256 values:

| Input | SHA-256 |
|---|---|
| V001 | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` |
| V002 | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` |
| V003 | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` |
| V004 | `ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed` |
| V005 | `0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690` |
| V006 | `0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a` |
| V007 | `3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980` |
| V008 | `3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6` |
| V009 | `bcf1bda7b87b1a2bf701a158c12166a9d536e98910d4e27634b7bb1ebefe0110` |
| V010 | `9456e4da56f9be656991f1820af30749f9264d599de45eb81207fc36a7984a7c` |
| V011 | `910b07247e6603829f22bfc07f9462348602686955bbc06dd4e6c19a7df04f83` |
| Retained NASA snapshot | `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` |
| Retained NASA snapshot metadata | `a3e0657e2549788e6c4d661efb595303d4e5d30a349f4309047deb24d450622c` |
| K1007-012 activation decisions | `07d8e14d4ffe46c2e12e958e74165e986870ad3bdf1a59721b6ae7d28a3b8566` |
| K1007-012 review manifest | `46819d6ea3a6cfce019613e94556a9f7b247a0288afff2308e2ce940c65fcab6` |
| K1007-013 canonical moon fixture | `a78bd0e4609af60bbebadbed39e5e593fe551bc0ada969eb99bc6ad6957abf49` |

No protected migration, NASA source or predecessor evidence was edited.

## Read-only database baseline

Verified target: `kepler1007` at `127.0.0.1:3306`, MariaDB
`11.8.6-MariaDB-5ubuntu0.1`.

- Systems: 1,101 (101 observed, 1,000 synthetic).
- Synthetic completion: V010 maps 1,000 systems; V2 population and moon
  completion each cover 1,000 synthetic systems.
- Bodies: 13,770; active orbits: 12,665.
- Catalog observations: 7,679; observed planets: 215; observed-parent moons:
  617; observed activated planetary orbits: 211; protected draft/deferred
  candidates: 2.
- Applied migrations: 11.
- Legacy V002 `asteroid_field_properties` rows: 0. This legacy body-attached
  schema is not used for the new non-celestial asteroid field definitions.
- Normalized full scientific dump:
  `da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa`
  (58,312,572 bytes), matching the accepted K1007-014B clean rebuild hash.
  Baseline dump is retained outside the repository at
  `/tmp/opencode/k14-preflight-normalized-dump.txt`.
- The integration CTest suite was run after the baseline dump; a second dump
  had the same hash and `cmp` succeeded. The integration suite left the
  database scientific state unchanged.

## Baseline tests

Commands used explicit outer and per-test timeouts:

| Command | Result |
|---|---|
| `timeout --kill-after=5s 900s ctest --test-dir build/debug --output-on-failure --timeout 180` | Exit 0; 22/22 passed; 131.94 s |
| `timeout --kill-after=5s 900s ctest --test-dir build/release --output-on-failure --timeout 180` | Exit 0; 22/22 passed; 18.04 s |
| `timeout --kill-after=30s 1800s ctest --test-dir build/integration --output-on-failure --timeout 300` with ignored `.local/database.env` loaded | Exit 0; 24/24 passed; 19.37 s |
| Read-only dump before/after integration + `cmp -s` | Exit 0; same normalized hash above |

No pre-existing baseline failure was observed. No credentials were printed or
copied into assignment evidence.
