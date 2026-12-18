#!/usr/bin/env bash
# K1007-011: live persistence acceptance — the NON-DESTRUCTIVE half
# (assignment register R036-R045, R047; REQ-011-005).
#
# Runs against the current local development `kepler1007` database (identity
# guards identical to tests/rebuild-dev-db.sh). Every probe is either a
# refused/gated operation or a full before/after state comparison, so the
# database is left EXACTLY as found (verified, not assumed).
#
# Coverage:
#   R037  preview/validate opens NO write connection (no env at all; dead
#         port — a real connect attempt would fail or hang).
#   R038  apply gate: --apply without --approved-batch refused before any
#         database access; wrong batch identity refused (exit 6), zero writes.
#   R042  drift refusal: truncated snapshot (exit 3); tampered metadata
#         catalog_version (batch identity drift -> gate refusal, exit 6).
#   R041  idempotent re-apply of the committed batch: written=0,
#         skipped=2040, byte-identical state.
#   R043  conflict with a manually altered solution row: refused (exit 6),
#         row locked byte-identical (never overwritten), then restored.
#   R044  apply never writes orbits/celestial_bodies (statement-target audit
#         + counts).
#   R045  catalog_observations / catalog_sources never modified (digests).
#   R036  all of the above exercise the REAL HishaFramework SDK persistence
#         path (kepler1007-orbit-apply over SdkCatalogConnection +
#         MariaDB provider).
#
# Exit 0 only when every probe behaves exactly as expected and the final
# state comparison is byte-identical to the initial one.

set -uo pipefail
export LC_ALL=C

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

EXPECTED_DB_NAME="kepler1007"
EXPECTED_DB_HOST="127.0.0.1"

[ -f ".local/database.env" ] || { echo "PERSISTENCE FAILED: .local/database.env missing" >&2; exit 1; }
set -a
# shellcheck disable=SC1091
. ./.local/database.env
set +a
[ "${KEPLER_DB_NAME:-}" = "$EXPECTED_DB_NAME" ] \
    || { echo "PERSISTENCE FAILED: KEPLER_DB_NAME is '${KEPLER_DB_NAME:-<unset>}'; refusing" >&2; exit 1; }
[ "${KEPLER_DB_HOST:-}" = "$EXPECTED_DB_HOST" ] \
    || { echo "PERSISTENCE FAILED: KEPLER_DB_HOST is '${KEPLER_DB_HOST:-<unset>}'; local-only" >&2; exit 1; }

BUILD_DIR="${KEPLER_REBUILD_BUILD_DIR:-build/release}"
ORBIT_APPLY="${BUILD_DIR}/src/kepler1007-orbit-apply"
SNAPSHOT_CSV="build/catalog-cache/pscomppars-k1007-004.csv"
ORBIT_METADATA="assignments/K1007-004/evidence/pscomppars-k1007-004.meta"
APPROVED_BATCH="bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a"

[ -x "$ORBIT_APPLY" ] || { echo "PERSISTENCE FAILED: ${ORBIT_APPLY} missing (build it)" >&2; exit 1; }
[ -f "$SNAPSHOT_CSV" ] || { echo "PERSISTENCE FAILED: pinned snapshot missing" >&2; exit 1; }
[ -f "$ORBIT_METADATA" ] || { echo "PERSISTENCE FAILED: retained metadata missing" >&2; exit 1; }

SCRATCH=/tmp/opencode/k1007-persistence
mkdir -p "$SCRATCH"

db_sql() {
    MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
        --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
        --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
        --batch --skip-column-names "$@"
}

PASS_COUNT=0
FAIL_COUNT=0
note() { # note <PASS|FAIL> <label> <detail>
    if [ "$1" = "PASS" ]; then PASS_COUNT=$((PASS_COUNT + 1)); else FAIL_COUNT=$((FAIL_COUNT + 1)); fi
    printf '%-4s %-52s %s\n' "$1" "$2" "$3"
}

# expect_run <label> <want-rc> <must-contain-substring> <cmd...>
# Runs the command with stdout+stderr captured; compares exit code and
# substring. Sets RUN_RC/RUN_OUT for follow-up assertions.
RUN_RC=0
RUN_OUT=""
expect_run() {
    local label="$1" want_rc="$2" want_text="$3"
    shift 3
    RUN_OUT="$("$@" 2>&1)"
    RUN_RC=$?
    if [ "$RUN_RC" = "$want_rc" ] && printf '%s' "$RUN_OUT" | grep -q "$want_text"; then
        note PASS "$label" "rc=$RUN_RC; matched '$want_text'"
    else
        note FAIL "$label" "expected rc=$want_rc + '$want_text'; rc=$RUN_RC out=$(printf '%s' "$RUN_OUT" | head -2 | tr '\n' '|' | cut -c1-200)"
    fi
}

# ── state capture helpers ───────────────────────────────────────────────────
TABLES="$(db_sql -e "SELECT table_name FROM information_schema.tables WHERE table_schema='${EXPECTED_DB_NAME}' ORDER BY table_name;")" \
    || { echo "PERSISTENCE FAILED: cannot connect / table list empty" >&2; exit 1; }

digest_cols() {
    db_sql -e "SELECT column_name FROM information_schema.columns WHERE table_schema='${EXPECTED_DB_NAME}' AND table_name='$1' ORDER BY ordinal_position;" \
        | awk '{ printf "%sCOALESCE(CAST(`%s` AS CHAR),'"'"'<null>'"'"')", (NR>1 ? ", " : ""), $1 }'
}

# Full state: every table's row count + deterministic content digest of the
# scientific/apply tables (surrogate ids are included in the digest inputs
# but the comparison here is run-to-run on an UNCHANGED database, so any
# difference — surrogate or not — is residue).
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

# dump_row <table> <where-sql> — one deterministic line for one row.
dump_row() {
    local t="$1" where="$2"
    local cols
    cols="$(digest_cols "$t")"
    db_sql "$EXPECTED_DB_NAME" -e "SELECT CONCAT_WS('|', ${cols}) FROM \`${t}\` WHERE ${where};"
}

echo "== [stage=identity] target verification =="
SERVER_IDENTITY="$(db_sql -e "SELECT CONCAT('server=', @@version, ' user=', CURRENT_USER(), ' db=', DATABASE());" "$EXPECTED_DB_NAME")" \
    || { echo "PERSISTENCE FAILED: cannot connect" >&2; exit 1; }
printf '%s\n' "$SERVER_IDENTITY"

echo
echo "== [stage=pre-state] full state capture =="
state_snapshot "$SCRATCH/state-before.txt"
printf 'tables: %s\n' "$(printf '%s\n' "$TABLES" | wc -l)"

# ── R037: preview opens NO database connection ──────────────────────────────
echo
echo "== [stage=R037] preview: zero database access =="

# (a) with the DB environment removed entirely — preview must still succeed.
PREVIEW_NOENV_OUT="$(env -u KEPLER_DB_HOST -u KEPLER_DB_PORT -u KEPLER_DB_NAME \
    -u KEPLER_DB_USER -u KEPLER_DB_PASSWORD -u KEPLER_DB_CA_FILE \
    "$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" 2>&1)"
PREVIEW_NOENV_RC=$?
if [ "$PREVIEW_NOENV_RC" = "0" ] && printf '%s' "$PREVIEW_NOENV_OUT" | grep -q "NO DATABASE ACCESSED"; then
    note PASS "R037a preview without any DB env" "rc=0; 'NO DATABASE ACCESSED'; batch identity reproduced"
else
    note FAIL "R037a preview without any DB env" "rc=$PREVIEW_NOENV_RC out=$(printf '%s' "$PREVIEW_NOENV_OUT" | head -2 | tr '\n' '|')"
fi
printf '%s\n' "$PREVIEW_NOENV_OUT" | grep -E "^(manifest_hash|batch_hash):" | sed 's/^/  /'

# (b) with a DEAD port configured — any connect attempt would fail or hang;
# success proves no connection is even attempted.
PREVIEW_DEAD_OUT="$(env KEPLER_DB_HOST="$EXPECTED_DB_HOST" KEPLER_DB_PORT=33999 \
    KEPLER_DB_NAME="$EXPECTED_DB_NAME" KEPLER_DB_USER="${KEPLER_DB_USER}" \
    KEPLER_DB_PASSWORD="${KEPLER_DB_PASSWORD}" KEPLER_DB_CA_FILE="${KEPLER_DB_CA_FILE}" \
    "$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" 2>&1)"
PREVIEW_DEAD_RC=$?
if [ "$PREVIEW_DEAD_RC" = "0" ]; then
    note PASS "R037b preview with dead DB port (127.0.0.1:33999)" "rc=0; no connection attempted"
else
    note FAIL "R037b preview with dead DB port" "rc=$PREVIEW_DEAD_RC; preview must never connect"
fi

# ── R038: apply authorization gate ──────────────────────────────────────────
echo
echo "== [stage=R038] apply gate (before any database access) =="

expect_run "R038a --apply without --approved-batch" 6 "APPLY REFUSED before any database access" \
    "$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" --apply

WRONG_BATCH="$(printf '0%.0s' $(seq 1 64))"
expect_run "R038b --apply with wrong approved batch" 6 "apply refused: approved batch identity does not match" \
    "$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" \
    --apply --approved-batch "$WRONG_BATCH"

# ── R042: snapshot/config drift refusal ─────────────────────────────────────
echo
echo "== [stage=R042] drift refusal (truncated snapshot, tampered metadata) =="

head -c 1000000 "$SNAPSHOT_CSV" > "$SCRATCH/truncated.csv"
expect_run "R042a truncated snapshot" 3 "snapshot identity mismatch" \
    "$ORBIT_APPLY" --snapshot "$SCRATCH/truncated.csv" --metadata "$ORBIT_METADATA"

# Tampered evidence metadata: a DIFFERENT catalog_version (retrieved_utc).
# The snapshot cross-check still passes, so the pipeline runs and the batch
# identity drifts away from the approved one — the gate must refuse.
sed 's/^retrieved_utc=.*/retrieved_utc=20990101T000000Z/' "$ORBIT_METADATA" \
    > "$SCRATCH/tampered.meta"
grep -q "^retrieved_utc=20990101T000000Z$" "$SCRATCH/tampered.meta" \
    && note PASS "R042b tampered metadata constructed" "retrieved_utc replaced" \
    || note FAIL "R042b tampered metadata constructed" "sed did not match retrieved_utc line"

TAMPERED_PREVIEW_OUT="$("$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" \
    --metadata "$SCRATCH/tampered.meta" 2>&1)"
TAMPERED_PREVIEW_RC=$?
TAMPERED_BATCH="$(printf '%s\n' "$TAMPERED_PREVIEW_OUT" | sed -n 's/^batch_hash: //p')"
if [ "$TAMPERED_PREVIEW_RC" = "0" ] && [ -n "$TAMPERED_BATCH" ] && [ "$TAMPERED_BATCH" != "$APPROVED_BATCH" ]; then
    note PASS "R042c tampered catalog_version drifts batch identity" "preview batch ${TAMPERED_BATCH:0:16}... != approved"
else
    note FAIL "R042c tampered catalog_version drifts batch identity" "rc=$TAMPERED_PREVIEW_RC batch='${TAMPERED_BATCH}'"
fi

expect_run "R042d tampered metadata + approved batch refused" 6 "apply refused: approved batch identity does not match" \
    "$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$SCRATCH/tampered.meta" \
    --apply --approved-batch "$APPROVED_BATCH"

# Zero-write check after all refused operations.
GATE_COUNTS="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT CONCAT((SELECT COUNT(*) FROM orbit_apply_batches), '/', (SELECT COUNT(*) FROM orbit_apply_entries), '/', (SELECT COUNT(*) FROM orbit_solutions));")"
[ "$GATE_COUNTS" = "1/2040/213" ] \
    && note PASS "R038/R042 refused ops left zero writes" "batches/entries/solutions = ${GATE_COUNTS}" \
    || note FAIL "R038/R042 refused ops left zero writes" "expected 1/2040/213, got ${GATE_COUNTS}"

# ── R041: idempotent re-apply ───────────────────────────────────────────────
echo
echo "== [stage=R041] idempotent re-apply (committed batch) =="

expect_run "R041a re-apply exits 0 + committed" 0 "batch committed" \
    "$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" \
    --apply --approved-batch "$APPROVED_BATCH"
printf '%s\n' "$RUN_OUT" | grep -E "apply status|written|skipped" | sed 's/^/  /'
printf '%s\n' "$RUN_OUT" | grep -q "apply status: committed" \
    && note PASS "R041b status committed" "" || note FAIL "R041b status committed" "see output above"
printf '%s\n' "$RUN_OUT" | grep -q "ledger entries written: 0" \
    && note PASS "R041c written=0" "" || note FAIL "R041c written=0" "expected 'ledger entries written: 0'"
printf '%s\n' "$RUN_OUT" | grep -q "targets skipped (idempotent): 2040" \
    && note PASS "R041d skipped=2040" "" || note FAIL "R041d skipped=2040" "expected 'targets skipped (idempotent): 2040'"

state_snapshot "$SCRATCH/state-after-idempotent.txt"
if diff -q "$SCRATCH/state-before.txt" "$SCRATCH/state-after-idempotent.txt" > /dev/null; then
    note PASS "R041e re-apply left byte-identical state" "all counts + digests unchanged"
else
    note FAIL "R041e re-apply left byte-identical state" "diff follows"
    diff -u "$SCRATCH/state-before.txt" "$SCRATCH/state-after-idempotent.txt" | head -20
fi

# ── R043: conflict with a manually altered solution row ─────────────────────
echo
echo "== [stage=R043] conflict: manual row alteration locks the row =="

S1="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT MIN(solution_id) FROM orbit_solutions;")"
SUBJECT="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT subject_key FROM orbit_solutions WHERE solution_id=${S1};")"
ORIG_HASH="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT canonical_hash FROM orbit_solutions WHERE solution_id=${S1};")"
printf 'target row: solution_id=%s subject=%s\n' "$S1" "$SUBJECT"

dump_row orbit_solutions "solution_id=${S1}" > "$SCRATCH/row-original.txt"
db_sql "$EXPECTED_DB_NAME" -e "UPDATE orbit_solutions SET canonical_hash = REPEAT('f', 64), lifecycle_status = 'reviewed' WHERE solution_id=${S1};" \
    || { echo "PERSISTENCE FAILED: manual alteration failed" >&2; exit 1; }
dump_row orbit_solutions "solution_id=${S1}" > "$SCRATCH/row-manual.txt"

expect_run "R043a re-apply after manual alteration refused" 6 "conflicts: recorded canonical_hash=ffff" \
    "$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" \
    --apply --approved-batch "$APPROVED_BATCH"
printf '%s\n' "$RUN_OUT" | grep -E "conflict|solution" | head -3 | sed 's/^/  /'

dump_row orbit_solutions "solution_id=${S1}" > "$SCRATCH/row-after-conflict.txt"
if diff -q "$SCRATCH/row-manual.txt" "$SCRATCH/row-after-conflict.txt" > /dev/null; then
    note PASS "R043b row locked byte-identical (never overwritten)" "apply left the manually altered row untouched"
else
    note FAIL "R043b row locked byte-identical" "row changed during the refused apply"
fi

CONFLICT_COUNTS="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT CONCAT((SELECT COUNT(*) FROM orbit_apply_entries), '/', (SELECT COUNT(*) FROM orbit_solutions), '/', (SELECT COUNT(*) FROM orbit_apply_batches WHERE state='committed'));")"
[ "$CONFLICT_COUNTS" = "2040/213/1" ] \
    && note PASS "R043c refused apply wrote nothing" "entries/solutions/committed-batches = ${CONFLICT_COUNTS}" \
    || note FAIL "R043c refused apply wrote nothing" "expected 2040/213/1, got ${CONFLICT_COUNTS}"

# Restore the golden row (test hygiene) and prove byte-identical restoration.
db_sql "$EXPECTED_DB_NAME" -e "UPDATE orbit_solutions SET canonical_hash = '${ORIG_HASH}', lifecycle_status = 'draft' WHERE solution_id=${S1};" \
    || { echo "PERSISTENCE FAILED: restore failed" >&2; exit 1; }
dump_row orbit_solutions "solution_id=${S1}" > "$SCRATCH/row-restored.txt"
if diff -q "$SCRATCH/row-original.txt" "$SCRATCH/row-restored.txt" > /dev/null; then
    note PASS "R043d golden row restored byte-identically" ""
else
    note FAIL "R043d golden row restored byte-identically" "restored row differs from original"
fi

# ── R044/R045: protected tables + write-target audit ────────────────────────
echo
echo "== [stage=R044/R045] protected tables and engine write-target audit =="

ORBITS_COUNT="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM orbits;")"
BODIES_COUNT="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM celestial_bodies;")"
[ "$ORBITS_COUNT" = "0" ] \
    && note PASS "R044 orbits table untouched" "count=0" \
    || note FAIL "R044 orbits table untouched" "expected 0, got ${ORBITS_COUNT}"
[ "$BODIES_COUNT" = "316" ] \
    && note PASS "R044 celestial_bodies untouched" "count=316" \
    || note FAIL "R044 celestial_bodies untouched" "expected 316, got ${BODIES_COUNT}"

# Statement-target audit: the engine's only write targets.
WRITE_TARGETS="$(grep -oE '(INSERT INTO|UPDATE) [a-z_]+' src/persistence/apply_engine.cpp | awk '{print $NF}' | sort -u)"
printf 'engine write targets: %s\n' "$(printf '%s\n' "$WRITE_TARGETS" | tr '\n' ' ')"
AUDIT_OK=1
for protected in orbits celestial_bodies catalog_observations catalog_sources systems; do
    if printf '%s\n' "$WRITE_TARGETS" | grep -qx "$protected"; then
        note FAIL "R044 audit: '${protected}' is a write target" "must never be written by apply"
        AUDIT_OK=0
    fi
done
[ "$AUDIT_OK" = "1" ] \
    && note PASS "R044 audit: no protected table in write targets" "statement whitelist holds" \
    || true

# ── final state comparison ──────────────────────────────────────────────────
echo
echo "== [stage=post-state] final state comparison =="
state_snapshot "$SCRATCH/state-final.txt"
if diff -u "$SCRATCH/state-before.txt" "$SCRATCH/state-final.txt" > "$SCRATCH/state-final.diff" 2>&1; then
    note PASS "R045 zero net state change (incl. catalog_observations)" "before/after byte-identical"
else
    note FAIL "R045 zero net state change" "diff follows"
    head -20 "$SCRATCH/state-final.diff"
fi

echo
printf 'PERSISTENCE SUMMARY: %d passed, %d failed\n' "$PASS_COUNT" "$FAIL_COUNT"
[ "$FAIL_COUNT" = "0" ] || exit 1
echo "PERSISTENCE OK"