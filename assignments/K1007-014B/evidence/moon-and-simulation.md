# K1007-014B — Moon and Simulation Evidence

Date: 2026-12-17

Database: only local pre-LIVE `kepler1007` (MariaDB 11.8.6), left at the clean
1,101-system rebuild. No credentials were printed.

## Moon-generation composition and live result

Generated-moon completion reuses the existing K1007-013 pure moon engine from
`src/moons/`; it does not introduce a competing generator. The V2 adapter maps
generated planet mass/radius, host mass, active parent orbit, epoch, μ, and
hierarchy into the existing moon input. Unsupported binary-parent cases are
skipped with a reason instead of treating a binary component as a single-star
host.

The final clean target-1,101 database reports:

| Result | Count |
|---|---:|
| V2-completed systems | 1,000 |
| Synthetic single-star systems | 869 |
| S-type binaries / P-type binaries | 78 / 53 |
| Generated planets | 5,653 |
| Systems with zero generated planets | 12 |
| Generated moons | 5,922 |
| Valid zero-moon planet outcomes | 2,376 |
| Skipped planet outcomes | 478 |

Moon skips comprise 444 `host_hierarchy_ambiguous` and 34 `no_stable_slot`
outcomes. The remaining 2,799 planet outcomes generated 5,922 moons. Every
generated moon has a persisted parent-relative orbit/provenance record and
versioned run/system/batch completion state. Run ledgers are completed through
ordinal 1,101; 16 population batches and 16 moon batches were committed.

The pre-existing 617 observed-parent moons remain unchanged. The live
`tests/live-synthetic-population.sh` acceptance compared the protected observed
system/body, catalog-observation, observed orbit, moon entry/outcome/warning,
orbit-solution and provenance snapshot byte-for-byte before and after V2
population and moon applies. Its SHA-256 was
`2c95032f19565211da2a3747a8f418bf20d902fc5d1c2e804012f1d2480b03c1`.

The ordered first-1,000 V2 population+moon canonical hash prefix (ordinals
102–1,101) was byte-identical across target expansion from 1,101 to 1,102:
`e8b892b5e6f0798d37a756058e836da42a2aaee44754a5f4cff13c09bcb8cc5c`.

Pure K1007-013 moon tests in Debug, Release and integration CTest cover
configuration/input failure paths, zero and maximum counts, rocky/giant
population behavior, Roche periapsis, Hill outer limits, sibling non-crossing,
mass/radius and μ/period coherence, inherited epoch, determinism, changed
identity, shuffled input and seed uniqueness. The final clean DB reports 6,539
lunar orbits total: 617 observed and 5,922 generated.

## Hierarchical simulation and propagation

The existing hierarchical position pipeline composes moon-relative positions
with their parent planets and binary-component offsets with the barycenter
hierarchy. Existing model tests cover binary center-of-mass motion, star/planet/
moon chains, finite output, deterministic positions, and invalid epochs/μ.

The full stable-ID hierarchy generated from the final clean 1,101-system
rebuild contains 12,665 active orbits. The Release
`kepler1007-orbit-positions --hierarchical` CLI propagated all rows at:

| Game time (μs) | Result | Output SHA-256 |
|---:|---|---|
| `0` | exit 0; 12,665 positions | `e9f8e651568929b2f22142fed8f84c7352ab8ca43179c7234e68107113c0705d` |
| `64282980000000` (2 years + 14 days + 23 minutes) | exit 0; 12,665 positions | `d70f37bbdf93817e8ad73c6e7c3e945b7921fafa2d4d10595f32bf47010ea82a` |
| `-1` | exit 0; 12,665 positions | `2df4e0131b5538f187ed21025f43ed692c36799d53fd0d60a4c5bf8beec22327` |
| `9223372036854775806` (`INT64_MAX - 1`) | exit 0; 12,665 positions | `8dbc72394c800fd55c6899e66d34b01a89b05200ab5b8ce88a8133ad157aee24` |

The required assignment uptime output matches the two prior clean-rebuild
outputs byte-for-byte. A temporary copy with the first orbit epoch changed to
1, evaluated at `INT64_MIN`, failed closed with exit 3 and the diagnostic
`game time is out of range for the orbit epoch`. No rows from this isolated
negative probe were applied to the database.

Dedicated-server smoke evidence from the first byte-equivalent clean rebuild:

```text
kepler1007-server: universe loaded (systems=256, bodies=2985, stars=275,
  planets=1113, orbits=2725, max_loaded_systems=256, tick_rate_hz=20,
  bounded_ticks=1)
kepler1007-server: startup complete
kepler1007-server: final stats (ticks=1, simulated_time_ms=50, step_ms=50,
  skipped_ticks=0)
```

This confirms bounded loading (256 of 1,101 systems), not eager loading of the
whole universe. The orbit model is deterministic two-body Keplerian propagation
with conservative synthetic stability filters; it is not N-body integration
and does not establish long-term astrophysical accuracy.
