# K1007-003 — Dev-database pre-flight verification (Phase B resume)

Date: 2026-12-14. Register rows: R02, R03, R04.
Environment: `.local/database.env` sourced into the environment only
(`set -a; . .local/database.env; set +a`). Credential values are never
displayed, logged, or copied into this file. `SHOW GRANTS` is deliberately
NOT used (Phase A incident precedent); privilege inspection uses
`information_schema` views only. Client: `mariadb` (server 11.8.6).
TLS: `--ssl-ca=$KEPLER_DB_CA_FILE --ssl-verify-server-cert` (certificate
verification enabled; a failed verification aborts the connection).

## Commands (abridged; all exit 0)

```bash
# names-only check of the env file (no values)
cut -d= -f1 .local/database.env
# → export KEPLER_DB_HOST / KEPLER_DB_PORT / KEPLER_DB_NAME /
#   KEPLER_DB_USER / KEPLER_DB_PASSWORD / KEPLER_DB_CA_FILE

set -a; . .local/database.env; set +a
export MYSQL_PWD="$KEPLER_DB_PASSWORD"
timeout --kill-after=5s 60s mariadb \
  --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
  --user="$KEPLER_DB_USER" --database="$KEPLER_DB_NAME" \
  --ssl-ca="$KEPLER_DB_CA_FILE" --ssl-verify-server-cert \
  --batch --skip-column-names -e "<queries below>"
unset MYSQL_PWD
```

Queries:

```sql
SELECT CONCAT('identity_db=', DATABASE());
SELECT CONCAT('identity_user=', CURRENT_USER());
SELECT CONCAT('server_version=', VERSION());
SELECT CONCAT('name_is_kepler1007=', DATABASE() = 'kepler1007');
SHOW SESSION STATUS WHERE Variable_name IN ('Ssl_cipher','Ssl_version');
SELECT PRIVILEGE_TYPE FROM information_schema.SCHEMA_PRIVILEGES
 WHERE TABLE_SCHEMA='kepler1007' ORDER BY PRIVILEGE_TYPE;
SELECT PRIVILEGE_TYPE FROM information_schema.USER_PRIVILEGES
 ORDER BY PRIVILEGE_TYPE;
SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA='kepler1007';
```

## Actual results

| Check | Expected | Actual | Verdict |
|---|---|---|---|
| Connected database (R02) | exactly `kepler1007` | `identity_db=kepler1007`; `name_is_kepler1007=1` | PASS |
| Account identity (R02) | app account on 127.0.0.1 | `kepler1007_app@127.0.0.1` | PASS |
| Server version | record | `11.8.6-MariaDB-5ubuntu0.1 from Ubuntu` | recorded |
| TLS verification (R02) | enabled, verified | `Ssl_cipher=TLS_AES_256_GCM_SHA384`, `Ssl_version=TLSv1.3`; connection only established with `--ssl-verify-server-cert` against `KEPLER_DB_CA_FILE` | PASS |
| DDL / migration privileges (R03) | CREATE, ALTER, INDEX, REFERENCES (+ DML) present on `kepler1007` | schema privileges: ALTER, ALTER ROUTINE, CREATE, CREATE ROUTINE, CREATE TEMPORARY TABLES, CREATE VIEW, DELETE, DELETE HISTORY, DROP, EVENT, EXECUTE, INDEX, INSERT, LOCK TABLES, REFERENCES, SELECT, SHOW CREATE ROUTINE, SHOW VIEW, TRIGGER, UPDATE. Global privileges: `USAGE` only (no global grants) | PASS |
| Existing state (R04) | 0 tables expected | `existing_tables=0` | PASS — no STOP condition |

## Notes

- The owner's statement that the app account's privileges were updated after
  the Phase A DML-only finding is confirmed: full DDL set on `kepler1007.*`
  is present (including DROP and TRIGGER, which exceed the minimum needed;
  no privilege changes were made or are needed).
- No DDL/DML was executed by the pre-flight; only read-only
  `information_schema`/status queries.
- Next authorized DB action: apply V001–V003 via `kepler1007-schema-migrate`
  (register R05) after the harness/docs state is confirmed; the pre-flight
  empty-state gate is satisfied.