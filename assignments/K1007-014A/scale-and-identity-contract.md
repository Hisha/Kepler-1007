# Scale and identity contract

- `target_system_count` means the requested total number of systems. Valid values are 1…1,000,000 in the generator; the rebuild requires at least the retained 101-system observed baseline. Default: 101.
- Systems 1…101 are the pinned observed fixture reconstructed from the retained NASA snapshot and existing decisions. Expansion never reselects or rewrites them.
- Systems 102…target are synthetic single-star systems. Stable key: `SYN-` plus seven-digit ordinal (the 1,000,000 form remains valid). Synthetic rows have generated provenance and no NASA source/catalog ID.
- Canonical content is a function only of stable key/ordinal, generator and policy versions, stable seed, and explicit physical constants/algorithm. Target total, batch size, SQL IDs, insertion order, clock and thread scheduling are excluded.
- `config_identity` hashes generator key/version, policy version and seed. Batch/target changes preserve it. Seed is validated in `[0, INT64_MAX]` for lossless installed-SDK persistence.
- Each batch is generated in ascending ordinal order, inserted in one transaction, then recorded in `universe_expansion_batches` and advanced in `universe_expansions` in the same commit. A crash before commit writes nothing; a crash after commit resumes at `completed_through + 1`.
- Identical reruns are no-ops. A changed seed/policy/config refuses before new system writes. Shrink is unsupported and fails clearly.
- SHA-256 canonical hashes plus unique stable-key/ordinal/seed constraints detect identity collisions. Invalid totals and operational batch sizes fail before database access.
- Current v1 procedural fill creates one generated star and no planets per synthetic system. Procedural binaries/planets are future policies and require a new version plus preservation tests; they must not silently reinterpret v1 systems.
- Runtime working-set size is independent of universe total. The server default is 256 systems and can be configured from 1 to 100,000 without changing database content.
