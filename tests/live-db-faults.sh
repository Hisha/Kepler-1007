#!/usr/bin/env bash
# K1007-011: live fault-injection, rollback and concurrency acceptance
# (assignment register R048-R051, R053-R055; REQ-011-006).
#
# Runs against the LOCAL development `kepler1007` database ONLY (identity
# guards identical to tests/rebuild-dev-db.sh). The owner authorized
# repeated drop/recreate of this database; every reset below uses the same
# real pipeline tools (schema-migrate + catalog importer + orbit-apply),
# never ad-hoc SQL data fixes. The script ENDS with the database in the
# fully rebuilt golden state and verifies it.
#
# Stages:
#   F1  R050  catalog importer interrupted import: deterministic hook
#             KEPLER_CATALOG_IMPORT_FAULT_AFTER=1 → abort + ROLLBACK →
#             zero catalog rows → clean re-import succeeds (golden counts).
#   F2  R048/R049  apply interrupted mid-transaction: a controlled lock
#             (LOCK TABLES orbit_element_provenance WRITE held by this
#             script) blocks the apply engine. orbit_element_provenance is
#             the FK *child* of orbit_solutions (fk_oep_solution), so the
#             exclusive metadata lock from LOCK TABLES ... WRITE blocks the
#             engine's FIRST INSERT INTO orbit_solutions (FK validation must
#             lock the child table). The engine blocks there with
#             generation_runs + batch already inserted but uncommitted — a
#             genuine mid-transaction state, confirmed live via
#             PROCESSLIST state "Waiting for table metadata lock" (the
#             blocked statement text is captured from PROCESSLIST.INFO).
#             Interruption: the apply is NOT killed out-of-band. While
#             blocked, the apply client self-terminates at its 10s read
#             timeout (src/db/db_config.hpp; connection error 2013 -> the
#             engine maps the failure to a non-zero exit) and the server
#             rolls back the open transaction when the connection closes.
#             Assert: zero partial state in EVERY apply target table. Then a
#             clean re-apply recovers the full committed golden state (R049).
#             NOTE: the app account has no PROCESS privilege, so KILL by
#             thread id is unavailable; the client's own timeout is the
#             faithful interruption event (connection close -> InnoDB
#             rollback). Polling + lock release are bounded; the lock is
#             released before waiting on the lock session (no deadlock).
#   F3  R051  two concurrent apply processes against a fresh database:
#             one commits; the other skips (serialized) or is refused on
#             the unique-key race (uq_generation_run_triple / uq_batch_hash)
#             with zero partial state. Final state must be golden either way.
#
# Exit 0 only when every stage behaves exactly as expected.

set -uo pipefail
export LC_ALL=C

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

EXPECTED_DB_NAME="kepler1007"
EXPECTED_DB_HOST="127.0.0.1"

STAGE="init"
die() {
    printf 'FAULTS FAILED [stage=%s]: %s\n' "$STAGE" "$*" >&2
    exit 1
}
stage() {
    STAGE="$1"
    printf '\n== [stage=%s] %s ==\n' "$STAGE" "$2"
}

[ -f ".local/database.env" ] || die ".local/database.env is missing"
set -a
# shellcheck disable=SC1091
. ./.local/database.env
set +a
[ "${KEPLER_DB_NAME:-}" = "$EXPECTED_DB_NAME" ] \
    || die "KEPLER_DB_NAME is '${KEPLER_DB_NAME:-<unset>}'; refusing"
[ "${KEPLER_DB_HOST:-}" = "$EXPECTED_DB_HOST" ] \
    || die "KEPLER_DB_HOST is '${KEPLER_DB_HOST:-<unset>}'; local-only"

BUILD_DIR="${KEPLER_REBUILD_BUILD_DIR:-build/release}"
SCHEMA_MIGRATE="${BUILD_DIR}/src/kepler1007-schema-migrate"
CATALOG_TOOL="${BUILD_DIR}/src/kepler1007-catalog"
ORBIT_APPLY="${BUILD_DIR}/src/kepler1007-orbit-apply"
for tool in "$SCHEMA_MIGRATE" "$CATALOG_TOOL" "$ORBIT_APPLY"; do
    [ -x "$tool" ] || die "required tool missing: ${tool}"
done

SNAPSHOT_CSV="build/catalog-cache/pscomppars-k1007-004.csv"
ORBIT_METADATA="assignments/K1007-004/evidence/pscomppars-k1007-004.meta"
APPROVED_BATCH="bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a"
[ -f "$SNAPSHOT_CSV" ] || die "pinned snapshot missing"
[ -f "$ORBIT_METADATA" ] || die "retained metadata missing"

SCRATCH=/tmp/opencode/k1007-faults
rm -rf "$SCRATCH"
mkdir -p "$SCRATCH"

db_sql() {
    MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
        --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
        --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
        --batch --skip-column-names "$@"
}

PASS_COUNT=0
FAIL_COUNT=0
note() {
    if [ "$1" = "PASS" ]; then PASS_COUNT=$((PASS_COUNT + 1)); else FAIL_COUNT=$((FAIL_COUNT + 1)); fi
    printf '%-4s %-56s %s\n' "$1" "$2" "$3"
}

# expect_counts <label> <expected-counts-string> <sql>
expect_counts() {
    local label="$1" want="$2" sql="$3" got
    got="$(db_sql "$EXPECTED_DB_NAME" -e "$sql")"
    if [ "$got" = "$want" ]; then
        note PASS "$label" "${got}"
    else
        note FAIL "$label" "expected ${want}, got ${got}"
    fi
}

# reset_db — drop + recreate ONLY kepler1007, then migrate via the real
# runner (same stages 2-3 as tests/rebuild-dev-db.sh).
reset_db() {
    db_sql -e "DROP DATABASE IF EXISTS \`${EXPECTED_DB_NAME}\`;
               CREATE DATABASE \`${EXPECTED_DB_NAME}\` CHARACTER SET utf8mb4;" \
        || die "reset: DROP/CREATE failed"
    "$SCHEMA_MIGRATE" migrations > "$SCRATCH/migrate.log" 2>&1 \
        || die "reset: migration failed (see ${SCRATCH}/migrate.log)"
    local n
    n="$(db_sql "$EXPECTED_DB_NAME" -e "SELECT COUNT(*) FROM schema_migrations;")"
    [ "$n" = "8" ] || die "reset: expected 8 migration rows, got ${n}"
}

# golden_counts — verify the fully applied golden state.
golden_counts() {
    expect_counts "golden: generation_runs=1" "1" "SELECT COUNT(*) FROM generation_runs"
    expect_counts "golden: batches=1" "1" "SELECT COUNT(*) FROM orbit_apply_batches"
    expect_counts "golden: committed batches=1" "1" "SELECT COUNT(*) FROM orbit_apply_batches WHERE state='committed'"
    expect_counts "golden: ledger entries=2040" "2040" "SELECT COUNT(*) FROM orbit_apply_entries"
    expect_counts "golden: solutions=213" "213" "SELECT COUNT(*) FROM orbit_solutions"
    expect_counts "golden: draft solutions=213" "213" "SELECT COUNT(*) FROM orbit_solutions WHERE lifecycle_status='draft'"
    expect_counts "golden: provenance=1704" "1704" "SELECT COUNT(*) FROM orbit_element_provenance"
    expect_counts "golden: warnings=22" "22" "SELECT COUNT(*) FROM orbit_scientific_warnings"
    expect_counts "golden: eligibility=101" "101" "SELECT COUNT(*) FROM catalog_eligibility"
    expect_counts "golden: eligible=99" "99" "SELECT COUNT(*) FROM catalog_eligibility WHERE decision='eligible'"
    expect_counts "golden: excluded=2" "2" "SELECT COUNT(*) FROM catalog_eligibility WHERE decision='excluded'"
    expect_counts "golden: orbits=0" "0" "SELECT COUNT(*) FROM orbits"
    expect_counts "golden: systems=101" "101" "SELECT COUNT(*) FROM systems"
    expect_counts "golden: bodies=316" "316" "SELECT COUNT(*) FROM celestial_bodies"
    expect_counts "golden: observations=7679" "7679" "SELECT COUNT(*) FROM catalog_observations"
}

# ── identity ────────────────────────────────────────────────────────────────
stage identity "target verification"
SERVER_IDENTITY="$(db_sql -e "SELECT CONCAT('server=', @@version, ' user=', CURRENT_USER(), ' db=', DATABASE());" "$EXPECTED_DB_NAME")" \
    || die "cannot connect"
printf '%s\n' "$SERVER_IDENTITY"

# ── F1: R050 catalog importer interrupted import ────────────────────────────
stage F1 "R050: importer interrupted import → rollback → clean retry"

reset_db
printf 'database reset + migrated (8 versions)\n'

# Interrupted import: deterministic fault after the FIRST write statement.
# (The script runs without errexit by design; the exit status is captured
# explicitly below — no `set +e`/`set -e` juggling, which would silently
# re-enable errexit for the rest of the script.)
KEPLER_CATALOG_IMPORT_FAULT_AFTER=1 \
    "$CATALOG_TOOL" import --import > "$SCRATCH/import-fault.out" 2>&1
FAULT_RC=$?
printf 'faulted import exit code: %s\n' "$FAULT_RC"
grep -E "fault injection|import failed|aborted" "$SCRATCH/import-fault.out" | sed 's/^/  /'
if [ "$FAULT_RC" != "0" ] && grep -q "aborted after 1 write statement" "$SCRATCH/import-fault.out"; then
    note PASS "R050a faulted import refused + aborted" "exit ${FAULT_RC}; 'aborted after 1 write statement(s)'"
else
    note FAIL "R050a faulted import refused + aborted" "rc=${FAULT_RC}; see ${SCRATCH}/import-fault.out"
fi

# Zero residue: the importer runs in ONE all-or-nothing transaction, so the
# abort must have rolled back every catalog row.
expect_counts "R050b rollback: catalog_sources=0" "0" "SELECT COUNT(*) FROM catalog_sources"
expect_counts "R050b rollback: systems=0" "0" "SELECT COUNT(*) FROM systems"
expect_counts "R050b rollback: celestial_bodies=0" "0" "SELECT COUNT(*) FROM celestial_bodies"
expect_counts "R050b rollback: body_provenance=0" "0" "SELECT COUNT(*) FROM body_provenance"
expect_counts "R050b rollback: system_catalog_ids=0" "0" "SELECT COUNT(*) FROM system_catalog_ids"
expect_counts "R050b rollback: catalog_observations=0" "0" "SELECT COUNT(*) FROM catalog_observations"

# Clean retry on the same (empty) database.
"$CATALOG_TOOL" import --import > "$SCRATCH/import-clean.out" 2>&1 \
    || die "R050: clean re-import failed (see ${SCRATCH}/import-clean.out)"
grep -E "^committed:" "$SCRATCH/import-clean.out" | sed 's/^/  /'
expect_counts "R050c retry: systems=101" "101" "SELECT COUNT(*) FROM systems"
expect_counts "R050c retry: bodies=316" "316" "SELECT COUNT(*) FROM celestial_bodies"
expect_counts "R050c retry: observations=7679" "7679" "SELECT COUNT(*) FROM catalog_observations"

# ── F2: R048/R049 apply interrupted mid-transaction → rollback → recovery ──
stage F2 "R048/R049: apply interrupted mid-transaction → rollback → clean re-apply"

# Hold a write lock on orbit_element_provenance. It is the FK *child* of
# orbit_solutions (fk_oep_solution), so the exclusive metadata lock from
# LOCK TABLES ... WRITE blocks the engine's FIRST INSERT INTO orbit_solutions
# (FK validation must lock the child). The engine blocks there with
# generation_runs + batch already inserted but uncommitted.
FIFO="$SCRATCH/lock-session.fifo"
LOCK_OUT="$SCRATCH/lock-session.out"
rm -f "$FIFO"; mkfifo "$FIFO"
MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
    --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
    --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
    --batch --unbuffered --database="$EXPECTED_DB_NAME" \
    < "$FIFO" > "$LOCK_OUT" 2>&1 &
LOCK_PID=$!
exec 9<>"$FIFO"
printf 'LOCK TABLES orbit_element_provenance WRITE;\n' >&9
sleep 1
if ! kill -0 "$LOCK_PID" 2>/dev/null || [ -s "$LOCK_OUT" ]; then
    die "lock session failed: $(cat "$LOCK_OUT")"
fi
printf 'lock held on orbit_element_provenance (session pid %s)\n' "$LOCK_PID"

# Launch the gated apply in the background.
"$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" \
    --apply --approved-batch "$APPROVED_BATCH" \
    > "$SCRATCH/apply-interrupted.out" 2>&1 &
APPLY_PID=$!
printf 'apply launched (pid %s)\n' "$APPLY_PID"

# Detect the mid-transaction block precisely: the apply's server session
# enters "Waiting for table metadata lock". Poll PROCESSLIST (the app account
# sees its own sessions) and capture the blocked statement (INFO) as evidence.
# Bounded to 8s.
BLOCKED=0
APPLY_SESSION_ID=""
APPLY_BLOCKED_STMT=""
for _i in $(seq 1 16); do              # 16 x 0.5s = 8s bound
    sleep 0.5
    if ! kill -0 "$APPLY_PID" 2>/dev/null; then
        break
    fi
    MDL_ROW="$(db_sql -e "SELECT CONCAT_WS('|', ID, IFNULL(INFO, '')) FROM information_schema.PROCESSLIST WHERE USER='$KEPLER_DB_USER' AND STATE='Waiting for table metadata lock' LIMIT 1;" 2>/dev/null || true)"
    if [ -n "$MDL_ROW" ]; then
        BLOCKED=1
        APPLY_SESSION_ID="${MDL_ROW%%|*}"
        APPLY_BLOCKED_STMT="${MDL_ROW#*|}"
        break
    fi
done
# Bash substring expansion (no subprocess) keeps the evidence line simple.
if [ -n "$APPLY_BLOCKED_STMT" ]; then
    printf 'blocked statement: %s\n' "${APPLY_BLOCKED_STMT:0:150}"
fi

# Interruption: do NOT kill the apply out-of-band. While blocked on the
# metadata lock, the apply client self-terminates at its 10s read timeout
# (src/db/db_config.hpp; connection error 2013 -> engine maps the failure to
# a non-zero exit), and the server rolls back the open transaction. This
# exercises the real interrupted-batch path — client-side failure plus
# server-side rollback — and `wait` below observes a normal child exit.
wait "$APPLY_PID" 2>/dev/null
APPLY_RC=$?
printf 'apply interrupted: blocked_detected=%s exit=%s\n' \
    "$BLOCKED" "$APPLY_RC"

# Release the lock BEFORE waiting on the lock session (no deadlock). Closing
# fd 9 gives the mariadb session EOF; the table lock is also released on
# session exit regardless.
printf 'UNLOCK TABLES;\n' >&9
exec 9>&-
wait "$LOCK_PID" 2>/dev/null

if [ "$BLOCKED" = "1" ] && [ "$APPLY_RC" != "0" ]; then
    note PASS "R048a apply blocked mid-transaction + interrupted" "MDL block confirmed via PROCESSLIST; client read_timeout self-termination; exit ${APPLY_RC}"
else
    note FAIL "R048a apply blocked mid-transaction + interrupted" "blocked=${BLOCKED} exit=${APPLY_RC}"
    sed 's/^/  apply-out: /' "$SCRATCH/apply-interrupted.out" | head -5
fi

# Wait for the interrupted apply's server session to disappear: the server
# detects the closed socket and rolls back the open transaction, releasing the
# uncommitted unique-key locks (generation_runs / batch). Bounded; guarantees
# the recovery re-apply below cannot block on the dead session's locks.
if [ -n "$APPLY_SESSION_ID" ]; then
    STILL="present"
    for _j in $(seq 1 20); do          # 20 x 0.5s = 10s bound
        sleep 0.5
        STILL="$(db_sql -e "SELECT COUNT(*) FROM information_schema.PROCESSLIST WHERE ID=${APPLY_SESSION_ID};" 2>/dev/null || echo 0)"
        [ "$STILL" = "0" ] && break
    done
    printf 'interrupted apply session %s cleaned up (row_count=%s)\n' \
        "$APPLY_SESSION_ID" "$STILL"
fi

# R048: zero partial state in EVERY apply target table. The pending
# uncommitted writes (run + batch + solution + ledger entries) must be
# gone — the server rolled back the dead connection's transaction.
expect_counts "R048b rollback: generation_runs=0" "0" "SELECT COUNT(*) FROM generation_runs"
expect_counts "R048b rollback: orbit_apply_batches=0" "0" "SELECT COUNT(*) FROM orbit_apply_batches"
expect_counts "R048b rollback: orbit_apply_entries=0" "0" "SELECT COUNT(*) FROM orbit_apply_entries"
expect_counts "R048b rollback: orbit_solutions=0" "0" "SELECT COUNT(*) FROM orbit_solutions"
expect_counts "R048b rollback: orbit_element_provenance=0" "0" "SELECT COUNT(*) FROM orbit_element_provenance"
expect_counts "R048b rollback: orbit_scientific_warnings=0" "0" "SELECT COUNT(*) FROM orbit_scientific_warnings"
expect_counts "R048b rollback: catalog_eligibility=0" "0" "SELECT COUNT(*) FROM catalog_eligibility"
# The interrupted apply must not have touched the imported catalog either.
expect_counts "R048b rollback: catalog intact (observations)" "7679" "SELECT COUNT(*) FROM catalog_observations"

# R049: clean re-run recovers the full committed golden state.
"$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" \
    --apply --approved-batch "$APPROVED_BATCH" > "$SCRATCH/apply-recovery.out" 2>&1
RECOVERY_RC=$?
printf 'recovery apply exit code: %s\n' "$RECOVERY_RC"
grep -E "apply status|written|skipped|batch committed" "$SCRATCH/apply-recovery.out" | sed 's/^/  /'
if [ "$RECOVERY_RC" = "0" ] && grep -q "batch committed" "$SCRATCH/apply-recovery.out"; then
    note PASS "R049a clean re-apply recovers to committed" "exit 0"
else
    note FAIL "R049a clean re-apply recovers to committed" "rc=${RECOVERY_RC}; see ${SCRATCH}/apply-recovery.out"
fi
grep -q "ledger entries written: 2040" "$SCRATCH/apply-recovery.out" \
    && note PASS "R049b recovery wrote the full set" "written=2040" \
    || note FAIL "R049b recovery wrote the full set" "expected written=2040"
golden_counts

# ── F3: R051 two concurrent apply processes ─────────────────────────────────
stage F3 "R051: concurrent apply race (fresh database)"

reset_db
"$CATALOG_TOOL" import --import > "$SCRATCH/import-f3.out" 2>&1 \
    || die "F3: import failed"

"$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" \
    --apply --approved-batch "$APPROVED_BATCH" > "$SCRATCH/apply-a.out" 2>&1 &
PA=$!
"$ORBIT_APPLY" --snapshot "$SNAPSHOT_CSV" --metadata "$ORBIT_METADATA" \
    --apply --approved-batch "$APPROVED_BATCH" > "$SCRATCH/apply-b.out" 2>&1 &
PB=$!
printf 'two concurrent applies launched (pids %s %s)\n' "$PA" "$PB"
wait "$PA"; RA=$?
wait "$PB"; RB=$?
printf 'apply A exit=%s, apply B exit=%s\n' "$RA" "$RB"

# Acceptable outcomes (K1007-010 plan §9): one commits; the other either
# skips everything (serialized after the commit) or is refused on the
# unique-key race. Both exits are in {0, 6}; at least one must be 0.
if { [ "$RA" = "0" ] && [ "$RB" = "6" ]; } || { [ "$RA" = "6" ] && [ "$RB" = "0" ]; }; then
    note PASS "R051a race: one committed, one refused (unique-key race)" "exits ${RA}/${RB}"
elif [ "$RA" = "0" ] && [ "$RB" = "0" ]; then
    note PASS "R051a race: serialized (one committed, one all-skip)" "exits 0/0"
else
    note FAIL "R051a race: unexpected outcomes" "exits ${RA}/${RB}; see apply-a.out / apply-b.out"
    head -3 "$SCRATCH/apply-a.out" | sed 's/^/  A: /'
    head -3 "$SCRATCH/apply-b.out" | sed 's/^/  B: /'
fi
for f in "$SCRATCH/apply-a.out" "$SCRATCH/apply-b.out"; do
    printf '  %s: %s\n' "$(basename "$f")" \
        "$(grep -E "apply status|written|skipped|refused|failed|conflict" "$f" | head -2 | tr '\n' '|' | cut -c1-160)"
done

# No partial hierarchy: exactly one batch, one run, one batch_id across all
# ledger entries; final state golden.
expect_counts "R051b distinct batch_id in entries=1" "1" "SELECT COUNT(DISTINCT batch_id) FROM orbit_apply_entries"
expect_counts "R051b generation_runs=1" "1" "SELECT COUNT(*) FROM generation_runs"
golden_counts

stage done "summary"
printf 'FAULTS SUMMARY: %d passed, %d failed\n' "$PASS_COUNT" "$FAIL_COUNT"
[ "$FAIL_COUNT" = "0" ] || exit 1
echo "FAULTS OK"