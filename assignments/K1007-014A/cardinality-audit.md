# Cardinality audit

## Findings and dispositions

| Finding | Classification | Evidence / correction |
|---|---|---|
| `src/catalog/catalog_tool.cpp:83,216` production `kTargetSystemCount = 101` | Architectural blocker if treated as the universe generator | Preserved as the observed development fixture; new expansion CLI supplies the total-count contract and procedural fill. |
| `src/catalog/selection.hpp:86-89` target default | Configurable operational default | Internal function was already parameterized. It is not used to redefine the pinned observed baseline during expansion. |
| `src/catalog/importer.cpp:683` loops the retained selection inside the importer transaction | Performance risk / blocker for million-count procedural fill | Kept for fixed 101 observed initialization; large procedural fill uses bounded V010 batches (`universe_apply.cpp:184`). |
| `Universe` vectors/maps plus unbounded queries formerly at `src/server/universe_loader.cpp:102,196,319` | Architectural blocker | Server now supplies `universe.max_loaded_systems` (`server_config.cpp:111`); body/orbit queries carry the resulting indexed system-ID boundary. |
| BIGINT UNSIGNED system/body/run keys | Legitimate capacity | Far beyond 1,000,000. Generator seed is deliberately restricted to `INT64_MAX` because the installed SDK adapter fails closed above signed result range. |
| `systems.internal_designation VARCHAR(32)` | Legitimate capacity | `SYN-1000000` fits. Stable namespace has a unique index. |
| `celestial_bodies.local_designation VARCHAR(64)` | Legitimate capacity | `SYN-1000000-A` fits. Uniqueness is scoped per system. |
| Auto-increment row IDs | Performance/identity risk | Never used in canonical identity or seed derivation. V010 maps stable key/ordinal/hash to storage ID. |
| Generation run uniqueness `(key, version, seed)` | Legitimate but policy-sensitive | V010 verifies policy/config identity before resume and refuses mismatch. |
| Moon maxima 20 and existing planet design ranges | Legitimate science/game fixtures | Per-system body limits, unrelated to universe system count. No asteroid limits were changed or implemented. |
| SQL `LIMIT` added to server | Bounded working-set control | Owner-configured 1…100,000; not a universe cap. |
| Tier caps A=10/B=20/C=10 | Legitimate observed-selection science fixture | Applies only to pinned 101 observed selection, not synthetic expansion. |
| `std::size_t` target arguments | Platform risk | Public total is parsed/stored as `uint64_t`; validated ≤1,000,000 before narrowing batch sizes. |
| Snapshot has finite eligible hosts | Legitimate source limitation | Synthetic systems never receive NASA catalog IDs or catalog provenance. |

Search included `101`, `100`, `LIMIT`, `OFFSET`, target/count options, ID widths, seeds, hashes, unique keys, array/vector reservations, migrations, rebuild scripts and test fixtures. Matches in completed evidence and tick-count tests were unrelated historical facts, not caps.
