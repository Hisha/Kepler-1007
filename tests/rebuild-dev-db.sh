#!/usr/bin/env bash
# K1007-011: deterministic clean rebuild of the local development
# `kepler1007` MariaDB database.
#
# Normative contract: assignments/K1007-011/rebuild-contract.md
# Assignment:         assignments/K1007-011/assignment.md (REQ-011-002).
#
# Rebuilds ONLY the local development `kepler1007` database from retained
# inputs, in this fixed order:
#
#   1. verify target identity and every source input (fail closed);
#   2. drop + recreate `kepler1007` (no other database is ever touched);
#   3. apply migrations V001-V012 in order via kepler1007-schema-migrate
#      (checksum-verified by the real migration runner);
#   4. initialize the NASA catalog from the pinned LOCAL snapshot via
#      kepler1007-catalog import --import (no network, no fresh download
#      while the pinned snapshot is valid);
#   5. persist orbital drafts via the gated kepler1007-orbit-apply
#      pipeline (preview -> batch-identity gate -> --apply);
#   6. verify golden counts, schema history, source identity, and the
#      committed apply state (the K1007-011 pre-activation state: orbits 0,
#      213 drafts);
#   7. replay the owner-authorized K1007-012 activation decisions via the
#      gated kepler1007-orbit-activate pipeline (preview -> identity gate ->
#      --apply); deferred candidates receive no writes (REQ-012-008);
#   8. verify the post-activation golden state (211 orbits, 211 applied,
#      2 deferred drafts, committed activation batch, NASA-table immutability);
#   9. verify the K1007-013 moon population read-only against the pinned
#      generator identity (seed, config identity, policy/algorithm versions,
#      batch hash, decision counts) before any moon write is authorized;
#  10. apply the deterministic observed moon population via the gated
#      kepler1007-moon-apply pipeline (verify -> batch-identity gate ->
#      --apply --approved-batch);
#  11. verify the post-moon golden state (828 orbits = 211 UNCHANGED planet
#      orbits + 617 moon orbits, 617 entries/outcomes/warnings, pinned run
#      identity, deferred candidates still orbitless, NASA-table
#      immutability).
#  12. append V010 synthetic systems, complete their V2 stellar/planetary
#      populations, then complete generated moons in separate resumable
#      approved batches.
#  13. complete every system's asteroid field/resource/node stage in bounded
#      preview-approved batches.
#
# Steps 7-8 make the rebuild reproduce the FULL authorized K1007-012
# scientific state deterministically from retained inputs (no reliance on
# auto-increment IDs or manual SQL). K1007-012 authority:
# assignments/K1007-012/assignment.md REQ-012-008 and activation-contract.md.
# Steps 9-11 add the K1007-013 deterministic moon population on top of that
# baseline (REQ-013-008, one-command pre-LIVE reconstruction); authority:
# assignments/K1007-013/assignment.md REQ-013-008 and
# evidence/database-acceptance.md.
#
# No ad-hoc SQL data fixes, no reliance on leftover database rows, and no
# credentials are ever printed (the DB client authenticates via MYSQL_PWD
# in the environment; the tools report variable NAMES only). Any stage
# failure exits nonzero with a stage-tagged diagnostic.
#
# Usage:
#   tests/rebuild-dev-db.sh
#   KEPLER_REBUILD_BUILD_DIR=build/debug tests/rebuild-dev-db.sh
#   KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT=1000 \
#     KEPLER_UNIVERSE_BATCH_SIZE=64 tests/rebuild-dev-db.sh
#   KEPLER_SYNTHETIC_POPULATION_SEED=... \
#   KEPLER_SYNTHETIC_POPULATION_POLICY=... \
#   KEPLER_SYNTHETIC_MOON_SEED=... \
#   KEPLER_SYNTHETIC_MOON_POLICY=... tests/rebuild-dev-db.sh
# Defaults: total systems=101 (development fixture), batch size=64.
# Valid total design range is 101..1000000; this does not imply that the
# requested scale has previously been benchmarked.
#
# Required environment (from .local/database.env, git-ignored; sourced by
# this script; values are never printed):
#   KEPLER_DB_HOST   — must be 127.0.0.1 (local development only)
#   KEPLER_DB_PORT   — TCP port (numeric)
#   KEPLER_DB_NAME   — must be kepler1007
#   KEPLER_DB_USER   — database account
#   KEPLER_DB_PASSWORD — database password (never printed)
#   KEPLER_DB_CA_FILE  — TLS CA file for the connection

set -euo pipefail
export LC_ALL=C

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

STAGE="init"
START_EPOCH="$(date +%s)"

die() {
    printf 'REBUILD FAILED [stage=%s]: %s\n' "$STAGE" "$*" >&2
    exit 1
}
stage() {
    STAGE="$1"
    printf '\n== [stage=%s] %s ==\n' "$STAGE" "$2"
}

# ── Pinned identities (fail closed on any drift) ───────────────────────────
EXPECTED_DB_NAME="kepler1007"
EXPECTED_DB_HOST="127.0.0.1"
TARGET_SYSTEM_COUNT="${KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT:-101}"
UNIVERSE_BATCH_SIZE="${KEPLER_UNIVERSE_BATCH_SIZE:-64}"
SYNTHETIC_POPULATION_SEED="${KEPLER_SYNTHETIC_POPULATION_SEED:-5418164810345689138}"
SYNTHETIC_POPULATION_POLICY="${KEPLER_SYNTHETIC_POPULATION_POLICY:-k1007-stellar-planets-v1}"
SYNTHETIC_MOON_SEED="${KEPLER_SYNTHETIC_MOON_SEED:-5418164810345696561}"
SYNTHETIC_MOON_POLICY="${KEPLER_SYNTHETIC_MOON_POLICY:-k1007-synthetic-moons-v1}"
ASTEROID_SEED="${KEPLER_ASTEROID_SEED:-5418164810345693523}"
ASTEROID_POLICY="${KEPLER_ASTEROID_POLICY:-k1007-asteroid-fields-v1}"
[[ "$TARGET_SYSTEM_COUNT" =~ ^[0-9]+$ ]] \
    && [ "$TARGET_SYSTEM_COUNT" -ge 101 ] \
    && [ "$TARGET_SYSTEM_COUNT" -le 1000000 ] \
    || die "KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT must be an integer in [101, 1000000]"
[[ "$UNIVERSE_BATCH_SIZE" =~ ^[0-9]+$ ]] \
    && [ "$UNIVERSE_BATCH_SIZE" -ge 1 ] \
    && [ "$UNIVERSE_BATCH_SIZE" -le 4096 ] \
    || die "KEPLER_UNIVERSE_BATCH_SIZE must be an integer in [1, 4096]"
[[ "$SYNTHETIC_POPULATION_SEED" =~ ^[0-9]+$ ]] \
    || die "KEPLER_SYNTHETIC_POPULATION_SEED must be an unsigned integer"
[[ "$SYNTHETIC_MOON_SEED" =~ ^[0-9]+$ ]] \
    || die "KEPLER_SYNTHETIC_MOON_SEED must be an unsigned integer"
[[ "$ASTEROID_SEED" =~ ^[0-9]+$ ]] \
    && [ "$ASTEROID_SEED" -le 9223372036854775807 ] \
    || die "KEPLER_ASTEROID_SEED must be an integer in [0, INT64_MAX]"
[[ "$SYNTHETIC_POPULATION_POLICY" =~ ^[A-Za-z0-9._-]{1,64}$ ]] \
    || die "KEPLER_SYNTHETIC_POPULATION_POLICY must be 1-64 ASCII letters, digits, '.', '_' or '-'"
[[ "$SYNTHETIC_MOON_POLICY" =~ ^[A-Za-z0-9._-]{1,64}$ ]] \
    || die "KEPLER_SYNTHETIC_MOON_POLICY must be 1-64 ASCII letters, digits, '.', '_' or '-'"
[[ "$ASTEROID_POLICY" =~ ^[A-Za-z0-9._-]{1,64}$ ]] \
    || die "KEPLER_ASTEROID_POLICY must be 1-64 ASCII letters, digits, '.', '_' or '-'"

SNAPSHOT_NAME="pscomppars-k1007-004"
CACHE_DIR="build/catalog-cache"
SNAPSHOT_CSV="${CACHE_DIR}/${SNAPSHOT_NAME}.csv"
SNAPSHOT_META="${CACHE_DIR}/${SNAPSHOT_NAME}.meta"
SNAPSHOT_SHA256="0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c"
SNAPSHOT_BYTES="15296268"

# Retained, protected K1007-004 artifacts (read-only recovery inputs).
RETAINED_GZ="assignments/K1007-004/artifacts/${SNAPSHOT_NAME}.csv.gz"
RETAINED_GZ_SHA256="6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3"
RETAINED_META="assignments/K1007-004/evidence/${SNAPSHOT_NAME}.meta"

# orbit-apply evidence metadata (same retained file; supplies
# retrieved_utc = catalog_version and the snapshot sha256 pin).
ORBIT_METADATA="${RETAINED_META}"
CATALOG_VERSION="20261214T211546Z"
SOURCE_KEY="nasa-nexsci-pscomppars"

# Approved batch identity from the K1007-010 verified pipeline. The apply
# stage refuses to run unless a FRESH preview reproduces exactly this hash.
# Source of truth: assignments/K1007-010/evidence/verification.md (and
# persistence-implementation-contract.md), both recording the full 64-hex
# sha256; a fresh preview reproduced it byte-identically. (The truncated
# 51-char form in K1007-010/database-acceptance-plan.md line 133 is a plan
# typo and is NOT the approved identity.)
EXPECTED_BATCH_HASH="bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a"

# ── K1007-012 authorized-decision replay pins (REQ-012-008) ────────────────
# The gated activation decisions and the review manifest they were derived
# from are retained, versioned inputs. The replay stage verifies their
# identities (fail closed on drift) before the gated activation runs, so a
# clean rebuild reproduces the EXACT authorized activation. Source of truth:
# assignments/K1007-012/activation-contract.md §1 and the decisions artifact
# itself (status APPROVED, assignment K1007-012).
DECISIONS_ARTIFACT="assignments/K1007-012/evidence/activation-decisions-v1.json"
DECISIONS_SHA256="07d8e14d4ffe46c2e12e958e74165e986870ad3bdf1a59721b6ae7d28a3b8566"
REVIEW_MANIFEST="assignments/K1007-012/evidence/review-manifest-v1.json"
REVIEW_MANIFEST_SHA256="46819d6ea3a6cfce019613e94556a9f7b247a0288afff2308e2ce940c65fcab6"
REVIEW_MANIFEST_STATE_HASH="433ba8d3453f92cc3c534c93fc77a4aa9686b816517f99580e21c1b87a42d6c9"
# batch_hash = sha256("k1007-activation-v1\n" + decisions bytes); the replay
# apply stage refuses unless the fresh run reproduces exactly this identity.
ACTIVATION_BATCH_HASH="401a041d3bb9d31b85a51379c4695f2acb411ac93bb6389df7c01886fa3a460d"
# Post-activation golden counts (activation-contract.md §7).
EXPECTED_ACTIVATED_ORBITS=211
EXPECTED_APPLIED_SOLUTIONS=211
EXPECTED_DEFERRED_DRAFTS=2
EXPECTED_ACTIVATION_LEDGER_ENTRIES=422

# ── K1007-013 moon-population pins (REQ-013-008) ────────────────────────────
# Approved moon batch identity from the K1007-013 Phase 1/2 verified
# pipeline. Source of truth: assignments/K1007-013/evidence/
# database-acceptance.md §2 (verify identity output) and §5 (committed
# apply). The moon-verify stage below must reproduce EXACTLY this identity
# (generator key, algorithm/policy versions, seed, config identity, batch
# hash, decision counts) from the freshly rebuilt database state, or the
# rebuild refuses to apply any moons.
EXPECTED_MOON_BATCH_HASH="a17bfaedfabb123e2e887652eac2bf8da17f8df40273cea2bc2e63a8c58a4a31"
EXPECTED_MOON_CONFIG_IDENTITY="bff014d0a1ebd4ddfec80a313e07a268cf63c8692573d9d2f1febf88899039a1"
EXPECTED_MOON_SEED="322947788855"
EXPECTED_MOON_GENERATOR_KEY="moon-populate"
EXPECTED_MOON_ALGORITHM_VERSION="0.1.0"
EXPECTED_MOON_POLICY_VERSION="k1007-moons-v1"
# Post-apply golden counts (database-acceptance.md §5/§7).
EXPECTED_MOON_PLANET_INPUTS=215
EXPECTED_MOON_BODIES=617
EXPECTED_MOON_ENTRIES=617
EXPECTED_MOON_OUTCOMES=215
EXPECTED_MOON_WARNINGS=1959
EXPECTED_TOTAL_ORBITS=828
EXPECTED_PLANET_ORBITS=211

# Migration pins: sha256 of file bytes for V001-V012. The real migration
# runner and the importer enforce the same mapping; these pins surface any
# drift before any connection is made.
MIGRATION_PINS=(
    "V001__foundation.sql 1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f"
    "V002__bodies_and_orbits_core.sql 94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62"
    "V003__provenance_and_clock.sql 3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d"
    "V004__orbit_solutions.sql ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed"
    # K1007-011 revised checksum (fk_oep_obs SET NULL -> RESTRICT; MariaDB
    # 11.8 error 1901 forbids CHECK on a SET NULL FK column). See
    # assignments/K1007-011/rebuild-contract.md §4 deviation note.
    "V005__orbit_element_provenance.sql 0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690"
    "V006__orbit_scientific_warnings.sql 0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a"
    "V007__catalog_eligibility.sql 3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980"
    "V008__orbit_apply_ledger.sql 3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6"
    "V009__moon_population.sql bcf1bda7b87b1a2bf701a158c12166a9d536e98910d4e27634b7bb1ebefe0110"
    "V010__universe_expansion.sql 9456e4da56f9be656991f1820af30749f9264d599de45eb81207fc36a7984a7c"
    "V011__synthetic_population.sql 910b07247e6603829f22bfc07f9462348602686955bbc06dd4e6c19a7df04f83"
    "V012__asteroid_fields.sql 89e461197325a0f36ad3269c502daa9a08bdca723660b218511e750970bffc7f"
)

# ── Stage 0: environment and target identity ───────────────────────────────
stage env "environment, credentials (names only), target identity"

[ -f ".local/database.env" ] || die ".local/database.env is missing"
set -a
# shellcheck disable=SC1091
. ./.local/database.env
set +a

[ "${KEPLER_DB_NAME:-}" = "$EXPECTED_DB_NAME" ] \
    || die "KEPLER_DB_NAME is '${KEPLER_DB_NAME:-<unset>}'; refusing to rebuild anything other than '${EXPECTED_DB_NAME}'"
[ "${KEPLER_DB_HOST:-}" = "$EXPECTED_DB_HOST" ] \
    || die "KEPLER_DB_HOST is '${KEPLER_DB_HOST:-<unset>}'; this script only rebuilds the LOCAL development database at ${EXPECTED_DB_HOST}"
[ -n "${KEPLER_DB_PORT:-}" ] && [ -n "${KEPLER_DB_USER:-}" ] \
    && [ -n "${KEPLER_DB_PASSWORD:-}" ] && [ -n "${KEPLER_DB_CA_FILE:-}" ] \
    || die "KEPLER_DB_PORT/USER/PASSWORD/CA_FILE must all be set"

BUILD_DIR="${KEPLER_REBUILD_BUILD_DIR:-build/release}"
SCHEMA_MIGRATE="${BUILD_DIR}/src/kepler1007-schema-migrate"
CATALOG_TOOL="${BUILD_DIR}/src/kepler1007-catalog"
ORBIT_APPLY="${BUILD_DIR}/src/kepler1007-orbit-apply"
ORBIT_ACTIVATE="${BUILD_DIR}/src/kepler1007-orbit-activate"
ORBIT_POSITIONS="${BUILD_DIR}/src/kepler1007-orbit-positions"
MOON_APPLY="${BUILD_DIR}/src/kepler1007-moon-apply"
UNIVERSE_EXPAND="${BUILD_DIR}/src/kepler1007-universe-expand"
SYNTHETIC_POPULATE="${BUILD_DIR}/src/kepler1007-synthetic-populate"
SYNTHETIC_MOONS="${BUILD_DIR}/src/kepler1007-synthetic-moons"
ASTEROIDS="${BUILD_DIR}/src/kepler1007-asteroids"
for tool in "$SCHEMA_MIGRATE" "$CATALOG_TOOL" "$ORBIT_APPLY" "$ORBIT_ACTIVATE" "$ORBIT_POSITIONS" "$MOON_APPLY" "$UNIVERSE_EXPAND" "$SYNTHETIC_POPULATE" "$SYNTHETIC_MOONS" "$ASTEROIDS"; do
    [ -x "$tool" ] || die "required tool not found or not executable: ${tool} (build it, or set KEPLER_REBUILD_BUILD_DIR)"
done
printf 'target database : %s @ %s:%s\n' "$EXPECTED_DB_NAME" "$KEPLER_DB_HOST" "$KEPLER_DB_PORT"
printf 'build dir       : %s\n' "$BUILD_DIR"
printf 'target systems  : %s (batch size %s)\n' "$TARGET_SYSTEM_COUNT" "$UNIVERSE_BATCH_SIZE"
printf 'population seed/policy: %s / %s\n' "$SYNTHETIC_POPULATION_SEED" "$SYNTHETIC_POPULATION_POLICY"
printf 'moon seed/policy      : %s / %s\n' "$SYNTHETIC_MOON_SEED" "$SYNTHETIC_MOON_POLICY"
printf 'asteroid seed/policy  : %s / %s\n' "$ASTEROID_SEED" "$ASTEROID_POLICY"

# DB client helper: authenticates via MYSQL_PWD (never in argv/output).
db_sql() {
    MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
        --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
        --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
        --batch --skip-column-names "$@"
}

# Verify the server is reachable and report ONLY non-secret identity info.
stage env "server reachability"
SERVER_IDENTITY="$(db_sql -e "SELECT CONCAT('server=', @@version, ' user=', CURRENT_USER());")" \
    || die "cannot connect to ${KEPLER_DB_HOST}:${KEPLER_DB_PORT} as ${KEPLER_DB_USER}"
printf '%s\n' "$SERVER_IDENTITY"

# ── Stage 1: source inputs (pinned snapshot, metadata, migrations) ─────────
stage inputs "pinned snapshot, metadata, migration checksums"

[ -f "$RETAINED_GZ" ] || die "retained snapshot artifact missing: ${RETAINED_GZ}"
RETAINED_HASH="$(sha256sum "$RETAINED_GZ" | awk '{print $1}')"
[ "$RETAINED_HASH" = "$RETAINED_GZ_SHA256" ] \
    || die "retained artifact hash drift: expected ${RETAINED_GZ_SHA256}, got ${RETAINED_HASH}"
printf 'retained artifact: %s (hash verified)\n' "$RETAINED_GZ"

# Restore the cache from the retained artifact if missing (automated
# recovery path; no NASA re-download while the pinned snapshot is valid).
if [ ! -f "$SNAPSHOT_CSV" ] || [ ! -f "$SNAPSHOT_META" ]; then
    printf 'cache incomplete — restoring from retained artifact (no network)\n'
    mkdir -p "$CACHE_DIR"
    gunzip -c "$RETAINED_GZ" > "$SNAPSHOT_CSV" \
        || die "failed to decompress ${RETAINED_GZ}"
    [ -f "$RETAINED_META" ] || die "retained metadata missing: ${RETAINED_META}"
    cp "$RETAINED_META" "$SNAPSHOT_META"
fi

CSV_HASH="$(sha256sum "$SNAPSHOT_CSV" | awk '{print $1}')"
[ "$CSV_HASH" = "$SNAPSHOT_SHA256" ] \
    || die "snapshot hash drift: expected ${SNAPSHOT_SHA256}, got ${CSV_HASH}"
CSV_BYTES="$(stat -c %s "$SNAPSHOT_CSV")"
[ "$CSV_BYTES" = "$SNAPSHOT_BYTES" ] \
    || die "snapshot size drift: expected ${SNAPSHOT_BYTES}, got ${CSV_BYTES}"
grep -q "^sha256=${SNAPSHOT_SHA256}$" "$SNAPSHOT_META" \
    || die "cache metadata sha256 does not match the pinned snapshot"
grep -q "^byte_count=${SNAPSHOT_BYTES}$" "$SNAPSHOT_META" \
    || die "cache metadata byte_count does not match the pinned snapshot"
grep -q "^retrieved_utc=${CATALOG_VERSION}$" "$SNAPSHOT_META" \
    || die "cache metadata retrieved_utc drift (expected ${CATALOG_VERSION})"
printf 'snapshot        : %s (%s bytes, sha256 verified)\n' "$SNAPSHOT_CSV" "$CSV_BYTES"

for pin in "${MIGRATION_PINS[@]}"; do
    name="${pin%% *}"; want="${pin##* }"
    path="migrations/${name}"
    [ -f "$path" ] || die "migration file missing: ${path}"
    got="$(sha256sum "$path" | awk '{print $1}')"
    [ "$got" = "$want" ] \
        || die "migration checksum drift: ${name} expected ${want}, got ${got}"
done
printf 'migrations      : 12 files (V001-V012), all checksums match pins\n'

# K1007-012 authorized-decision inputs: the decisions artifact and the review
# manifest it was derived from. Fail closed on any hash drift before any
# connection is made (the replay apply stage re-verifies via the tool gate).
[ -f "$DECISIONS_ARTIFACT" ] || die "K1007-012 decisions artifact missing: ${DECISIONS_ARTIFACT}"
[ -f "$REVIEW_MANIFEST" ] || die "K1007-012 review manifest missing: ${REVIEW_MANIFEST}"
DECISIONS_HASH="$(sha256sum "$DECISIONS_ARTIFACT" | awk '{print $1}')"
[ "$DECISIONS_HASH" = "$DECISIONS_SHA256" ] \
    || die "decisions artifact hash drift: expected ${DECISIONS_SHA256}, got ${DECISIONS_HASH}"
MANIFEST_HASH_FILE="$(sha256sum "$REVIEW_MANIFEST" | awk '{print $1}')"
[ "$MANIFEST_HASH_FILE" = "$REVIEW_MANIFEST_SHA256" ] \
    || die "review manifest hash drift: expected ${REVIEW_MANIFEST_SHA256}, got ${MANIFEST_HASH_FILE}"
printf 'decisions       : %s (sha256 verified)\n' "$DECISIONS_ARTIFACT"
printf 'review manifest : %s (sha256 verified)\n' "$REVIEW_MANIFEST"

# ── Stage 2: drop + recreate ONLY kepler1007 ───────────────────────────────
stage drop-create "drop and recreate ${EXPECTED_DB_NAME} (only this database)"

# The SQL below is fixed text naming exactly one database; the target
# identity was verified in stage env. No other schema can be affected.
db_sql -e "DROP DATABASE IF EXISTS \`${EXPECTED_DB_NAME}\`;
           CREATE DATABASE \`${EXPECTED_DB_NAME}\` CHARACTER SET utf8mb4;" \
    || die "DROP/CREATE DATABASE failed"
RECREATED="$(db_sql -e "SELECT COUNT(*) FROM information_schema.schemata WHERE schema_name = '${EXPECTED_DB_NAME}';")"
[ "$RECREATED" = "1" ] || die "database ${EXPECTED_DB_NAME} does not exist after recreation"
printf 'database %s dropped and recreated (utf8mb4)\n' "$EXPECTED_DB_NAME"

# ── Stage 3: migrations V001-V012 via the real runner ─────────────────────
stage migrate "apply migrations V001-V012 (real runner, checksum-verified)"

"$SCHEMA_MIGRATE" migrations || die "schema migration failed"

MIG_COUNT="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM schema_migrations;")"
[ "$MIG_COUNT" = "12" ] || die "expected 12 schema_migrations rows, got ${MIG_COUNT}"
MIG_HISTORY="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT CONCAT(version, ':', checksum_hex) FROM schema_migrations ORDER BY version;")"
version=1
while IFS= read -r line; do
    want="${MIGRATION_PINS[$((version - 1))]##* }"
    got="${line#*:}"
    [ "${line%%:*}" = "$version" ] || die "migration history version mismatch at ${line}"
    [ "$got" = "$want" ] || die "migration history checksum mismatch for V${version}: expected ${want}, got ${got}"
    version=$((version + 1))
done <<< "$MIG_HISTORY"
printf 'schema_migrations: 12 rows, versions 1-12, all checksums match pins\n'

# ── Stage 4: catalog import from the pinned LOCAL snapshot ─────────────────
stage import "initialize NASA catalog from the pinned local snapshot"

"$CATALOG_TOOL" import --import || die "catalog import failed"

# ── Stage 5: gated orbital draft persistence ───────────────────────────────
stage preview "offline preview (no database access)"

PREVIEW_OUTPUT="$("$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" \
    --metadata "$ORBIT_METADATA")" || die "orbit-apply preview failed"
printf '%s\n' "$PREVIEW_OUTPUT"

BATCH_HASH="$(printf '%s\n' "$PREVIEW_OUTPUT" | sed -n 's/^batch_hash: //p')"
MANIFEST_HASH="$(printf '%s\n' "$PREVIEW_OUTPUT" | sed -n 's/^manifest_hash: //p')"
[ -n "$BATCH_HASH" ] && [ -n "$MANIFEST_HASH" ] \
    || die "preview did not report batch/manifest hashes"
[ "$BATCH_HASH" = "$EXPECTED_BATCH_HASH" ] \
    || die "batch identity drift: preview produced ${BATCH_HASH}, approved batch is ${EXPECTED_BATCH_HASH}; refusing to apply"
printf 'batch identity  : %s (matches approved batch)\n' "$BATCH_HASH"
printf 'manifest hash   : %s\n' "$MANIFEST_HASH"

stage apply "transactional apply (gated, real SDK connection)"

APPLY_OUTPUT="$("$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" \
    --metadata "$ORBIT_METADATA" --apply --approved-batch "$BATCH_HASH")" \
    || die "orbit-apply failed (exit nonzero; see diagnostic above)"
printf '%s\n' "$APPLY_OUTPUT"
printf '%s\n' "$APPLY_OUTPUT" | grep -q "batch committed" \
    || die "apply did not report a committed batch"

# ── Stage 6: golden verification ───────────────────────────────────────────
stage verify "golden counts, source identity, committed state"

# Hard checks: any mismatch fails the rebuild.
HARD_CHECKS=(
    "schema_migrations:12:SELECT COUNT(*) FROM schema_migrations"
    "catalog_sources:1:SELECT COUNT(*) FROM catalog_sources"
    "systems:101:SELECT COUNT(*) FROM systems"
    "celestial_bodies:316:SELECT COUNT(*) FROM celestial_bodies"
    "stars:101:SELECT COUNT(*) FROM celestial_bodies WHERE type_key = 'star'"
    "planets:215:SELECT COUNT(*) FROM celestial_bodies WHERE type_key = 'planet'"
    "catalog_observations:7679:SELECT COUNT(*) FROM catalog_observations"
    "body_provenance:316:SELECT COUNT(*) FROM body_provenance"
    "system_catalog_ids:101:SELECT COUNT(*) FROM system_catalog_ids"
    "catalog_eligibility:101:SELECT COUNT(*) FROM catalog_eligibility"
    "eligible_systems:99:SELECT COUNT(*) FROM catalog_eligibility WHERE decision = 'eligible'"
    "excluded_systems:2:SELECT COUNT(*) FROM catalog_eligibility WHERE decision = 'excluded'"
    "generation_runs:1:SELECT COUNT(*) FROM generation_runs"
    "orbit_apply_batches:1:SELECT COUNT(*) FROM orbit_apply_batches"
    "committed_batches:1:SELECT COUNT(*) FROM orbit_apply_batches WHERE state = 'committed'"
    "orbit_apply_entries:2040:SELECT COUNT(*) FROM orbit_apply_entries"
    "orbit_solutions:213:SELECT COUNT(*) FROM orbit_solutions"
    "draft_solutions:213:SELECT COUNT(*) FROM orbit_solutions WHERE lifecycle_status = 'draft'"
    "orbits:0:SELECT COUNT(*) FROM orbits"
    "asteroid_field_properties:0:SELECT COUNT(*) FROM asteroid_field_properties"
)
for check in "${HARD_CHECKS[@]}"; do
    label="${check%%:*}"
    rest="${check#*:}"
    want="${rest%%:*}"
    sql="${rest#*:}"
    got="$(db_sql "$EXPECTED_DB_NAME" -e "$sql")"
    [ "$got" = "$want" ] \
        || die "verification mismatch: ${label} expected ${want}, got ${got}"
    printf '  %-26s %s\n' "$label" "$got"
done

# Source identity (fail closed on drift). catalog_sources carries
# source_key + catalog_version (the unique release key); the ingest_batch
# identifier lives on catalog_observations (V003), not on catalog_sources.
SOURCE_ID="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT CONCAT(source_key, '|', catalog_version) FROM catalog_sources LIMIT 1;")"
[ "$SOURCE_ID" = "${SOURCE_KEY}|${CATALOG_VERSION}" ] \
    || die "catalog source identity drift: got '${SOURCE_ID}'"
printf '  %-26s %s\n' "catalog_source" "$SOURCE_ID"

INGEST_DISTINCT="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT COUNT(DISTINCT ingest_batch) FROM catalog_observations;")"
[ "$INGEST_DISTINCT" = "1" ] \
    || die "expected exactly 1 distinct ingest_batch across observations, got ${INGEST_DISTINCT}"
INGEST_VALUE="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT ingest_batch FROM catalog_observations LIMIT 1;")"
[ "$INGEST_VALUE" = "k1007-004-${CATALOG_VERSION}" ] \
    || die "ingest_batch drift: got '${INGEST_VALUE}'"
printf '  %-26s %s\n' "ingest_batch" "$INGEST_VALUE"

# Observed counts (recorded, not forced — REQ-011-004). The K1007-010
# offline expectations were 1704 provenance rows / 22 warnings; any drift
# is reported for owner review but does not fail the rebuild.
PROV_COUNT="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM orbit_element_provenance;")"
WARN_COUNT="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM orbit_scientific_warnings;")"
printf '  %-26s %s (K1007-010 offline expectation: 1704)\n' "provenance_rows" "$PROV_COUNT"
printf '  %-26s %s (K1007-010 offline expectation: 22)\n' "warnings" "$WARN_COUNT"

# ── Stage 7: K1007-012 authorized-decision replay — offline preview ────────
# Replays the owner-authorized activation decisions (REQ-012-008). The
# preview re-derives every identity from the retained inputs and must
# reproduce the pinned decisions/manifest/state-hash/batch identities and the
# 213/211/2/0 decision counts before any write is authorized.
stage replay-preview "K1007-012 decision replay: offline preview (no writes)"

ACTIVATE_PREVIEW="$("$ORBIT_ACTIVATE" --decisions "$DECISIONS_ARTIFACT" \
    --review-manifest "$REVIEW_MANIFEST")" \
    || die "activation preview failed (exit nonzero; see diagnostic above)"
printf '%s\n' "$ACTIVATE_PREVIEW"

PREVIEW_DECISIONS_HASH="$(printf '%s\n' "$ACTIVATE_PREVIEW" | sed -n 's/^decisions sha256 (manifest_hash): //p')"
[ "$PREVIEW_DECISIONS_HASH" = "$DECISIONS_SHA256" ] \
    || die "replay preview decisions hash drift: expected ${DECISIONS_SHA256}, got ${PREVIEW_DECISIONS_HASH}"
PREVIEW_MANIFEST_HASH="$(printf '%s\n' "$ACTIVATE_PREVIEW" | sed -n 's/^review manifest sha256: \([0-9a-f]*\).*/\1/p')"
[ "$PREVIEW_MANIFEST_HASH" = "$REVIEW_MANIFEST_SHA256" ] \
    || die "replay preview manifest hash drift: expected ${REVIEW_MANIFEST_SHA256}, got ${PREVIEW_MANIFEST_HASH}"
PREVIEW_STATE_HASH="$(printf '%s\n' "$ACTIVATE_PREVIEW" | sed -n 's/^review manifest state_hash recomputed: //p')"
[ "$PREVIEW_STATE_HASH" = "$REVIEW_MANIFEST_STATE_HASH" ] \
    || die "replay preview state_hash drift: expected ${REVIEW_MANIFEST_STATE_HASH}, got ${PREVIEW_STATE_HASH}"
PREVIEW_BATCH_HASH="$(printf '%s\n' "$ACTIVATE_PREVIEW" | sed -n 's/^batch_hash (apply identity): //p')"
[ "$PREVIEW_BATCH_HASH" = "$ACTIVATION_BATCH_HASH" ] \
    || die "replay preview batch identity drift: expected ${ACTIVATION_BATCH_HASH}, got ${PREVIEW_BATCH_HASH}"
printf '%s\n' "$ACTIVATE_PREVIEW" | grep -q "candidates: 213 (approve: 211, defer: 2, reject: 0)" \
    || die "replay preview decision counts drift: expected 213/211/2/0"
printf 'replay identities: decisions/manifest/state_hash/batch + counts 213/211/2/0 verified\n'

# ── Stage 8: K1007-012 decision replay — gated transactional activation ────
# The ONLY write path. The tool re-verifies the full gate (explicit flag +
# approved decisions identity + manifest match + DB identity) before any
# connection use, then runs ONE transaction. Deferred candidates receive no
# writes (their blocker lives in the decisions artifact).
stage replay-apply "K1007-012 decision replay: gated transactional activation"

ACTIVATE_OUTPUT="$("$ORBIT_ACTIVATE" --decisions "$DECISIONS_ARTIFACT" \
    --review-manifest "$REVIEW_MANIFEST" \
    --apply --approved-decisions "$DECISIONS_SHA256")" \
    || die "activation apply failed (exit nonzero; see diagnostic above)"
printf '%s\n' "$ACTIVATE_OUTPUT"

printf '%s\n' "$ACTIVATE_OUTPUT" | grep -q "activation status: committed" \
    || die "activation did not report a committed status"
ACTUAL_BATCH_HASH="$(printf '%s\n' "$ACTIVATE_OUTPUT" | sed -n 's/^batch_hash: //p')"
[ "$ACTUAL_BATCH_HASH" = "$ACTIVATION_BATCH_HASH" ] \
    || die "activation batch identity drift: expected ${ACTIVATION_BATCH_HASH}, got ${ACTUAL_BATCH_HASH}"
printf '%s\n' "$ACTIVATE_OUTPUT" | grep -q "orbits activated: ${EXPECTED_ACTIVATED_ORBITS}" \
    || die "activation did not report ${EXPECTED_ACTIVATED_ORBITS} activated orbits"
printf '%s\n' "$ACTIVATE_OUTPUT" | grep -q "deferred (no DB change): ${EXPECTED_DEFERRED_DRAFTS}" \
    || die "activation did not report ${EXPECTED_DEFERRED_DRAFTS} deferred candidates"
printf '%s\n' "$ACTIVATE_OUTPUT" | grep -q "ledger entries written: ${EXPECTED_ACTIVATION_LEDGER_ENTRIES}" \
    || die "activation did not report ${EXPECTED_ACTIVATION_LEDGER_ENTRIES} ledger entries"

# ── Stage 9: K1007-012 post-activation golden verification ─────────────────
# Hard checks on the activated state (activation-contract.md §7). Any
# mismatch fails the rebuild. The K1007-011 stage-6 checks above already
# verified the pre-activation state (orbits:0, draft:213); these verify the
# post-replay state.
stage verify-activated "post-activation golden counts, binding, batch identity"

ACTIVATED_CHECKS=(
    "orbits:${EXPECTED_ACTIVATED_ORBITS}:SELECT COUNT(*) FROM orbits"
    "applied_solutions:${EXPECTED_APPLIED_SOLUTIONS}:SELECT COUNT(*) FROM orbit_solutions WHERE lifecycle_status = 'applied'"
    "applied_with_body:${EXPECTED_APPLIED_SOLUTIONS}:SELECT COUNT(*) FROM orbit_solutions WHERE lifecycle_status = 'applied' AND applied_body_id IS NOT NULL"
    "deferred_drafts:${EXPECTED_DEFERRED_DRAFTS}:SELECT COUNT(*) FROM orbit_solutions WHERE lifecycle_status = 'draft'"
    "draft_solutions_total:213:SELECT COUNT(*) FROM orbit_solutions"
    "activation_batches:1:SELECT COUNT(*) FROM orbit_apply_batches WHERE batch_hash = '${ACTIVATION_BATCH_HASH}'"
    "activation_batch_committed:1:SELECT COUNT(*) FROM orbit_apply_batches WHERE batch_hash = '${ACTIVATION_BATCH_HASH}' AND state = 'committed'"
    "activation_ledger_entries:${EXPECTED_ACTIVATION_LEDGER_ENTRIES}:SELECT COUNT(*) FROM orbit_apply_entries e JOIN orbit_apply_batches b ON e.batch_id = b.batch_id WHERE b.batch_hash = '${ACTIVATION_BATCH_HASH}'"
    "orbits_bitmatch_solution:0:SELECT COUNT(*) FROM orbits o JOIN orbit_solutions s ON s.applied_body_id = o.body_id WHERE o.semi_major_axis_m <> s.semi_major_axis_m OR o.eccentricity <> s.eccentricity OR o.inclination_deg <> s.inclination_deg OR o.lon_asc_node_deg <> s.lon_asc_node_deg OR o.arg_periapsis_deg <> s.arg_periapsis_deg OR o.mean_anomaly_at_epoch_deg <> s.mean_anomaly_at_epoch_deg OR o.epoch_game_us <> s.epoch_game_us OR o.mu_m3_s2 <> s.mu_m3_s2 OR o.mu_source <> s.mu_source"
    "orbits_without_solution:0:SELECT COUNT(*) FROM orbits o LEFT JOIN orbit_solutions s ON s.applied_body_id = o.body_id WHERE s.solution_id IS NULL"
    "self_orbits:0:SELECT COUNT(*) FROM orbits WHERE body_id = parent_body_id"
    "non_star_parents:0:SELECT COUNT(*) FROM orbits o JOIN celestial_bodies p ON o.parent_body_id = p.body_id WHERE p.type_key <> 'star'"
)
for check in "${ACTIVATED_CHECKS[@]}"; do
    label="${check%%:*}"
    rest="${check#*:}"
    want="${rest%%:*}"
    sql="${rest#*:}"
    got="$(db_sql "$EXPECTED_DB_NAME" -e "$sql")"
    [ "$got" = "$want" ] \
        || die "post-activation verification mismatch: ${label} expected ${want}, got ${got}"
    printf '  %-26s %s\n' "$label" "$got"
done

# The two deferred candidates must remain draft with NO orbit row (their
# blocker is recorded in the decisions artifact; no body/parent invention).
DEFERRED_KEYS="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT subject_key FROM orbit_solutions WHERE lifecycle_status = 'draft' ORDER BY subject_key;")"
[ "$DEFERRED_KEYS" = "2MASS J01033563-5515561 AB b
BEBOP-4 AB b" ] \
    || die "deferred draft set drift: expected the 2 BIND-CIRCUMBINARY-INCOMPLETE candidates, got '${DEFERRED_KEYS}'"
DEFERRED_ORBITS="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT COUNT(*) FROM orbits o JOIN celestial_bodies cb ON o.body_id = cb.body_id WHERE cb.local_designation IN ('BEBOP-4 AB b', '2MASS J01033563-5515561 AB b');")"
[ "$DEFERRED_ORBITS" = "0" ] \
    || die "a deferred candidate has an orbit row (expected none)"
printf '  %-26s %s\n' "deferred_no_orbit" "$DEFERRED_ORBITS"

# NASA-immutability: the three write-immutable tables must be byte-identical
# to their pre-activation content. The generation batch already committed
# them; the activation path is write-immutable to them by statement
# whitelist. We re-assert their row counts here as a guard (the full
# before/after hash comparison lives in the activation evidence).
IMMUT_CHECKS=(
    "catalog_observations:7679:SELECT COUNT(*) FROM catalog_observations"
    "orbit_element_provenance:1704:SELECT COUNT(*) FROM orbit_element_provenance"
    "orbit_scientific_warnings:22:SELECT COUNT(*) FROM orbit_scientific_warnings"
)
for check in "${IMMUT_CHECKS[@]}"; do
    label="${check%%:*}"
    rest="${check#*:}"
    want="${rest%%:*}"
    sql="${rest#*:}"
    got="$(db_sql "$EXPECTED_DB_NAME" -e "$sql")"
    [ "$got" = "$want" ] \
        || die "NASA-immutability count drift: ${label} expected ${want}, got ${got}"
    printf '  %-26s %s\n' "$label" "$got"
done

# ── Stage 10: K1007-013 moon population — read-only verify ─────────────────
# REQ-013-008: the moon generation/apply is part of the one-command
# reconstruction. The tool's default mode connects read-only, re-derives the
# run identity from the CURRENT database state (the 211 activated planet
# orbits + pinned V001-seeded constants) and must reproduce the approved
# generator identity, batch hash and decision counts EXACTLY. Any drift in
# snapshot-derived state, seed, policy, config or schema fails the rebuild
# here, before any moon write is authorized.
stage moon-verify "K1007-013 moon population: read-only verify (no writes)"

MOON_VERIFY="$("$MOON_APPLY")" \
    || die "moon verify failed (exit nonzero; see diagnostic above)"
printf '%s\n' "$MOON_VERIFY"

# Exact full-line identity gates (fail closed on any drift).
moon_expect_line() {
    printf '%s\n' "$MOON_VERIFY" | grep -qxF "$1" \
        || die "moon verify drift: expected exact line '${1}'"
}
moon_expect_line "  generator_key=${EXPECTED_MOON_GENERATOR_KEY} algorithm_version=${EXPECTED_MOON_ALGORITHM_VERSION} policy_version=${EXPECTED_MOON_POLICY_VERSION}"
moon_expect_line "  seed=${EXPECTED_MOON_SEED} config_identity=${EXPECTED_MOON_CONFIG_IDENTITY}"
moon_expect_line "  planets=${EXPECTED_MOON_PLANET_INPUTS} outcomes=${EXPECTED_MOON_OUTCOMES}"
moon_expect_line "  decisions: moons_generated=144 zero_moons=43 skipped=28"
moon_expect_line "    skip no_stable_slot: 24"
moon_expect_line "    skip parent_not_activated: 4"
moon_expect_line "  total_moons=${EXPECTED_MOON_BODIES}"
moon_expect_line "  database baseline: moon bodies=0 entries=0 outcomes=0"
moon_expect_line "  batch_hash=${EXPECTED_MOON_BATCH_HASH}"
moon_expect_line "verify complete; NO WRITES performed"
printf 'moon identity   : seed/config/policy/batch/decisions verified (read-only)\n'

# ── Stage 11: K1007-013 moon population — gated transactional apply ────────
# The ONLY moon write path. The tool re-verifies the full gate (explicit
# flag + approved batch identity + DB identity + V009 + pinned constants)
# inside the engine BEFORE any statement, runs ONE INSERT-only transaction,
# and rolls back to zero partial state on any failure. On a freshly rebuilt
# database every moon is new: zero idempotent skips are expected.
stage moon-apply "K1007-013 moon population: gated transactional apply"

MOON_APPLY_OUTPUT="$("$MOON_APPLY" --apply --approved-batch "$EXPECTED_MOON_BATCH_HASH")" \
    || die "moon apply failed (exit nonzero; see diagnostic above)"
printf '%s\n' "$MOON_APPLY_OUTPUT"

printf '%s\n' "$MOON_APPLY_OUTPUT" | grep -q "apply status: committed" \
    || die "moon apply did not report a committed status"
printf '%s\n' "$MOON_APPLY_OUTPUT" \
    | grep -qxF "  bodies written=${EXPECTED_MOON_BODIES} orbits=${EXPECTED_MOON_BODIES} provenance=${EXPECTED_MOON_BODIES}" \
    || die "moon apply bodies/orbits/provenance count drift"
printf '%s\n' "$MOON_APPLY_OUTPUT" \
    | grep -qxF "  entries written=${EXPECTED_MOON_ENTRIES} outcomes written=${EXPECTED_MOON_OUTCOMES} warnings written=${EXPECTED_MOON_WARNINGS}" \
    || die "moon apply entries/outcomes/warnings count drift"
printf '%s\n' "$MOON_APPLY_OUTPUT" \
    | grep -qxF "  idempotent skips: moons=0 outcomes=0" \
    || die "moon apply on a freshly rebuilt database must write everything (unexpected idempotent skips)"
printf '%s\n' "$MOON_APPLY_OUTPUT" | grep -q "batch committed to '${EXPECTED_DB_NAME}'" \
    || die "moon apply did not report a committed batch"

# ── Stage 12: K1007-013 post-moon golden verification ──────────────────────
# Hard checks on the completed K1007-013 state (database-acceptance.md
# §5/§7). Any mismatch fails the rebuild. These also PROVE the no-implicit-
# change requirement: the 211 planet orbits still bit-match their applied
# solutions, the deferred candidates remain orbitless, and the NASA
# source tables are unchanged after the moon write surface ran.
stage verify-moons "post-moon golden counts, run identity, preservation"

MOON_STATE_CHECKS=(
    "orbits_total:${EXPECTED_TOTAL_ORBITS}:SELECT COUNT(*) FROM orbits"
    "planet_orbits:${EXPECTED_PLANET_ORBITS}:SELECT COUNT(*) FROM orbits o JOIN celestial_bodies b ON b.body_id = o.body_id WHERE b.type_key = 'planet'"
    "moon_orbits:${EXPECTED_MOON_BODIES}:SELECT COUNT(*) FROM orbits o JOIN celestial_bodies b ON b.body_id = o.body_id WHERE b.type_key = 'moon'"
    "moon_bodies:${EXPECTED_MOON_BODIES}:SELECT COUNT(*) FROM celestial_bodies WHERE type_key = 'moon'"
    "moon_entries:${EXPECTED_MOON_ENTRIES}:SELECT COUNT(*) FROM moon_population_entries"
    "moon_outcomes:${EXPECTED_MOON_OUTCOMES}:SELECT COUNT(*) FROM moon_population_outcomes"
    "moon_warnings:${EXPECTED_MOON_WARNINGS}:SELECT COUNT(*) FROM moon_population_warnings"
    "outcomes_generated:144:SELECT COUNT(*) FROM moon_population_outcomes WHERE decision = 'moons_generated'"
    "outcomes_zero_moons:43:SELECT COUNT(*) FROM moon_population_outcomes WHERE decision = 'zero_moons'"
    "outcomes_skipped:28:SELECT COUNT(*) FROM moon_population_outcomes WHERE decision = 'skipped'"
    "moon_run_rows:1:SELECT COUNT(*) FROM generation_runs WHERE generator_key = '${EXPECTED_MOON_GENERATOR_KEY}'"
    "moon_run_seed:${EXPECTED_MOON_SEED}:SELECT seed FROM generation_runs WHERE generator_key = '${EXPECTED_MOON_GENERATOR_KEY}'"
    "moon_run_status:completed:SELECT status FROM generation_runs WHERE generator_key = '${EXPECTED_MOON_GENERATOR_KEY}'"
    "entries_config_drift:0:SELECT COUNT(*) FROM moon_population_entries WHERE config_identity <> '${EXPECTED_MOON_CONFIG_IDENTITY}'"
    "entries_policy_drift:0:SELECT COUNT(*) FROM moon_population_entries WHERE policy_version <> '${EXPECTED_MOON_POLICY_VERSION}'"
    "moon_bodies_without_entry:0:SELECT COUNT(*) FROM celestial_bodies b LEFT JOIN moon_population_entries e ON e.body_id = b.body_id WHERE b.type_key = 'moon' AND e.entry_id IS NULL"
    "moon_bodies_without_orbit:0:SELECT COUNT(*) FROM celestial_bodies b LEFT JOIN orbits o ON o.body_id = b.body_id WHERE b.type_key = 'moon' AND o.body_id IS NULL"
    "moon_parents_not_planets:0:SELECT COUNT(*) FROM orbits o JOIN celestial_bodies c ON o.body_id = c.body_id JOIN celestial_bodies p ON p.body_id = o.parent_body_id WHERE c.type_key = 'moon' AND p.type_key <> 'planet'"
    "planet_orbits_bitmatch:0:SELECT COUNT(*) FROM orbits o JOIN orbit_solutions s ON s.applied_body_id = o.body_id WHERE o.semi_major_axis_m <> s.semi_major_axis_m OR o.eccentricity <> s.eccentricity OR o.inclination_deg <> s.inclination_deg OR o.lon_asc_node_deg <> s.lon_asc_node_deg OR o.arg_periapsis_deg <> s.arg_periapsis_deg OR o.mean_anomaly_at_epoch_deg <> s.mean_anomaly_at_epoch_deg OR o.epoch_game_us <> s.epoch_game_us OR o.mu_m3_s2 <> s.mu_m3_s2 OR o.mu_source <> s.mu_source"
    "deferred_candidates_orbits:0:SELECT COUNT(*) FROM orbits o JOIN celestial_bodies cb ON o.body_id = cb.body_id WHERE cb.local_designation IN ('BEBOP-4 AB b', '2MASS J01033563-5515561 AB b')"
    "catalog_observations:7679:SELECT COUNT(*) FROM catalog_observations"
    "orbit_element_provenance:1704:SELECT COUNT(*) FROM orbit_element_provenance"
    "orbit_scientific_warnings:22:SELECT COUNT(*) FROM orbit_scientific_warnings"
    "schema_migrations:12:SELECT COUNT(*) FROM schema_migrations"
)
for check in "${MOON_STATE_CHECKS[@]}"; do
    label="${check%%:*}"
    rest="${check#*:}"
    want="${rest%%:*}"
    sql="${rest#*:}"
    got="$(db_sql "$EXPECTED_DB_NAME" -e "$sql")"
    [ "$got" = "$want" ] \
        || die "post-moon verification mismatch: ${label} expected ${want}, got ${got}"
    printf '  %-26s %s\n' "$label" "$got"
done

# ── K1007-014A configured universe expansion ──────────────────────────────
# The observed 101-system baseline, activated planetary orbits, and moons are
# fully rebuilt and verified first. Expansion then appends only synthetic
# system/star rows in bounded, resumable transactions; target count and batch
# size never participate in per-system canonical identity.
if [ "$TARGET_SYSTEM_COUNT" -gt 101 ]; then
    stage universe-expand "expand to configured total ${TARGET_SYSTEM_COUNT} systems"
    EXPAND_OUTPUT="$("$UNIVERSE_EXPAND" \
        --target-system-count="$TARGET_SYSTEM_COUNT" \
        --batch-size="$UNIVERSE_BATCH_SIZE" --apply)" \
        || die "universe expansion failed"
    printf '%s\n' "$EXPAND_OUTPUT"
    printf '%s\n' "$EXPAND_OUTPUT" | grep -q "final_count=${TARGET_SYSTEM_COUNT}" \
        || die "universe expansion did not report the configured final count"
    SYNTHETIC_EXPECTED=$((TARGET_SYSTEM_COUNT - 101))
    [ "$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM systems;")" = "$TARGET_SYSTEM_COUNT" ] \
        || die "expanded systems count mismatch"
    [ "$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM universe_system_generation;")" = "$SYNTHETIC_EXPECTED" ] \
        || die "synthetic system ledger count mismatch"
    [ "$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM orbits;")" = "$EXPECTED_TOTAL_ORBITS" ] \
        || die "expansion changed the preserved orbit count"
else
    stage universe-expand "configured total is the 101-system development fixture; no synthetic rows"
    printf 'target_system_count=101 systems_written=0\n'
fi

# ── K1007-014B synthetic planetary completion ──────────────────────────────
# Each command invocation previews exactly one deterministic chunk. The same
# freshly computed batch hash is supplied to the explicit apply invocation;
# every chunk has an independent transaction and durable checkpoint.
if [ "$TARGET_SYSTEM_COUNT" -gt 101 ]; then
    stage synthetic-populate "complete V2 stellar/planetary content through ${TARGET_SYSTEM_COUNT}"
    while :; do
        POPULATION_PREVIEW="$("$SYNTHETIC_POPULATE" \
            --target-system-count="$TARGET_SYSTEM_COUNT" \
            --batch-size="$UNIVERSE_BATCH_SIZE" \
            --seed="$SYNTHETIC_POPULATION_SEED" \
            --policy-version="$SYNTHETIC_POPULATION_POLICY")" \
            || die "synthetic population preview failed"
        printf '%s\n' "$POPULATION_PREVIEW"
        if printf '%s\n' "$POPULATION_PREVIEW" | grep -q '^status=complete '; then
            break
        fi
        POPULATION_HASH="$(printf '%s\n' "$POPULATION_PREVIEW" \
            | sed -n 's/.*batch_hash=\([0-9a-f]\{64\}\).*/\1/p')"
        [ "${#POPULATION_HASH}" -eq 64 ] \
            || die "synthetic population preview did not emit a batch hash"
        POPULATION_APPLY_OUTPUT="$("$SYNTHETIC_POPULATE" \
            --target-system-count="$TARGET_SYSTEM_COUNT" \
            --batch-size="$UNIVERSE_BATCH_SIZE" \
            --seed="$SYNTHETIC_POPULATION_SEED" \
            --policy-version="$SYNTHETIC_POPULATION_POLICY" \
            --apply --approved-batch="$POPULATION_HASH")" \
            || die "synthetic population apply failed"
        printf '%s\n' "$POPULATION_APPLY_OUTPUT"
        printf '%s\n' "$POPULATION_APPLY_OUTPUT" \
            | grep -q '^status=committed ' \
            || die "synthetic population batch did not commit"
    done

    stage synthetic-moons "complete generated moons through ${TARGET_SYSTEM_COUNT}"
    while :; do
        MOON_PREVIEW="$("$SYNTHETIC_MOONS" \
            --target-system-count="$TARGET_SYSTEM_COUNT" \
            --batch-size="$UNIVERSE_BATCH_SIZE" \
            --seed="$SYNTHETIC_MOON_SEED" \
            --policy-version="$SYNTHETIC_MOON_POLICY")" \
            || die "synthetic moon preview failed"
        printf '%s\n' "$MOON_PREVIEW"
        if printf '%s\n' "$MOON_PREVIEW" | grep -q '^status=complete '; then
            break
        fi
        MOON_HASH="$(printf '%s\n' "$MOON_PREVIEW" \
            | sed -n 's/.*batch_hash=\([0-9a-f]\{64\}\).*/\1/p')"
        [ "${#MOON_HASH}" -eq 64 ] \
            || die "synthetic moon preview did not emit a batch hash"
        MOON_APPLY_OUTPUT="$("$SYNTHETIC_MOONS" \
            --target-system-count="$TARGET_SYSTEM_COUNT" \
            --batch-size="$UNIVERSE_BATCH_SIZE" \
            --seed="$SYNTHETIC_MOON_SEED" \
            --policy-version="$SYNTHETIC_MOON_POLICY" \
            --apply --approved-batch="$MOON_HASH")" \
            || die "synthetic moon apply failed"
        printf '%s\n' "$MOON_APPLY_OUTPUT"
        printf '%s\n' "$MOON_APPLY_OUTPUT" \
            | grep -q '^status=committed ' \
            || die "synthetic moon batch did not commit"
    done
else
    stage synthetic-populate "no synthetic systems configured; V2 stages have no eligible rows"
fi

SYNTHETIC_SYSTEMS_EXPECTED=$((TARGET_SYSTEM_COUNT - 101))
V2_SYSTEMS="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT COUNT(*) FROM synthetic_system_populations;")"
[ "$V2_SYSTEMS" = "$SYNTHETIC_SYSTEMS_EXPECTED" ] \
    || die "V2 population system count mismatch: expected ${SYNTHETIC_SYSTEMS_EXPECTED}, got ${V2_SYSTEMS}"
if [ "$SYNTHETIC_SYSTEMS_EXPECTED" -gt 0 ]; then
    V2_COMPLETE="$(db_sql "$EXPECTED_DB_NAME" -e \
        "SELECT COUNT(*) FROM synthetic_population_runs WHERE status = 'completed' AND completed_through = ${TARGET_SYSTEM_COUNT};")"
    [ "$V2_COMPLETE" = "1" ] \
        || die "V2 population completion checkpoint does not match configured target"
    SYNTHETIC_MOON_SYSTEMS="$(db_sql "$EXPECTED_DB_NAME" -e \
        "SELECT COUNT(*) FROM synthetic_moon_system_populations;")"
    [ "$SYNTHETIC_MOON_SYSTEMS" = "$SYNTHETIC_SYSTEMS_EXPECTED" ] \
        || die "generated-moon completion system count mismatch"
    SYNTHETIC_MOON_COMPLETE="$(db_sql "$EXPECTED_DB_NAME" -e \
        "SELECT COUNT(*) FROM synthetic_moon_population_runs WHERE status = 'completed' AND completed_through = ${TARGET_SYSTEM_COUNT};")"
    [ "$SYNTHETIC_MOON_COMPLETE" = "1" ] \
        || die "generated-moon completion checkpoint does not match configured target"
fi

# ── K1007-014 asteroid completion ──────────────────────────────────────────
# Apply one preview-approved bounded batch per transaction. Preview is
# recomputed immediately before each apply; the batch hash is never reused
# across checkpoints.
stage asteroids "complete asteroid fields, pockets and mineable nodes through ${TARGET_SYSTEM_COUNT}"
while :; do
    ASTEROID_PREVIEW="$("$ASTEROIDS" \
        --target-system-count="$TARGET_SYSTEM_COUNT" \
        --batch-size="$UNIVERSE_BATCH_SIZE" \
        --seed="$ASTEROID_SEED" \
        --policy-version="$ASTEROID_POLICY")" \
        || die "asteroid completion preview failed"
    printf '%s\n' "$ASTEROID_PREVIEW"
    if printf '%s\n' "$ASTEROID_PREVIEW" | grep -q '^status=complete '; then
        break
    fi
    ASTEROID_HASH="$(printf '%s\n' "$ASTEROID_PREVIEW" \
        | sed -n 's/.*batch_hash=\([0-9a-f]\{64\}\).*/\1/p')"
    [ "${#ASTEROID_HASH}" -eq 64 ] \
        || die "asteroid preview did not emit a batch hash"
    ASTEROID_APPLY_OUTPUT="$("$ASTEROIDS" \
        --target-system-count="$TARGET_SYSTEM_COUNT" \
        --batch-size="$UNIVERSE_BATCH_SIZE" \
        --seed="$ASTEROID_SEED" \
        --policy-version="$ASTEROID_POLICY" \
        --apply --approved-batch="$ASTEROID_HASH")" \
        || die "asteroid completion apply failed"
    printf '%s\n' "$ASTEROID_APPLY_OUTPUT"
    printf '%s\n' "$ASTEROID_APPLY_OUTPUT" \
        | grep -q '^status=committed ' \
        || die "asteroid completion batch did not commit"
done

ASTEROID_SYSTEMS="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT COUNT(*) FROM asteroid_system_completions;")"
[ "$ASTEROID_SYSTEMS" = "$TARGET_SYSTEM_COUNT" ] \
    || die "asteroid evaluated-system count mismatch: expected ${TARGET_SYSTEM_COUNT}, got ${ASTEROID_SYSTEMS}"
ASTEROID_RUN_COMPLETE="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT COUNT(*) FROM asteroid_generation_runs WHERE status = 'completed' AND completed_through = ${TARGET_SYSTEM_COUNT};")"
[ "$ASTEROID_RUN_COMPLETE" = "1" ] \
    || die "asteroid completion checkpoint does not match configured target"
ASTEROID_NODE_COUNT="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT COUNT(*) FROM asteroid_mineable_nodes;")"
ASTEROID_RUNTIME_COUNT="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT COUNT(*) FROM asteroid_node_runtime_state;")"
[ "$ASTEROID_NODE_COUNT" = "$ASTEROID_RUNTIME_COUNT" ] \
    || die "asteroid runtime-state row count does not match immutable nodes"

END_EPOCH="$(date +%s)"
printf '\nREBUILD OK: %s rebuilt from pinned inputs, replayed K1007-012 activation, K1007-013 moons, K1007-014B synthetic populations and K1007-014 asteroid completion in %ss (stage=%s complete)\n' \
    "$EXPECTED_DB_NAME" "$((END_EPOCH - START_EPOCH))" "$STAGE"
