# Progressive benchmark evidence

| Workload | Mode | Result | Peak RSS |
|---|---|---|---|
| 101 clean rebuild | Real DB, complete pipeline | 14.82 s, exit 0 | 88,960 KiB |
| 1,000 clean rebuild | Real DB, complete pipeline, batch 64 | 17.34 s, exit 0; 899 synthetic systems / 15 batches | 88,864 KiB |
| 1,256→2,000 resume | Real DB, batch 7 | 2.02 s, exit 0; 744 systems / 107 batches | 15,352 KiB |
| 2,000→10,000 | Real DB, batch 64 | 10.11 s, exit 0; 8,000 systems / 125 batches | 15,320 KiB |
| Pure scale/collision test | Release, 10k digest plus 100k collision set | 0.58 s, exit 0 | 29,068 KiB |
| Server on 10k DB | Real DB, working set 256 | 0.12 s, exit 0 | 18,364 KiB |

After `ANALYZE TABLE`, expansion-related tables reported approximately: systems 1.59 MB data/0.48 MB index, generated-system ledger 1.59 MB data/1.15 MB index, and expansion-batch ledger 64 KiB data/16 KiB index. MariaDB `TABLE_ROWS` values are estimates, so exact row counts came from `COUNT(*)` (10,000 systems; 9,899 generated).

The generator retains at most the configured batch; the 29 MiB pure-test RSS includes the deliberate 100k collision sets and test process overhead, not an all-definition generator vector. No 100,000-system DB write and no 1,000,000-system generation was run. Linear extrapolation is not verification.
