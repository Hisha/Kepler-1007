# Checkpoint 3 — Provisioning Prerequisite Verification (2026-12-14)

## Context

Owner authorized Checkpoint 3 with the explicit condition:

> If test database provisioning is incomplete, STOP and report the missing
> prerequisites rather than attempting to bypass them.

This record documents the read-only verification performed before any
migration, fixture operation, or destructive action. **No DDL, DML, user,
privilege, or server-setting changes were made or attempted.** No
credentials were read, displayed, or copied; only environment-variable
NAMES were inspected.

## Checks performed (all read-only)

### 1. Test credential handoff file (plan §4, confirmation C2)

```
ls -la .local/
```

Result: `.local/` contains **only** `database.env` (K1007-002 production
app account, dated Dec 9). **`.local/database-test.env` does not exist.**

Variable names in the existing file (names only, values never displayed):

```
cut -d= -f1 .local/database.env
```

Result: `KEPLER_DB_HOST`, `KEPLER_DB_PORT`, `KEPLER_DB_NAME`,
`KEPLER_DB_USER`, `KEPLER_DB_PASSWORD`, `KEPLER_DB_CA_FILE` (production
names only; no `KEPLER_TEST_DB_*` names present).

### 2. Environment state

```
env | cut -d= -f1 | grep -iE 'KEPLER|MYSQL|MARIADB'
```

Result: no `KEPLER_*`, `MYSQL_*`, or `MARIADB_*` variables set in the
agent shell.

### 3. Repo-wide search for provisioning artifacts

```
grep -rl "kepler1007_test_app\|database-test" --exclude-dir=.git --exclude-dir=build --exclude-dir=sessions .
find . -maxdepth 3 -name "*.env" -not -path "./.git/*" -not -path "./sessions/*"
```

Result: `kepler1007_test_app` appears only in planning documents
(proposal/plan/progress). The only `.env` file in the repository is
`.local/database.env`. Build directories `build/debug`, `build/release`,
`build/test-db`, `build/live-db` exist from Checkpoint 2 (build outputs
only; not provisioning).

### 4. Live server reachability probe (existing Phase A-approved pattern)

Using the existing production app account (`KEPLER_DB_*` environment,
sourced without display), read-only queries over verified TLS:

```
set -a; source .local/database.env; set +a
MYSQL_PWD="$KEPLER_DB_PASSWORD" mysql \
  --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" --user="$KEPLER_DB_USER" \
  --ssl-ca="$KEPLER_DB_CA_FILE" --ssl-verify-server-cert \
  --batch --skip-column-names \
  -e "SELECT VERSION(); SELECT DATABASE(), CURRENT_USER(); SHOW DATABASES;"
```

Exit code 0. Observed (no credential material in output):

- Server: `11.8.6-MariaDB-5ubuntu0.1 from Ubuntu`
- Connected identity: `kepler1007_app@127.0.0.1` (no default database)
- Databases visible to this account: `information_schema`, `kepler1007`

**Limitation:** `kepler1007_app` has rights only on `kepler1007.*`, so it
cannot enumerate `kepler1007_test` or `kepler1007_test_app@127.0.0.1`
whether or not they exist. This probe confirms server availability and
account health only; it cannot confirm or deny test-DB provisioning.
No admin credentials were sought, and none were used.

## Verdict — prerequisites INCOMPLETE; Checkpoint 3 NOT started

Missing prerequisites (plan §4, progress "Checkpoint 3 prerequisites"):

1. **Database `kepler1007_test`** — provisioning status unverifiable from
   any account available to the agent; must be created by the owner or a
   separately approved administrator (owner restriction 2).
2. **Account `kepler1007_test_app@127.0.0.1`** with rights only on
   `kepler1007_test.*` and `REQUIRE SSL` (plan §4 provisioning SQL) —
   same status; must be created by the owner/administrator.
3. **Credential handoff `.local/database-test.env`** containing the
   `KEPLER_TEST_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE` variables —
   **definitively absent**. Without it the gated live-test binary and
   `schema_migrate_tool` fail closed (verified in CP2), and no test
   connection can be established even if the database/account exist.
4. Owner pre-authorization of scoped table drops in `kepler1007_test` for
   test cleanup (plan §4 item 3) — owner's Checkpoint-3 message grants
   this within `kepler1007_test` only; recorded, but moot until items
   1–3 exist.

## Actions taken

- None beyond the read-only checks above. No migrations executed, no
  fixtures inserted, no users/privileges/server settings touched, no
  staging or commits.

## Next action

**STOP for owner.** Owner (or separately approved administrator) must run
the plan §4 provisioning SQL, write `.local/database-test.env`, and
confirm completion. Checkpoint 3 execution (identity-verified connections,
V001–V003 apply, P1–P17/N1–N25, P15 seven-epoch and N25 two-connection
verification, migration repeatability/checksum/partial-failure cases,
cleanup with table/row counts, Debug/Release regressions) proceeds only
after that confirmation.
