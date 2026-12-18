# Rebuild and expansion evidence

- Clean 101 rebuild run 1: exit 0, 14.82 s. Run 2 log: `rebuild-101-run-2.log`, exit 0.
- Run-2 dump: `rebuild-101-run-2-dump.txt`. Every scientific section hash matches `pre-change-scientific-dump.txt`; schema/count sections differ only because V010 is present.
- Clean configured 1,000 rebuild: `rebuild-1000.log`, exit 0, 899 synthetic systems, 15 batches, peak batch 64. Dump: `rebuild-1000-dump.txt`.
- Original science remained: catalog observations hash `4ce59964…`, solutions `7a1c9120…`, element provenance `2f2ccfc…`, warnings `46d6fb43…`, active orbits `9818f66c…`.
- Incremental 1,000→2,000 included two injected interruptions; checkpoint/system counts remained equal. Resume and idempotent rerun passed; mismatched policy refused.
- Incremental 2,000→10,000 completed. Final exact counts: 10,000 systems, 9,899 generated mappings, 828 unchanged orbits, zero `K1007-TEST-*` system fixtures.
- The final development database intentionally remains at the largest real-DB tested scale (10,000) and is reproducible from the retained inputs plus the configured rebuild command.
