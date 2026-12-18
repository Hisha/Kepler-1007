# Final verification evidence

- Debug full CTest: 18/18 passed, 47.77 s.
- Release full CTest: 18/18 passed, 6.82 s.
- Release integration build with live/schema flags: 20/20 passed, 8.71 s; real schema test 2.08 s.
- `tests/live-db-constraints.sh`: 33 passed, 0 failed; log `live-db-constraints.log`.
- Real 10k server bounded startup: exit 0; 256 systems, 1,088 bodies, 828 orbits, one bounded tick.
- V001–V009 hashes and NASA/activation/review pins remained unchanged. V010 SHA-256: `9456e4da56f9be656991f1820af30749f9264d599de45eb81207fc36a7984a7c`.
- Negative package discovery, invalid total/seed, interrupted apply, idempotent rerun, policy mismatch, database constraints and bounded-loader tests all returned the expected statuses.
- Final hygiene/status/hash/credential audit is recorded in `assignment-progress.md`; nothing staged or committed.
