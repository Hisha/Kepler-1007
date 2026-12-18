# Generation dependency map

## Implemented pipeline

| Stage | Entry point and input | Scope / memory | Persistence and expansion behavior |
|---|---|---|---|
| NASA acquisition/cache | `kepler1007-catalog acquire`; TAP query → pinned CSV/meta | Whole fixed snapshot (15.3 MB), not proportional to configured universe | Cache-first, checksum-verified; no network during rebuild. |
| Observed selection | `catalog::select_systems`; pinned snapshot | Whole fixed snapshot; parameterized internally, production baseline fixed at 101 | Reserved Kepler-1007 plus deterministic A/B/C/D selection. The retained observed baseline is not reselected on expansion. |
| Catalog import | `kepler1007-catalog import --import` | All 101 selected observed systems in one transaction | Empty-database initializer only. Creates 101 systems, 101 stars, 215 observed planets and 7,679 observations. |
| Orbit completion | `generation::{eligibility,completion}` via orbit preview/apply | Whole fixed observed snapshot; 213 planet drafts | Target-count-independent system/body subseeds; gated transactional persistence. |
| Activation | `kepler1007-orbit-activate` | 213 retained decisions | Replays 211 active planet orbits; two circumbinary cases remain deferred. |
| Moon generation | `kepler1007-moon-apply` | 215 observed planets; fixed baseline scope | Replays 617 deterministic moons. Synthetic expansion currently creates no planets, so moon content is unchanged. |
| Synthetic expansion | `kepler1007-universe-expand`; `KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT` in rebuild | Batches of 1–4,096 definitions; default 64 | Ordinals 102…target; one generated star/system. V010 ledger commits each batch and checkpoint atomically; rerun resumes or no-ops. |
| Rebuild | `tests/rebuild-dev-db.sh` | Fixed observed stages, then bounded expansion | Recreates only local `kepler1007`; default 101. Target/batch are owner-configurable through environment. |
| Dedicated server | `kepler1007-server`; `universe.max_loaded_systems` | Bounded prefix working set, default 256 | SELECT-only. Systems, bodies and orbits are bounded by loaded system IDs; no all-universe requirement. |

## Capability boundaries

- Synthetic single-star generation is implemented. Procedural planets and procedural binary-star systems are not implemented and are not claimed.
- Observed binaries remain catalog facts; the two known incomplete circumbinary bindings remain deferred.
- The stable expansion namespace is independent of database surrogate IDs. SQL IDs remain storage-local references only.
- NASA snapshot parsing remains whole-snapshot, but its memory is fixed by the retained source and does not grow with configured synthetic count.
