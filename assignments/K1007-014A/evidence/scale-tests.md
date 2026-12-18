# Scale-test evidence

- Permanent test `kepler_validation_universe_scalability`: 20/20 checks; 10,000 digest `dd32440d4e3a91f4ad4c9a74d7faed3356711b247775197a3a668ee39c5d8f5a` for batch sizes 1, 7 and 64.
- Shared ordinals are byte-identical between targets 1,000 and 10,000. Config identity is unchanged by target, batch, or fault-injection settings.
- Reversed iteration sorted by ordinal reproduces the same digest.
- Interrupted/resumed pure stream equals uninterrupted stream.
- 99,899 definitions (ordinals 102…100,000) produced 99,899 distinct stable keys, seeds and canonical hashes.
- Invalid 0 and 1,000,001 totals and a seed above `INT64_MAX` reject with diagnostics. A 1,000,000 preview succeeds without generating the universe.
- Real DB fault: committed through ordinal 1,256, process exit 5, ledger and systems both 1,256. Resume with batch size 7 reached 2,000; identical rerun wrote zero. Policy v2 mismatch exited 5 with no write.
- Fresh 1,000-system hashes for the entire systems/body sections (`1a69807f…`, `b9a9bb24…`) match the same 1,000-system prefix after growth to 10,000.
- Catalog observations, eligibility, solutions, element provenance, warnings, apply entries and active-orbit section hashes are identical before and after expansion.
- Server working-set test permanently asserts `LIMIT`/system-bound body/orbit queries. Real 10,000-system startup loaded 256 systems, 1,088 bodies and 828 relevant orbits.
