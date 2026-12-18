# K1007-014B — Pure Generation Evidence

Status: Offline implementation evidence only. No database or production
acceptance is claimed here.

## Implementation under test

- `src/universe_generation/population.hpp/.cpp`: pure v2 output/config,
  canonical identity, deterministic domain-separated streams, binary S/P
  boundaries, bounded planet placement, physical-property proxies and
  reason-coded zero/rejection outcomes.
- `tests/test_synthetic_population.cpp`: permanent single/binary, primary
  preservation, stellar/planet ranges, orbit μ/period, S/P boundary,
  barycentric propagation, zero/maximum population, invalid-input and
  shuffled-order checks.
- `tests/test_synthetic_population_scale.cpp`: permanent streaming prefix
  digest checks at 101, 1,000, 10,000 and 100,000 generated systems, with
  batch-size invariance and bounded retained batch accounting.
- `src/sim/hierarchical_positions.cpp` and
  `tests/test_server_orbits.cpp`: barycenter-rooted binary hierarchy support.

## Focused scientific tests

Command:

```text
timeout --kill-after=5s 120s cmake --build build/debug --target kepler_validation_synthetic_population kepler_validation_server_orbits --parallel 2
timeout --kill-after=5s 180s ctest --test-dir build/debug -R '^(kepler_validation_synthetic_population|kepler_validation_server_orbits)$' --output-on-failure --timeout 120
timeout --kill-after=5s 60s ./build/debug/tests/kepler_validation_synthetic_population
```

Result: build exit 0; CTest exit 0, 2/2 passed (0.44 s); direct model exit 0,
47,231 checks and zero failures. The permanent tests
exercise:

- immutable v1 primary mass/radius/temperature and P2 supplemental metadata;
- deterministic same-input output and policy/seed/constant identity changes;
- single, S-type, P-type and binary-no-stable-zone architectures;
- component mass-ratio/separation/eccentricity/inclination, barycenter mass,
  common period, opposite eccentric-orbit phases and mass-weighted
  center-of-mass positions at 0, 2 years + 14 days + 23 minutes, and a long
  timestamp;
- planet counts 0, positive and 15; class mass/density/radius ranges; positive
  equilibrium-temperature proxies; parent existence; host-mass μ; Kepler
  period; orbital order; mutual-Hill and non-crossing clearance; S/P stability
  margins;
- negative/non-finite policy, primary and physical-constant inputs, malformed
  stable identity/hash, and a non-finite orbital candidate that is reason-coded
  rather than persisted.

The scientific model is explicitly P2. The tests do not establish astrophysical
population accuracy or long-term N-body stability.

## Scale and invariance execution

Commands:

```text
timeout --kill-after=30s 600s ctest --test-dir build/debug -R '^kepler_validation_synthetic_population_scale$' --output-on-failure --timeout 540
timeout --kill-after=30s 600s ./build/debug/tests/kepler_validation_synthetic_population_scale
```

The Debug CTest passed 1/1 in 80.93 s. Direct run exit 0 reported:

| Generated prefix | Batch size | SHA-256 |
|---:|---:|---|
| 101 | 64 | `c013046e6085398740b543823554919374e196221000475f85203348db6e1d13` |
| 1,000 | 64 | `c144fb259876dd52347f2f86448d6aa04adb37ac75d4b364f7656ba670ca6ed9` |
| 10,000 | 64 | `88b9fc629d451ee7696c54c9cbb6f25c889f6e9596d5ac9f168a5a081412233a` |
| 100,000 | 64 | `49da6eaf75af36b0efca19be39575a48e784c8fddbba22fc9dd3e6c8362392ee` |

The 1,000-system prefix digest matched for batch sizes 1, 7, 64 and 256:
`c144fb259876dd52347f2f86448d6aa04adb37ac75d4b364f7656ba670ca6ed9`.
Observed retained outputs never exceeded the configured batch size (maximum
256). The scale process reported peak RSS 8,260 KiB and 78.9488 s for the
100,000-system, batch-64 pass. These are one Debug run on this host, not a
million-system throughput claim.

No generated moon stage is included in this pure-system scale result. Target
growth and persistence are covered separately by live database acceptance and
the clean rebuild comparisons. The permanent pure test also evaluates 32
stable ordinals across eight asynchronous workers and compares the sorted
stable-key/hash outputs with sequential generation. The final direct Debug
test run exited 0 with 47,644 checks and zero failures, including the
cramped-orbit-space trim/exhaustion outcome and unique generated body-key
assertions.

The pure-system scale result does not establish database or moon throughput,
and does not claim million-system runtime or astrophysical calibration.
