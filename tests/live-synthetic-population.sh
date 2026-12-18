#!/usr/bin/env bash
# K1007-014B real-MariaDB acceptance for resumable V2 population and moon
# completion. This is additive and non-destructive: it targets only the local
# pre-LIVE kepler1007 database and appends the next three V2 systems.

set -euo pipefail
export LC_ALL=C

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
DB_NAME="kepler1007"
DB_HOST="127.0.0.1"

[ -f .local/database.env ] || { echo "SYNTHETIC LIVE TEST FAILED: local DB config missing" >&2; exit 1; }
set -a
# shellcheck disable=SC1091
. ./.local/database.env
set +a
[ "${KEPLER_DB_NAME:-}" = "$DB_NAME" ] || { echo "SYNTHETIC LIVE TEST FAILED: wrong database; refusing" >&2; exit 1; }
[ "${KEPLER_DB_HOST:-}" = "$DB_HOST" ] || { echo "SYNTHETIC LIVE TEST FAILED: non-loopback database; refusing" >&2; exit 1; }

BUILD_DIR="${KEPLER_REBUILD_BUILD_DIR:-build/release}"
POPULATE="${BUILD_DIR}/src/kepler1007-synthetic-populate"
MOONS="${BUILD_DIR}/src/kepler1007-synthetic-moons"
EXPAND="${BUILD_DIR}/src/kepler1007-universe-expand"
[ -x "$POPULATE" ] && [ -x "$MOONS" ] && [ -x "$EXPAND" ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: build universe/V2 tools first" >&2; exit 1; }

SCRATCH=/tmp/opencode/k14b-live-synthetic
mkdir -p "$SCRATCH"
LOCK_PID=""

db_sql() {
    MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
        --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
        --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
        --batch --skip-column-names "$@"
}

release_lock() {
    if [ -n "$LOCK_PID" ]; then
        kill "$LOCK_PID" 2>/dev/null || true
        wait "$LOCK_PID" 2>/dev/null || true
        LOCK_PID=""
    fi
}
trap release_lock EXIT

identity="$(db_sql "$DB_NAME" -e "SELECT CONCAT(DATABASE(),'|',@@version);")"
printf 'target=%s@%s server=%s\n' "$DB_NAME" "$DB_HOST" "$identity"

POP_THROUGH="$(db_sql "$DB_NAME" -e "SELECT completed_through FROM synthetic_population_runs;")"
MOON_THROUGH="$(db_sql "$DB_NAME" -e "SELECT completed_through FROM synthetic_moon_population_runs;")"
POP_STATUS="$(db_sql "$DB_NAME" -e "SELECT status FROM synthetic_population_runs;")"
MOON_STATUS="$(db_sql "$DB_NAME" -e "SELECT status FROM synthetic_moon_population_runs;")"
[ "$POP_STATUS" = "completed" ] && [ "$MOON_STATUS" = "completed" ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: both V2 stages must start completed" >&2; exit 1; }
[ "$MOON_THROUGH" -le "$POP_THROUGH" ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: moon checkpoint is ahead of population" >&2; exit 1; }
[ "$((POP_THROUGH-MOON_THROUGH))" -le 4096 ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: moon resume gap exceeds one bounded batch" >&2; exit 1; }
[ "$POP_THROUGH" -lt 1000000 ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: no expansion headroom" >&2; exit 1; }
BASE="$POP_THROUGH"

db_sql "$DB_NAME" -e "SELECT CONCAT(p.system_ordinal,'|',p.canonical_hash,'|',m.canonical_hash) FROM synthetic_system_populations p JOIN synthetic_moon_system_populations m ON m.system_population_id=p.system_population_id WHERE p.system_ordinal BETWEEN 102 AND 1101 ORDER BY p.system_ordinal;" \
    > "$SCRATCH/prefix-before.tsv"
[ "$(wc -l < "$SCRATCH/prefix-before.tsv")" -eq 1000 ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: expected first 1,000 prefix rows" >&2; exit 1; }

protected_snapshot() {
    local path="$1"
    : > "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',s.internal_designation,s.display_name,s.membership_status,s.is_origin,s.origin_unique,s.position_frame,s.position_x_m,s.position_y_m,s.position_z_m,s.position_quality) FROM systems s WHERE s.internal_designation NOT LIKE 'SYN-%' ORDER BY s.internal_designation;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',s.internal_designation,b.local_designation,b.type_key,b.mass_kg,b.mass_quality,b.radius_m,b.radius_quality,b.luminosity_w,b.luminosity_quality,b.temperature_k,b.temperature_quality,b.spectral_class) FROM celestial_bodies b JOIN systems s ON s.system_id=b.system_id JOIN body_provenance p ON p.body_id=b.body_id WHERE p.origin='catalog' ORDER BY s.internal_designation,b.local_designation;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',s.internal_designation,IFNULL(b.local_designation,'-'),cs.source_key,o.external_object_id,o.property_key,o.value_status,o.value_double,o.value_text,o.unit,o.uncertainty_double,o.uncertainty_kind,o.observed_at,o.quality,o.ingest_batch) FROM catalog_observations o JOIN catalog_sources cs ON cs.source_id=o.source_id LEFT JOIN celestial_bodies b ON b.body_id=o.subject_body_id LEFT JOIN systems s ON s.system_id=COALESCE(b.system_id,o.subject_system_id) ORDER BY s.internal_designation,b.local_designation,o.property_key,o.external_object_id,o.observed_at;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',s.internal_designation,b.local_designation,p.semi_major_axis_m,p.eccentricity,p.inclination_deg,p.lon_asc_node_deg,p.arg_periapsis_deg,p.mean_anomaly_at_epoch_deg,p.epoch_game_us,p.mu_m3_s2,p.mu_source) FROM orbits p JOIN celestial_bodies b ON b.body_id=p.body_id JOIN systems s ON s.system_id=b.system_id LEFT JOIN body_provenance bp ON bp.body_id=b.body_id LEFT JOIN moon_population_entries e ON e.body_id=b.body_id LEFT JOIN generation_runs mg ON mg.run_id=e.generation_run_id WHERE bp.origin='catalog' OR mg.generator_key='moon-populate' ORDER BY s.internal_designation,b.local_designation;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',s.internal_designation,parent.local_designation,moon.local_designation,e.moon_seed,e.policy_version,e.config_identity,e.canonical_hash) FROM moon_population_entries e JOIN generation_runs g ON g.run_id=e.generation_run_id JOIN celestial_bodies moon ON moon.body_id=e.body_id JOIN celestial_bodies parent ON parent.body_id=e.parent_body_id JOIN systems s ON s.system_id=parent.system_id WHERE g.generator_key='moon-populate' ORDER BY s.internal_designation,parent.local_designation,e.moon_seed;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',gr.generator_key,gr.generator_version,gr.seed,s.internal_designation,b.local_designation,o.decision,o.reason_code,o.moon_count,o.inputs_hash,IFNULL(o.notes,'-')) FROM moon_population_outcomes o JOIN generation_runs gr ON gr.run_id=o.generation_run_id JOIN celestial_bodies b ON b.body_id=o.parent_body_id JOIN systems s ON s.system_id=b.system_id WHERE gr.generator_key='moon-populate' ORDER BY s.internal_designation,b.local_designation;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',gr.generator_key,gr.generator_version,gr.seed,s.internal_designation,p.local_designation,m.local_designation,w.warning_code,w.severity,IFNULL(w.inputs_summary,'-'),IFNULL(w.diagnostics_json,'-')) FROM moon_population_warnings w JOIN moon_population_entries e ON e.entry_id=w.entry_id JOIN generation_runs gr ON gr.run_id=e.generation_run_id JOIN celestial_bodies m ON m.body_id=e.body_id JOIN celestial_bodies p ON p.body_id=e.parent_body_id JOIN systems s ON s.system_id=p.system_id WHERE gr.generator_key='moon-populate' ORDER BY s.internal_designation,p.local_designation,m.local_designation,w.warning_code;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',s.internal_designation,sol.subject_key,sol.solution_key,sol.coherence_status,sol.selected_rung,sol.semi_major_axis_m,sol.eccentricity,sol.inclination_deg,sol.lon_asc_node_deg,sol.arg_periapsis_deg,sol.mean_anomaly_at_epoch_deg,sol.epoch_game_us,sol.mu_m3_s2,sol.mu_source,sol.canonical_hash) FROM orbit_solutions sol LEFT JOIN systems s ON s.system_id=sol.system_id ORDER BY s.internal_designation,sol.subject_key,sol.solution_key;" >> "$path"
    db_sql "$DB_NAME" -e \
        "SELECT CONCAT_WS('|',s.internal_designation,b.local_designation,p.element_key,p.provenance_class,p.reference_frame,p.source_observation_key,p.formula_id,p.inputs_json) FROM orbit_element_provenance p JOIN orbit_solutions sol ON sol.solution_id=p.solution_id LEFT JOIN systems s ON s.system_id=sol.system_id LEFT JOIN celestial_bodies b ON b.body_id=sol.applied_body_id ORDER BY s.internal_designation,sol.subject_key,p.element_key;" >> "$path"
}

protected_snapshot "$SCRATCH/protected-before.txt"
protected_hash_before="$(sha256sum "$SCRATCH/protected-before.txt" | cut -d' ' -f1)"

V010_THROUGH="$(db_sql "$DB_NAME" -e "SELECT completed_through FROM universe_expansions WHERE generator_key='universe-expand';")"
[ "$V010_THROUGH" -ge "$BASE" ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: V010 checkpoint is behind V2" >&2; exit 1; }
if [ "$V010_THROUGH" -lt "$((BASE+3))" ]; then
    expand_output="$(timeout --kill-after=5s 240s "$EXPAND" --target-system-count="$((BASE+3))" --batch-size=3 --apply)"
    printf '%s\n' "$expand_output"
    printf '%s\n' "$expand_output" | grep -q "final_count=$((BASE+3))" \
        || { echo "SYNTHETIC LIVE TEST FAILED: V010 expansion did not reach test target" >&2; exit 1; }
fi

wrong_hash="$(printf '0%.0s' {1..64})"
preview="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$((BASE+1))" --batch-size=1)"
hash="$(printf '%s\n' "$preview" | sed -n 's/.*batch_hash=\([0-9a-f]\{64\}\).*/\1/p')"
[ "${#hash}" -eq 64 ] || { echo "SYNTHETIC LIVE TEST FAILED: population preview lacks hash" >&2; exit 1; }
set +e
wrong_output="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$((BASE+1))" --batch-size=1 --apply --approved-batch="$wrong_hash" 2>&1)"
wrong_rc=$?
set -e
[ "$wrong_rc" -eq 5 ] && printf '%s' "$wrong_output" | grep -q "approved batch hash is absent or does not match preview" \
    || { echo "SYNTHETIC LIVE TEST FAILED: wrong population approval did not fail closed"; exit 1; }
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM synthetic_system_populations WHERE system_ordinal=$((BASE+1));")" = "0" ] \
    || { echo "SYNTHETIC LIVE TEST FAILED: wrong approval wrote population rows"; exit 1; }
printf 'PASS wrong population approval: exit=%s; no rows written\n' "$wrong_rc"

set +e
seed_output="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$((BASE+1))" --batch-size=1 --seed=123456789 2>&1)"
seed_rc=$?
set -e
[ "$seed_rc" -eq 5 ] && printf '%s' "$seed_output" | grep -qi "conflict" \
    || { echo "SYNTHETIC LIVE TEST FAILED: changed population seed was not rejected"; exit 1; }
printf 'PASS changed population seed rejected: exit=%s\n' "$seed_rc"

run_population_race() {
    local target="$1" approved="$2" a="$SCRATCH/population-race-a.out" b="$SCRATCH/population-race-b.out" ra rb
    timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$target" --batch-size=1 --apply --approved-batch="$approved" > "$a" 2>&1 &
    local pa=$!
    timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$target" --batch-size=1 --apply --approved-batch="$approved" > "$b" 2>&1 &
    local pb=$!
    set +e
    wait "$pa"; ra=$?
    wait "$pb"; rb=$?
    set -e
    printf 'population concurrent apply exits=%s/%s\n' "$ra" "$rb"
    [ "$ra" -eq 0 ] || [ "$rb" -eq 0 ] \
        || { cat "$a" "$b"; echo "SYNTHETIC LIVE TEST FAILED: both population applies failed" >&2; exit 1; }
    if [ "$ra" -ne 0 ]; then
        grep -E "checkpoint|changed after|approved batch" "$a" \
            || { cat "$a"; echo "SYNTHETIC LIVE TEST FAILED: unexpected race loser diagnostic" >&2; exit 1; }
    fi
    if [ "$rb" -ne 0 ]; then
        grep -E "checkpoint|changed after|approved batch" "$b" \
            || { cat "$b"; echo "SYNTHETIC LIVE TEST FAILED: unexpected race loser diagnostic" >&2; exit 1; }
    fi
    grep -q '^status=committed ' "$a" "$b" \
        || grep -q '^status=complete ' "$a" "$b" \
        || { cat "$a" "$b"; echo "SYNTHETIC LIVE TEST FAILED: no committed/idempotent result" >&2; exit 1; }
}

run_population_race "$((BASE+1))" "$hash"
[ "$(db_sql "$DB_NAME" -e "SELECT CONCAT(completed_through,'|',status) FROM synthetic_population_runs;")" = "$((BASE+1))|completed" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM synthetic_system_populations WHERE system_ordinal=$((BASE+1));")" = "1" ]
printf 'PASS concurrent population apply serialized; exactly one ordinal row committed\n'

fault_target=$((BASE+2))
fault_preview="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$fault_target" --batch-size=1)"
fault_hash="$(printf '%s\n' "$fault_preview" | sed -n 's/.*batch_hash=\([0-9a-f]\{64\}\).*/\1/p')"
[ "${#fault_hash}" -eq 64 ]
set +e
fault_output="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$fault_target" --batch-size=1 --apply --approved-batch="$fault_hash" --fault-after-commits=1 2>&1)"
fault_rc=$?
set -e
[ "$fault_rc" -eq 5 ] && printf '%s' "$fault_output" | grep -q "injected interruption after committed population batch" \
    || { echo "SYNTHETIC LIVE TEST FAILED: post-commit interruption hook mismatch"; exit 1; }
[ "$(db_sql "$DB_NAME" -e "SELECT completed_through FROM synthetic_population_runs;")" = "$fault_target" ]
rerun="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$fault_target" --batch-size=1)"
printf '%s\n' "$rerun" | grep -q "status=complete idempotent=yes"
printf 'PASS committed interruption resumed at %s and rerun was idempotent\n' "$fault_target"

# Block one insert after the population transaction has begun. InnoDB must
# roll back every body/metadata/orbit/ledger write when the SDK connection's
# bounded read timeout closes the transaction.
rollback_target=$((BASE+3))
rollback_preview="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$rollback_target" --batch-size=1)"
rollback_hash="$(printf '%s\n' "$rollback_preview" | sed -n 's/.*batch_hash=\([0-9a-f]\{64\}\).*/\1/p')"
[ "${#rollback_hash}" -eq 64 ]
rollback_system_id="$(db_sql "$DB_NAME" -e "SELECT system_id FROM universe_system_generation WHERE system_ordinal=$rollback_target;")"
body_count_before="$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM celestial_bodies WHERE system_id=$rollback_system_id;")"
provenance_count_before="$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM body_provenance bp JOIN celestial_bodies b ON b.body_id=bp.body_id WHERE b.system_id=$rollback_system_id;")"
orbit_count_before="$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM orbits o JOIN celestial_bodies b ON b.body_id=o.body_id WHERE b.system_id=$rollback_system_id;")"
metadata_count_before="$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM synthetic_body_metadata m JOIN celestial_bodies b ON b.body_id=m.body_id WHERE b.system_id=$rollback_system_id;")"
requested_target_before="$(db_sql "$DB_NAME" -e "SELECT requested_target FROM synthetic_population_runs;")"
MYSQL_PWD="$KEPLER_DB_PASSWORD" timeout --kill-after=5s 60s mariadb \
    --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" --user="$KEPLER_DB_USER" \
    --ssl-ca="$KEPLER_DB_CA_FILE" --batch --skip-column-names --unbuffered "$DB_NAME" \
    -e "LOCK TABLES synthetic_body_metadata WRITE; SELECT 'LOCKED'; SELECT SLEEP(45); UNLOCK TABLES;" \
    > "$SCRATCH/metadata-lock.out" 2>&1 &
LOCK_PID=$!
locked=0
for _ in $(seq 1 50); do
    if grep -q '^LOCKED$' "$SCRATCH/metadata-lock.out"; then locked=1; break; fi
    kill -0 "$LOCK_PID" 2>/dev/null || break
    sleep 0.1
done
[ "$locked" -eq 1 ] || { cat "$SCRATCH/metadata-lock.out"; echo "SYNTHETIC LIVE TEST FAILED: metadata lock not acquired" >&2; exit 1; }
set +e
timeout --kill-after=5s 90s "$POPULATE" --target-system-count="$rollback_target" --batch-size=1 --apply --approved-batch="$rollback_hash" \
    > "$SCRATCH/transaction-interruption.out" 2>&1
rollback_rc=$?
set -e
release_lock
[ "$rollback_rc" -ne 0 ] && grep -Eqi "failed|timeout|connection" "$SCRATCH/transaction-interruption.out" \
    || { cat "$SCRATCH/transaction-interruption.out"; echo "SYNTHETIC LIVE TEST FAILED: locked transaction did not fail diagnostically" >&2; exit 1; }
[ "$(db_sql "$DB_NAME" -e "SELECT completed_through FROM synthetic_population_runs;")" = "$fault_target" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM synthetic_system_populations WHERE system_ordinal=$rollback_target;")" = "0" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM synthetic_population_batches WHERE first_ordinal=$rollback_target;")" = "0" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM synthetic_body_metadata m JOIN celestial_bodies b ON b.body_id=m.body_id WHERE b.system_id=$rollback_system_id;")" = "$metadata_count_before" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM celestial_bodies WHERE system_id=$rollback_system_id;")" = "$body_count_before" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM body_provenance bp JOIN celestial_bodies b ON b.body_id=bp.body_id WHERE b.system_id=$rollback_system_id;")" = "$provenance_count_before" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM orbits o JOIN celestial_bodies b ON b.body_id=o.body_id WHERE b.system_id=$rollback_system_id;")" = "$orbit_count_before" ]
[ "$(db_sql "$DB_NAME" -e "SELECT requested_target FROM synthetic_population_runs;")" = "$requested_target_before" ]
printf 'PASS interrupted open transaction rolled back; checkpoint stayed at %s\n' "$fault_target"
recovery="$(timeout --kill-after=5s 240s "$POPULATE" --target-system-count="$rollback_target" --batch-size=1 --apply --approved-batch="$rollback_hash")"
printf '%s\n' "$recovery" | grep -q '^status=committed '
printf 'PASS exact approved batch recovered after rollback\n'

moon_target="$rollback_target"
moon_batch_size=$((moon_target - MOON_THROUGH))
moon_preview="$(timeout --kill-after=5s 300s "$MOONS" --target-system-count="$moon_target" --batch-size="$moon_batch_size")"
moon_hash="$(printf '%s\n' "$moon_preview" | sed -n 's/.*batch_hash=\([0-9a-f]\{64\}\).*/\1/p')"
[ "${#moon_hash}" -eq 64 ] || { echo "SYNTHETIC LIVE TEST FAILED: moon preview lacks hash" >&2; exit 1; }
set +e
moon_wrong="$(timeout --kill-after=5s 300s "$MOONS" --target-system-count="$moon_target" --batch-size="$moon_batch_size" --apply --approved-batch="$wrong_hash" 2>&1)"
moon_wrong_rc=$?
set -e
[ "$moon_wrong_rc" -eq 5 ] && printf '%s' "$moon_wrong" | grep -q "approved moon batch hash is absent or does not match preview" \
    || { echo "SYNTHETIC LIVE TEST FAILED: wrong moon approval did not fail closed"; exit 1; }
set +e
moon_policy="$(timeout --kill-after=5s 300s "$MOONS" --target-system-count="$moon_target" --batch-size="$moon_batch_size" --policy-version=changed-moon-policy 2>&1)"
moon_policy_rc=$?
set -e
[ "$moon_policy_rc" -eq 5 ] && printf '%s' "$moon_policy" | grep -qi "conflict" \
    || { echo "SYNTHETIC LIVE TEST FAILED: changed moon policy was not rejected"; exit 1; }

moon_a="$SCRATCH/moon-race-a.out"
moon_b="$SCRATCH/moon-race-b.out"
timeout --kill-after=5s 360s "$MOONS" --target-system-count="$moon_target" --batch-size="$moon_batch_size" --apply --approved-batch="$moon_hash" > "$moon_a" 2>&1 &
moon_pa=$!
timeout --kill-after=5s 360s "$MOONS" --target-system-count="$moon_target" --batch-size="$moon_batch_size" --apply --approved-batch="$moon_hash" > "$moon_b" 2>&1 &
moon_pb=$!
set +e
wait "$moon_pa"; moon_ra=$?
wait "$moon_pb"; moon_rb=$?
set -e
printf 'moon concurrent apply exits=%s/%s\n' "$moon_ra" "$moon_rb"
[ "$moon_ra" -eq 0 ] || [ "$moon_rb" -eq 0 ] \
    || { cat "$moon_a" "$moon_b"; echo "SYNTHETIC LIVE TEST FAILED: both moon applies failed" >&2; exit 1; }
if [ "$moon_ra" -ne 0 ]; then
    grep -E "checkpoint|changed after|approved moon" "$moon_a" \
        || { cat "$moon_a"; echo "SYNTHETIC LIVE TEST FAILED: unexpected moon race loser diagnostic" >&2; exit 1; }
fi
if [ "$moon_rb" -ne 0 ]; then
    grep -E "checkpoint|changed after|approved moon" "$moon_b" \
        || { cat "$moon_b"; echo "SYNTHETIC LIVE TEST FAILED: unexpected moon race loser diagnostic" >&2; exit 1; }
fi
[ "$(db_sql "$DB_NAME" -e "SELECT completed_through FROM synthetic_moon_population_runs;")" = "$moon_target" ]
[ "$(db_sql "$DB_NAME" -e "SELECT COUNT(*) FROM synthetic_moon_system_populations WHERE system_ordinal BETWEEN $((MOON_THROUGH+1)) AND $rollback_target;")" = "$moon_batch_size" ]
printf 'PASS concurrent moon apply serialized; all %s system checkpoints committed once\n' "$moon_batch_size"

db_sql "$DB_NAME" -e "SELECT CONCAT(p.system_ordinal,'|',p.canonical_hash,'|',m.canonical_hash) FROM synthetic_system_populations p JOIN synthetic_moon_system_populations m ON m.system_population_id=p.system_population_id WHERE p.system_ordinal BETWEEN 102 AND 1101 ORDER BY p.system_ordinal;" \
    > "$SCRATCH/prefix-after.tsv"
cmp -s "$SCRATCH/prefix-before.tsv" "$SCRATCH/prefix-after.tsv" \
    || { echo "SYNTHETIC LIVE TEST FAILED: first 1,000 synthetic hashes changed" >&2; exit 1; }
protected_snapshot "$SCRATCH/protected-after.txt"
protected_hash_after="$(sha256sum "$SCRATCH/protected-after.txt" | cut -d' ' -f1)"
cmp -s "$SCRATCH/protected-before.txt" "$SCRATCH/protected-after.txt" \
    || { echo "SYNTHETIC LIVE TEST FAILED: observed/protected scientific rows changed" >&2; exit 1; }

printf 'PASS first-1,000 and protected observed/NASA/moon/orbit snapshots unchanged\n'
printf 'first_1000_sha256=%s\n' "$(sha256sum "$SCRATCH/prefix-after.tsv" | cut -d' ' -f1)"
printf 'protected_state_sha256=%s\n' "$protected_hash_after"
printf 'SYNTHETIC LIVE TEST OK: population=%s moons=%s\n' "$rollback_target" "$moon_target"
