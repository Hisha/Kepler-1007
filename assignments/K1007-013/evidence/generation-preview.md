# K1007-013 — Phase 1 generation preview evidence

Date: 2026-12-16. Assignment: `assignments/K1007-013/assignment.md`
(REQ-013-002 preview validation, REQ-013-003 determinism, offline subset of
REQ-013-005). All commands run from the repository root; exit codes observed.

## 1. Toolchain and build

- Debug build `build/debug` (GCC 15.2.0, CMake 4.2.3):
  `cmake --build build/debug -j` — exit 0 after completing the interrupted
  `std::ostream*` conversion in `src/moons/moon_preview_tool.cpp` and fixing
  two incorrect independent checks (see §5).
- `kepler_validation_moons`: PASS, 1215 checks, exit 0.
- Full Debug CTest `ctest --test-dir build/debug --output-on-failure`:
  **16/16 passed**, 46.17 s, exit 0 (15 baseline tests + new
  `kepler_validation_moons`).

## 2. Input extraction (read-only, real database)

Planet inputs extracted from the existing local `kepler1007` DB at
`127.0.0.1` via `mariadb --batch --skip-column-names` (credentials via
`MYSQL_PWD` from `.local/database.env`, never printed). The extraction is a
single SELECT joining `celestial_bodies` (type_key='planet') with `systems`,
LEFT JOIN `orbits`, LEFT JOIN parent body; columns exactly per the preview
tool input contract (14 tab-separated columns, NULL convention); sorted by
the deterministic natural key (system `internal_designation`, planet
`local_designation`). Query retained verbatim below for the Phase 4 rebuild
stage (which embeds it in `tests/rebuild-dev-db.sh`).

```sql
SELECT
    s.internal_designation,
    p.local_designation,
    IF(o.body_id IS NOT NULL, 1, 0),
    IF(p.mass_kg IS NOT NULL, 1, 0),
    IFNULL(p.mass_kg, 'NULL'),
    IF(p.radius_m IS NOT NULL, 1, 0),
    IFNULL(p.radius_m, 'NULL'),
    IF(par.mass_kg IS NOT NULL, 1, 0),
    IFNULL(par.mass_kg, 'NULL'),
    IF(par.type_key = 'star', 1, 0),
    IFNULL(o.semi_major_axis_m, 'NULL'),
    IFNULL(o.eccentricity, 'NULL'),
    IFNULL(o.mu_m3_s2, 'NULL'),
    IFNULL(o.epoch_game_us, 'NULL')
FROM celestial_bodies p
JOIN systems s ON s.system_id = p.system_id
LEFT JOIN orbits o ON o.body_id = p.body_id
LEFT JOIN celestial_bodies par ON par.body_id = o.parent_body_id
WHERE p.type_key = 'planet'
ORDER BY s.internal_designation, p.local_designation;
```

Result: 215 rows (all planets), every row exactly 14 fields, 0 structural
errors. Consistent with preflight: 211 rows with active orbits, 4 without.

## 3. Preview runs (default non-mutating behavior)

Commands (Debug build; Release exercised in Phase 4):

```
./build/debug/src/kepler1007-moon-preview \
    --planets <dump> --moons-out <moons.tsv> --outcomes-out <outcomes.tsv>
```

- Run 1: exit 0. Run 2 (fresh process): exit 0.
- `cmp` moons dumps: **byte-identical**. Outcomes dumps: **byte-identical**.
  Human summaries (stderr): **byte-identical**.

### Run identity (pinned)

- `generator_key=moon-populate`, `algorithm_version=0.1.0`,
  `policy_version=k1007-moons-v1`
- `seed=322947788855` (0x4B31303037, "K1007")
- `config_identity=bff014d0a1ebd4ddfec80a313e07a268cf63c8692573d9d2f1febf88899039a1`
- constants: G=6.6743e-11, earth_mass_kg=5.9722e+24 (V001-seeded values)
- `batch_hash=a17bfaedfabb123e2e887652eac2bf8da17f8df40273cea2bc2e63a8c58a4a31`
  (sha256 over the canonical per-moon texts, policy §6)

### Population results (215 planets considered)

| Decision | Count |
|---|---|
| moons_generated | 144 |
| zero_moons | 43 |
| skipped | 28 |

- **Total moons: 617** across 88 of 101 systems (13 systems have only
  zero-moon/skipped planets).
- Skip reasons: `no_stable_slot=24` (close-in worlds whose periapsis Roche
  clearance does not fit inside 0.35·Hill — e.g. 51 Peg b, HD 40307 b,
  Barnard b/c/d, L 98-59 b, K2-138 b/c; physically defensible: no stable
  moon slot exists), `parent_not_activated=4` (the two deferred circumbinary
  drafts and the two never-drafted excluded planets — REQ-013-002: never
  generate for unbound/excluded/deferred planets).
- Per-band moon totals: giant 499, super_earth 92, neptunian 25, rocky 1.
- Per-planet moon-count histogram (count → planets): 0→71, 1→28, 2→21, 3→26,
  4→11, 5→15, 6→10, 7→10, 8→8, 9→5, 10→4, 11→2, 12→3, 13→1. Max per planet
  13 (HD 181433 d) — within the giant cap of 20; no fabricated counts.
- Top systems by moons: HD 191939 (21), 47 UMa (21), 2MASS
  J19383260+4603591 (20), HD 181433 (19), BD+20 2457 (14).
- Warnings on generated moons: `parent_radius_assumed` on 73 moons (P2
  assumed-radius tier for radius-NULL planets), `large_satellite_exception`
  on 35 moons, plus the unconditional `density_assumed`,
  `inclination_plane_assumed`, `synthetic_phase` on all 617.
- Notes: `trimmed_to_fit_stability` recorded on 35 planets (stability trim,
  never crammed/padded, policy §5).

### Independent physical checks (tool, exit 4 gate)

13,223 checks run, **0 violations**: outcome ordering, decision/band/seed/
hash identity consistency, band caps, q-band membership and
large-satellite flag coherence, positivity/finiteness, e/i bounds, angle
ranges, μ = G(M_p+M_m), Kepler III period coherence, Roche clearance, Hill
outer bound, moon-smaller-than-parent, epoch inheritance, per-moon seed
derivation, ladder monotonicity, contiguous designations, sibling
non-crossing, warning-code order/content, hash shapes.

## 4. Negative paths (actual exit codes)

| Case | Exit |
|---|---|
| no arguments (usage) | 2 |
| unreadable planets dump | 3 |
| row with wrong field count | 3 |
| empty planets dump | 3 |

## 5. Defects found and corrected during this validation

Both were defects in the preview tool's *independent checks*, not in the
pure core (the core matches the design of record; corrected against
`moon-generation-policy.md` §5/§6 and the core contract):

1. **Interrupted edit recovered**: the previous session's switch to an
   `std::ostream* moons_out` was half-applied; the dump loop still
   referenced the removed `moons_stream`. Completed
   (`(*moons_out) << ...`, `moons_out->flush()`, `if (!*moons_out)`).
2. **Band-index check unsigned wraparound**: `static_cast<std::size_t>(-1)`
   failed the range check for legitimately band-less early skips (the 4
   `parent_not_activated` planets). Fixed to allow `-1` (documented
   no-band outcome) while still rejecting out-of-range indices.
3. **Ladder-order check contradicted the core contract**: the tool required
   the first surviving moon's `ladder_index == 0`, but the core (and policy
   §5/§6) allow retry-budget gaps at any slot, including slot 0 (observed:
   Kepler-32 c retains ladder indices 1 and 2). Fixed to assert only the
   sound invariant: strictly ascending ladder indices among survivors.

After the corrections: two consecutive runs exit 0 with byte-identical
outputs; full Debug CTest 16/16.

## 6. Determinism coverage

- Double-run byte equality: this document §3 (real 215-planet input).
- Shuffled-input invariance, changed-config/seed identity change, and
  byte-equivalence across repeated in-process runs: permanent tests in
  `tests/test_moons.cpp` (`kepler_validation_moons`, 1215 checks).
- No clock, environment, row-ID or SQL-order dependence in the core
  (REQ-013-003; core header contract).

## 7. Conclusion

Phase 1 preview validation complete: the deterministic pure core produces a
physically constrained, reproducible population (617 moons over 144 planets,
0–13 per planet, defensible skips with reason codes) from the real 215-planet
baseline, with fail-closed negative paths. Proceed to Phase 2 (V009 additive
schema + guarded real-DB apply).
