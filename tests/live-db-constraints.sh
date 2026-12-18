#!/usr/bin/env bash
# K1007-011: live MariaDB schema/constraint acceptance (REQ-011-003,
# assignment register R022-R029, R052, R053).
#
# Runs against the LOCAL development `kepler1007` database ONLY (identity
# guards identical to tests/rebuild-dev-db.sh). Every mutating probe runs
# inside an explicit transaction that is always ROLLBACKed (the client uses
# --force so the ROLLBACK executes even after the probe statement fails),
# and whole-table row counts + content digests are compared before/after so
# zero residue is proven, not assumed (R029/R053).
#
# Coverage:
#   R022  information_schema capture: 35 tables, FK inventory with delete
#         rules (incl. the revised fk_oep_obs RESTRICT), unique keys,
#         CHECK-constraint inventory, ENUM definitions (reference_frame
#         must include 'n/a').
#   R023  invalid FK references (orbit_solutions, orbit_element_provenance)
#         + RESTRICT protection of a referenced NASA observation (V005 fix).
#   R024  invalid ENUM values (lifecycle_status, selected_rung,
#         reference_frame, decision).
#   R025  invalid element values (ck_sol_a, ck_sol_e, ck_sol_mu_shape,
#         ck_sol_p3_null, ck_oep_observed, ck_oep_derived).
#   R026  duplicate business keys (uq_sol_run_subject, uq_batch_hash,
#         uq_elig_run_hostname, uq_entry_batch_target, uq_warn_solution_code).
#   R027  sky-frame restriction ck_oep_sky_i.
#   R028  JSON validity ck_oep_inputs_json / ck_warn_diag_json and V011
#         generated-orbit inputs.
#   K1007-014B  synthetic population/moon FK, unique and CHECK constraints.
#   R044  positive control: a VALID mutation inside a transaction is
#         accepted (ROW_COUNT=1) and rolled back — proves the probes are
#         not failing for a broken connection/permissions.
#
# Exit 0 only when every probe behaves exactly as expected and the
# before/after state comparison is byte-identical.

set -uo pipefail
export LC_ALL=C

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

EXPECTED_DB_NAME="kepler1007"
EXPECTED_DB_HOST="127.0.0.1"

[ -f ".local/database.env" ] || { echo "CONSTRAINTS FAILED: .local/database.env missing" >&2; exit 1; }
set -a
# shellcheck disable=SC1091
. ./.local/database.env
set +a
[ "${KEPLER_DB_NAME:-}" = "$EXPECTED_DB_NAME" ] \
    || { echo "CONSTRAINTS FAILED: KEPLER_DB_NAME is '${KEPLER_DB_NAME:-<unset>}'; refusing" >&2; exit 1; }
[ "${KEPLER_DB_HOST:-}" = "$EXPECTED_DB_HOST" ] \
    || { echo "CONSTRAINTS FAILED: KEPLER_DB_HOST is '${KEPLER_DB_HOST:-<unset>}'; local-only" >&2; exit 1; }

db_sql() {
    MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
        --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
        --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
        --batch --skip-column-names "$@"
}
# Same connection settings but --force: continue past a failing statement so
# an explicit ROLLBACK at the end of a probe always executes.
db_force() {
    MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
        --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
        --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
        --batch --skip-column-names --force "$@"
}

PASS_COUNT=0
FAIL_COUNT=0
note() { # note <PASS|FAIL> <label> <detail>
    if [ "$1" = "PASS" ]; then
        PASS_COUNT=$((PASS_COUNT + 1))
    else
        FAIL_COUNT=$((FAIL_COUNT + 1))
    fi
    printf '%-4s %-46s %s\n' "$1" "$2" "$3"
}

# expect_fail <label> <errno-pattern> <sql-without-transaction-wrapper>
expect_fail() {
    local label="$1" pattern="$2" sql="$3"
    local out rc=0
    out="$(db_force "$EXPECTED_DB_NAME" -e "START TRANSACTION; ${sql} ROLLBACK;" 2>&1)" || rc=$?
    if [ "$rc" -ne 0 ] && printf '%s' "$out" | grep -q "$pattern"; then
        note PASS "$label" "rejected (rc=$rc; $(printf '%s' "$out" | head -1 | cut -c1-110))"
    else
        note FAIL "$label" "expected rejection matching '$pattern'; rc=$rc out=$(printf '%s' "$out" | head -1 | cut -c1-160)"
    fi
}

echo "== [stage=identity] target verification =="
SERVER_IDENTITY="$(db_sql -e "SELECT CONCAT('server=', @@version, ' user=', CURRENT_USER(), ' db=', DATABASE());" "$EXPECTED_DB_NAME")" \
    || { echo "CONSTRAINTS FAILED: cannot connect" >&2; exit 1; }
printf '%s\n' "$SERVER_IDENTITY"

echo
echo "== [stage=capture] R022 information_schema capture =="

TABLES="$(db_sql -e "SELECT table_name FROM information_schema.tables WHERE table_schema='${EXPECTED_DB_NAME}' ORDER BY table_name;")"
TABLE_COUNT="$(printf '%s\n' "$TABLES" | wc -l)"
printf 'tables: %s\n' "$TABLE_COUNT"
printf '%s\n' "$TABLES" | sed 's/^/  - /'
[ "$TABLE_COUNT" = "35" ] && note PASS "R022 table count" "35 tables present, including V011" \
    || note FAIL "R022 table count" "expected 35, got ${TABLE_COUNT}"

FK_INVENTORY="$(db_sql -e "SELECT CONCAT(CONSTRAINT_NAME, ' ', TABLE_NAME, ' -> ', REFERENCED_TABLE_NAME, ' [', DELETE_RULE, ']') FROM information_schema.REFERENTIAL_CONSTRAINTS WHERE CONSTRAINT_SCHEMA='${EXPECTED_DB_NAME}' ORDER BY TABLE_NAME, CONSTRAINT_NAME;")"
printf '%s\n' "$FK_INVENTORY" | sed 's/^/  fk: /'
printf '%s\n' "$FK_INVENTORY" | grep -q "^fk_oep_obs orbit_element_provenance -> catalog_observations \[RESTRICT\]$" \
    && note PASS "R022 fk_oep_obs delete rule" "RESTRICT (K1007-011 revised V005)" \
    || note FAIL "R022 fk_oep_obs delete rule" "expected RESTRICT; inventory above"
printf '%s\n' "$FK_INVENTORY" \
    | grep -q "^fk_synthetic_moon_system_population synthetic_moon_system_populations -> synthetic_system_populations \[RESTRICT\]$" \
    && note PASS "R022 V011 moon-to-population FK" "RESTRICT" \
    || note FAIL "R022 V011 moon-to-population FK" "expected composite RESTRICT FK"

UNIQUE_KEYS="$(db_sql -e "SELECT CONCAT(TABLE_NAME, '.', INDEX_NAME, ' (', GROUP_CONCAT(COLUMN_NAME ORDER BY SEQ_IN_INDEX SEPARATOR ','), ')') FROM information_schema.STATISTICS WHERE TABLE_SCHEMA='${EXPECTED_DB_NAME}' AND NON_UNIQUE=0 GROUP BY TABLE_NAME, INDEX_NAME ORDER BY TABLE_NAME, INDEX_NAME;")"
printf '%s\n' "$UNIQUE_KEYS" | sed 's/^/  uq: /'
for key in "orbit_solutions.uq_sol_run_subject" "orbit_apply_batches.uq_batch_hash" \
           "catalog_eligibility.uq_elig_run_hostname" "orbit_apply_entries.uq_entry_batch_target" \
           "orbit_scientific_warnings.uq_warn_solution_code" \
           "synthetic_system_populations.uq_synthetic_system_population_ordinal" \
           "synthetic_moon_system_populations.uq_synthetic_moon_system_ordinal"; do
    printf '%s\n' "$UNIQUE_KEYS" | grep -q "^${key} " \
        && note PASS "R022 unique key" "$key present" \
        || note FAIL "R022 unique key" "${key} missing"
done

CHECK_INVENTORY="$(db_sql -e "SELECT CONCAT(TABLE_NAME, '.', COUNT(*)) FROM information_schema.CHECK_CONSTRAINTS WHERE CONSTRAINT_SCHEMA='${EXPECTED_DB_NAME}' GROUP BY TABLE_NAME ORDER BY TABLE_NAME;")"
printf '%s\n' "$CHECK_INVENTORY" | sed 's/^/  ck: /'
for table in synthetic_population_runs synthetic_system_populations \
             synthetic_body_metadata synthetic_moon_population_runs \
             synthetic_moon_system_populations; do
    printf '%s\n' "$CHECK_INVENTORY" | grep -q "^${table}\\." \
        && note PASS "R022 V011 CHECK inventory" "${table} checks present" \
        || note FAIL "R022 V011 CHECK inventory" "${table} checks missing"
done
TOTAL_CHECKS="$(db_sql -e "SELECT COUNT(*) FROM information_schema.CHECK_CONSTRAINTS WHERE CONSTRAINT_SCHEMA='${EXPECTED_DB_NAME}';")"
printf 'total CHECK constraints: %s\n' "$TOTAL_CHECKS"
[ "$TOTAL_CHECKS" -gt 0 ] && note PASS "R022 CHECK inventory" "${TOTAL_CHECKS} CHECK constraints present" \
    || note FAIL "R022 CHECK inventory" "no CHECK constraints found"

ENUM_INVENTORY="$(db_sql -e "SELECT CONCAT(TABLE_NAME, '.', COLUMN_NAME, ' ', COLUMN_TYPE) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA='${EXPECTED_DB_NAME}' AND DATA_TYPE='enum' ORDER BY TABLE_NAME, COLUMN_NAME;")"
printf '%s\n' "$ENUM_INVENTORY" | sed 's/^/  enum: /'
printf '%s\n' "$ENUM_INVENTORY" | grep -q "orbit_element_provenance.reference_frame enum('n/a','sky','system_plane','unspecified-completion')" \
    && note PASS "R022 reference_frame enum" "includes 'n/a' (M1 DTO parity)" \
    || note FAIL "R022 reference_frame enum" "expected the M1-corrected definition; see inventory"

echo
echo "== [stage=pre-state] row counts + content digests (before) =="

# Deterministic digest columns for one table, built in shell (avoids
# GROUP_CONCAT length limits): every column, ordinal order, NULL-safe.
digest_cols() {
    db_sql -e "SELECT column_name FROM information_schema.columns WHERE table_schema='${EXPECTED_DB_NAME}' AND table_name='$1' ORDER BY ordinal_position;" \
        | awk '{ printf "%sCOALESCE(CAST(`%s` AS CHAR),'"'"'<null>'"'"')", (NR>1 ? ", " : ""), $1 }'
}

state_snapshot() { # state_snapshot <outfile>
    local out="$1" t cols
    : > "$out"
    for t in $TABLES; do
        printf '%s count=%s\n' "$t" \
            "$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM \`${t}\`;")" >> "$out"
    done
    for t in generation_runs catalog_sources systems celestial_bodies \
             catalog_observations orbit_solutions orbit_element_provenance \
             orbit_scientific_warnings catalog_eligibility orbit_apply_batches \
             orbit_apply_entries; do
        cols="$(digest_cols "$t")"
        printf '%s digest=%s\n' "$t" \
            "$(db_sql "$EXPECTED_DB_NAME" -e "SELECT CONCAT(COUNT(*), ':', COALESCE(SUM(CRC32(CONCAT_WS('|', ${cols}))), 0)) FROM \`${t}\`;")" >> "$out"
    done
}
state_snapshot /tmp/opencode/k1007-constraints-before.txt

# Probe anchors (real rows; read-only).
S1="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(solution_id) FROM orbit_solutions;")"
SKY="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT solution_id FROM orbit_element_provenance WHERE element_key='eccentricity' ORDER BY solution_id LIMIT 1;")"
PROV_OD="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT solution_id FROM orbit_element_provenance WHERE provenance_class IN ('observed','derived') ORDER BY solution_id LIMIT 1;")"
PROV_EL="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT element_key FROM orbit_element_provenance WHERE solution_id=${PROV_OD} LIMIT 1;")"
OBS_ID="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT observation_id FROM catalog_observations ORDER BY observation_id LIMIT 1;")"
W1="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(warning_id) FROM orbit_scientific_warnings;")"
E1="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(eligibility_id) FROM catalog_eligibility;")"
V2_BATCH_RUN="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(population_run_id) FROM synthetic_population_batches;")"
V2_SYSTEM_ID="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(system_population_id) FROM synthetic_system_populations;")"
V2_ORBIT="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(orbit_id) FROM synthetic_orbit_element_provenance;")"
V2_MOON_SYSTEM="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(moon_system_population_id) FROM synthetic_moon_system_populations;")"
for v in S1 SKY PROV_OD PROV_EL OBS_ID W1 E1 V2_BATCH_RUN V2_SYSTEM_ID \
          V2_ORBIT V2_MOON_SYSTEM; do
    [ -n "${!v}" ] || { echo "CONSTRAINTS FAILED: anchor ${v} is empty — is the database rebuilt?" >&2; exit 1; }
done
printf 'anchors: solution=%s sky_solution=%s provenance=(%s,%s) observation=%s warning=%s eligibility=%s\n' \
    "$S1" "$SKY" "$PROV_OD" "$PROV_EL" "$OBS_ID" "$W1" "$E1"

echo
echo "== [stage=negative] R023-R028 probes (each rolled back) =="

# ── R023: invalid FK references ─────────────────────────────────────────────
expect_fail "R023 fk_sol_run invalid run" "1452" \
    "INSERT INTO orbit_solutions (generation_run_id, source_id, subject_key, solution_key, coherence_status, selected_rung, canonical_hash) VALUES (999999, 1, 'K1007-NEGTEST-A', 'neg-a', 'coherent', 'P3_deferred', REPEAT('0', 64));"
expect_fail "R023 fk_oep_solution invalid solution" "1452" \
    "INSERT INTO orbit_element_provenance (solution_id, element_key, provenance_class, reference_frame) VALUES (999999, 'mu_m3_s2', 'generated', 'n/a');"
# RESTRICT protection (K1007-011 V005 fix): bind a real provenance row to a
# real observation, then attempt to delete that observation in the SAME
# transaction. The UPDATE is legal; the DELETE must be refused with 1451.
expect_fail "R023 fk_oep_obs RESTRICT delete" "1451" \
    "UPDATE orbit_element_provenance SET source_observation_id=${OBS_ID} WHERE solution_id=${PROV_OD} AND element_key='${PROV_EL}'; DELETE FROM catalog_observations WHERE observation_id=${OBS_ID};"
expect_fail "K1007-014B V011 population batch invalid run FK" "1452" \
    "INSERT INTO synthetic_population_batches (population_run_id, first_ordinal, last_ordinal, system_count, canonical_hash) VALUES (999999999, 102, 102, 1, REPEAT('0',64));"

# ── R024: invalid ENUM values ───────────────────────────────────────────────
expect_fail "R024 lifecycle_status enum" "1265" \
    "UPDATE orbit_solutions SET lifecycle_status='bogus_status' WHERE solution_id=${S1};"
expect_fail "R024 selected_rung enum" "1265" \
    "UPDATE orbit_solutions SET selected_rung='P9_bogus' WHERE solution_id=${S1};"
expect_fail "R024 reference_frame enum" "1265" \
    "UPDATE orbit_element_provenance SET reference_frame='galactic' WHERE solution_id=${SKY} AND element_key='eccentricity';"
expect_fail "R024 eligibility decision enum" "1265" \
    "UPDATE catalog_eligibility SET decision='maybe' WHERE eligibility_id=${E1};"

# ── R025: invalid element values (CHECK ranges / shapes) ───────────────────
expect_fail "R025 ck_sol_a sma<=0" "4025" \
    "UPDATE orbit_solutions SET semi_major_axis_m=0 WHERE solution_id=${S1};"
expect_fail "R025 ck_sol_e eccentricity<0" "4025" \
    "UPDATE orbit_solutions SET eccentricity=-0.5 WHERE solution_id=${S1};"
expect_fail "R025 ck_sol_mu_shape null mu" "4025" \
    "UPDATE orbit_solutions SET mu_m3_s2=NULL WHERE solution_id=${S1};"
expect_fail "R025 ck_sol_p3_null populated P3" "4025" \
    "UPDATE orbit_solutions SET selected_rung='P3_deferred' WHERE solution_id=${S1};"
expect_fail "R025 ck_oep_observed no source" "4025" \
    "UPDATE orbit_element_provenance SET provenance_class='observed', source_observation_id=NULL, source_observation_key=NULL WHERE solution_id=${PROV_OD} AND element_key='${PROV_EL}';"
expect_fail "R025 ck_oep_derived no formula" "4025" \
    "UPDATE orbit_element_provenance SET provenance_class='derived', formula_id=NULL WHERE solution_id=${PROV_OD} AND element_key='${PROV_EL}';"

# ── R026: duplicate business keys ───────────────────────────────────────────
expect_fail "R026 uq_sol_run_subject" "1062" \
    "INSERT INTO orbit_solutions (generation_run_id, system_id, source_id, subject_key, solution_key, coherence_status, selected_rung, semi_major_axis_m, eccentricity, inclination_deg, lon_asc_node_deg, arg_periapsis_deg, mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, dominant_observation_id, canonical_hash) SELECT generation_run_id, system_id, source_id, subject_key, CONCAT(solution_key, '-DUP'), coherence_status, selected_rung, semi_major_axis_m, eccentricity, inclination_deg, lon_asc_node_deg, arg_periapsis_deg, mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, dominant_observation_id, canonical_hash FROM orbit_solutions ORDER BY solution_id LIMIT 1;"
expect_fail "R026 uq_batch_hash" "1062" \
    "INSERT INTO orbit_apply_batches (batch_hash, generation_run_id, manifest_hash) SELECT batch_hash, generation_run_id, manifest_hash FROM orbit_apply_batches ORDER BY batch_id LIMIT 1;"
expect_fail "R026 uq_elig_run_hostname" "1062" \
    "INSERT INTO catalog_eligibility (generation_run_id, hostname, decision, basis_hash, policy_version) SELECT generation_run_id, hostname, decision, basis_hash, policy_version FROM catalog_eligibility ORDER BY eligibility_id LIMIT 1;"
expect_fail "R026 uq_entry_batch_target" "1062" \
    "INSERT INTO orbit_apply_entries (batch_id, target_kind, target_key, entry_hash) SELECT batch_id, target_kind, target_key, entry_hash FROM orbit_apply_entries ORDER BY entry_id LIMIT 1;"
expect_fail "R026 uq_warn_solution_code" "1062" \
    "INSERT INTO orbit_scientific_warnings (solution_id, warning_code, severity) SELECT solution_id, warning_code, severity FROM orbit_scientific_warnings ORDER BY warning_id LIMIT 1;"

# ── R027: sky-frame restriction ─────────────────────────────────────────────
expect_fail "R027 ck_oep_sky_i non-inclination sky" "4025" \
    "UPDATE orbit_element_provenance SET reference_frame='sky' WHERE element_key='eccentricity' LIMIT 1;"

# ── R028: JSON validity ─────────────────────────────────────────────────────
expect_fail "R028 ck_oep_inputs_json invalid" "4025" \
    "UPDATE orbit_element_provenance SET inputs_json='{not valid json' WHERE solution_id=${PROV_OD} AND element_key='${PROV_EL}';"
expect_fail "R028 ck_warn_diag_json invalid" "4025" \
    "UPDATE orbit_scientific_warnings SET diagnostics_json='not-json' WHERE warning_id=${W1};"
expect_fail "K1007-014B V011 synthetic orbit JSON invalid" "4025" \
    "UPDATE synthetic_orbit_element_provenance SET inputs_json='not-json' WHERE orbit_id=${V2_ORBIT} AND element_key='semi_major_axis_m';"
expect_fail "K1007-014B V011 system planet cap" "4025" \
    "UPDATE synthetic_system_populations SET planet_count=16 WHERE system_population_id=${V2_SYSTEM_ID};"
expect_fail "K1007-014B V011 moon count bound" "4025" \
    "UPDATE synthetic_moon_system_populations SET generated_moon_count=30000 WHERE moon_system_population_id=${V2_MOON_SYSTEM};"
expect_fail "K1007-014B V011 unique population batch start" "1062" \
    "INSERT INTO synthetic_population_batches (population_run_id, first_ordinal, last_ordinal, system_count, canonical_hash) SELECT population_run_id, first_ordinal, last_ordinal, system_count, canonical_hash FROM synthetic_population_batches ORDER BY first_ordinal LIMIT 1;"

# ── R044 positive control: valid mutation accepted + rolled back ────────────
CTRL_OUT="$(db_sql "$EXPECTED_DB_NAME" -e "START TRANSACTION; UPDATE orbit_solutions SET lifecycle_status='reviewed' WHERE solution_id=${S1}; SELECT ROW_COUNT(); ROLLBACK;" 2>&1)"
if [ "$CTRL_OUT" = "1" ]; then
    note PASS "R044 positive control valid UPDATE" "ROW_COUNT=1, rolled back"
else
    note FAIL "R044 positive control valid UPDATE" "expected ROW_COUNT=1, got '${CTRL_OUT}'"
fi
REVIEWED_AFTER_CTRL="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM orbit_solutions WHERE lifecycle_status='reviewed';")"
[ "$REVIEWED_AFTER_CTRL" = "0" ] \
    && note PASS "R044 control left no reviewed rows" "count=0" \
    || note FAIL "R044 control left no reviewed rows" "count=${REVIEWED_AFTER_CTRL}"

echo
echo "== [stage=post-state] row counts + content digests (after) =="
state_snapshot /tmp/opencode/k1007-constraints-after.txt
if diff -u /tmp/opencode/k1007-constraints-before.txt /tmp/opencode/k1007-constraints-after.txt \
        > /tmp/opencode/k1007-constraints-residue.diff 2>&1; then
    note PASS "R029/R053 zero residue" "counts + digests byte-identical before/after"
else
    note FAIL "R029/R053 zero residue" "state differs; see /tmp/opencode/k1007-constraints-residue.diff"
    sed 's/^/  /' /tmp/opencode/k1007-constraints-residue.diff | head -20
fi

echo
printf 'CONSTRAINTS SUMMARY: %d passed, %d failed\n' "$PASS_COUNT" "$FAIL_COUNT"
[ "$FAIL_COUNT" = "0" ] || exit 1
echo "CONSTRAINTS OK"
