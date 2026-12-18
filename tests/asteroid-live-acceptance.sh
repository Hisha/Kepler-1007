#!/usr/bin/env bash
# K1007-014: opt-in real MariaDB apply/runtime acceptance. This test is
# deliberately restricted to the existing local pre-LIVE kepler1007 database.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

if [ "$#" -lt 1 ] || [ ! -x "$1" ]; then
    echo "asteroid live acceptance requires an executable test binary" >&2
    exit 2
fi
TEST_BINARY="$1"
shift
[ -f ".local/database.env" ] || {
    echo "asteroid live acceptance: .local/database.env is missing" >&2
    exit 2
}

set -a
# shellcheck disable=SC1091
. ./.local/database.env
set +a

[ "${KEPLER_DB_NAME:-}" = "kepler1007" ] || {
    echo "asteroid live acceptance: refusing non-kepler1007 database" >&2
    exit 2
}
[ "${KEPLER_DB_HOST:-}" = "127.0.0.1" ] || {
    echo "asteroid live acceptance: refusing non-loopback database host" >&2
    exit 2
}

timeout --kill-after=5s 600s "$TEST_BINARY" "$@"
