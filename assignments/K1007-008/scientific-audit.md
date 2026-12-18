# K1007-008 Phase 1 — Scientific audit of the μ cross-check

Assignment: `assignment.md` (REQ-008-001, REQ-008-002; register R005–R011,
R030, R032). Date: 2026-12-15.

**Bottom line:** the 21 `mu_crosscheck_mismatch` flags reported by K1007-007
are reproduced exactly and are **not implementation defects**. They are
catalog-data discrepancies between two independently derived estimates of the
gravitational parameter, produced by the deliberately record-only design
(R-CMP-MU1 cross-check: "flagged never corrected"). No formula, unit, or
rounding defect was found. **No corrections were made** (R011): the pinned
snapshot is read-only, no source code was changed in Phase 1, and every flag
still preserves its underlying values.

---

## 1. Method and inputs (read-only)

- Input: the pinned snapshot `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
  (gz sha256 `6a049dd7…3ea49e3`, 1085150 B; uncompressed sha256
  `0ce2537e…59f7f956a42c`, 15296268 B — re-verified live in Phase 0, see
  `evidence/preflight.md` §2). Decompressed to `/tmp/opencode/` (outside the
  repository); the repository copy was never touched.
- Probe: `evidence/scripts/mu_inventory_probe.cpp` — a scratch evidence
  program compiled **outside** the repo tree against the unmodified pure core
  (`src/generation/`, `src/catalog/`, `src/db/orbit_rules.cpp`). It replays
  the exact K1007-007 pipeline (snapshot → parse → normalize → select →
  eligibility → completion) with the same pinned constants as
  `tests/test_snapshot_generation.cpp` and emits a 35-column per-draft
  inventory: `evidence/mu-inventory.csv`.
- Classifier: `evidence/scripts/classify_mu_mismatches.py` — mixed-source
  reflink analysis plus reported-σ propagation; outputs
  `evidence/mu-classification.md` / `.json`.
- No database, no network, no writes to any pinned artifact.

## 2. Reproduction of the reported counts (R005, R006)

K1007-007 `evidence/verification.md` §3 reported `flags total=22
mu_mismatch=21 low_quality_tperi=1` over 213 drafts. Measured independently
from the snapshot bytes (not assumed):

| Quantity | K1007-007 claim | K1007-008 measurement | Match |
|---|---|---|---|
| Drafts | 213 | 213 (`completed` in inventory) | ✓ |
| Uncompleted / Blocked | 0 | 0 | ✓ |
| μ from relative orbit (R-CMP-MU1 applicable: a **and** P observed) | — | 180 | — |
| μ from parent mass (R-CMP-MU2 selected) | — | 33 | — |
| `mu_crosscheck_mismatch` flags | 21 | **21** | ✓ |
| `low_quality_tperi` flags | 1 | 1 (BD+15 2375 b: σ(Tperi)=700 d > 0.5·P) | ✓ |

The inventory CSV additionally carries the two EXCLUDED host rows
(`2MASS J11011926-7732383`, `2MASS J16262785-2625152` — host mass not
reported; `mu_source=host_mass_unavailable`, never substituted) for context;
they are not drafts. All 21 flagged relative differences lie in
[0.1012, 3.4111] — every one strictly above the 0.10 tolerance, none near
the boundary in a way that suggests threshold sensitivity.

## 3. Formula and unit audit (R008)

### 3.1 The two μ estimators

| Estimator | Formula | Code | Units |
|---|---|---|---|
| μ₁ (R-CMP-MU1) | `4π²·a³/P²` | `src/generation/orbital_math.hpp:45-50` (`mu_from_relative_orbit`) | a in m, P in s → m³·s⁻² |
| μ₂ (R-CMP-MU2) | `G·(M★ + M_pl)` | `src/generation/orbital_math.hpp:53-56` (`mu_from_parent_mass`) | masses in kg, G in m³·kg⁻¹·s⁻² → m³·s⁻² |
| Cross-check | `rel = |μ₁ − μ₂| / μ₂` | `src/generation/completion.cpp:333-334` | dimensionless |
| Flag | `rel > 0.10` (strict `>`) | `src/generation/completion.cpp:335-342`; tolerance `src/generation/config.hpp:80` | — |

Both formulas are the exact two-body forms of Kepler's third law
(K1007-006 `generation-rules.md` §5.4; K1007-003 §6.4 rule 1). μ₁ needs no
mass at all (pure orbit inversion); μ₂ needs the catalog masses. The
cross-check only runs when a and P are observed **and** the planet mass is
reported (R-CMP-MU2 note, `completion.cpp:327-329`), i.e. exactly the 21
candidates come from the 180 MU1 drafts whose planet mass is published.

### 3.2 Unit conversions

| Conversion | Factor | Code | Status |
|---|---|---|---|
| AU → m | 1.495978707e11 (IAU 2012, exact) | `completion.cpp:244` via `constants.astronomical_unit_m` | ✓ correct |
| days → s | 86400 (SI-exact) | `orbital_math.hpp:21` (`kSecondsPerDay`), used at `completion.cpp:277,297,316` | ✓ correct |
| M☉ → kg | 1.98847e30 (seeded) | `completion.cpp:209` via `constants.units.solar_mass_kg` | ✓ consistent with seed |
| M⊕ → kg | 5.9722e24 (seeded) | `completion.cpp:217` via `constants.units.earth_mass_kg` | ✓ consistent with seed |
| G | 6.67430e-11 m³·kg⁻¹·s⁻² (CODATA 2018) | injected via `GenerationConstants` (`config.hpp:185-189`) | ✓ consistent with seed |

Constants are **injected, never hardcoded** in the pure core
(`config.hpp:182-184`); the seeded values live in `migrations/V001__foundation.sql:16-31`
and are reproduced verbatim by the test harness
(`tests/test_snapshot_generation.cpp:149-160`) and the probe. Dimensional
check: `[4π²·a³/P²] = m³/s²`; `[G·M] = (m³·kg⁻¹·s⁻²)·kg = m³/s²` — the two
estimators are dimensionally identical, so the relative difference is
well-defined.

### 3.3 Two-body assumption and mass conventions

- μ₂ assumes the catalog `st_mass` is the **entire central mass** and the
  orbit is a two-body relative orbit. This fails for circumbinary systems
  (see §6) — a physical-catalog limitation, not a code defect.
- `pl_bmasse` is used **as published** — for radial-velocity planets this is
  M·sin i, a lower bound; the code never inflates it (R-CMP-MU2,
  `completion.cpp:201-202, 360-366`). This biases μ₂ *low* by a small amount
  for RV hosts (planet mass ≪ stellar mass, so the bias is ≲1% in practice),
  which works *against* the observed μ₁ > μ₂ pattern in most flagged cases
  and therefore cannot explain the flags.
- Reported e=0 is preserved as an observation, never confused with the
  generated circular assumption (R-CMP-E2, `completion.cpp:377-403`).

### 3.4 Rounding

No intermediate rounding exists in the pipeline: a, P, masses are converted
once (multiplication only), μ is computed in `double`, and the flag comparison
is a single strict `>` against 0.10 (`completion.cpp:335`). No truncation,
no formatting-before-comparison. The only rounding in the module is
`llround` in the BJD↔game-time mapping (`orbital_math.hpp:76-79`), which is
downstream of μ and irrelevant to the cross-check. **No rounding defect
found.**

### 3.5 Audit conclusion

Formulas, unit conversions, dimensional consistency, and rounding are all
correct. The 21 flags are data-level discrepancies faithfully recorded by the
record-only cross-check.

## 4. Same-orbit / mixed-source findings (R009)

The cross-check implicitly assumes the observed `a` and `P` describe the
**same orbit**. NASA's `pscomppars` table does not guarantee this: each field
carries its own `*_reflink` source citation, and flagged systems frequently
mix publications.

Reflink inspection (full detail in `evidence/mu-classification.md` §"Reflink
detail"):

- **7 of 21** flagged planets mix source publications across the four inputs
  (st_mass / pl_orbsmax / pl_orbper / pl_bmasse): HD 145675 c, 2MASS
  J19383260+4603591 b, HD 125595 b, HD 160691 c, HIP 41378 d, HIP 41378 e,
  Kepler-1007 b.
- **Kepler-1007 b** (the assignment's representative system): P and M★ from
  Morton et al. 2016, a from the Q1–Q17 DR25 KOI Table, M_pl a *calculated
  value* — three different provenances. Its own flag (rel = 0.248) is a
  mixed-source case.
- The remaining **14 of 21** are single-source (all four reflinks identical),
  so for those the same-orbit assumption holds within one publication.

**Finding:** for the 7 mixed-source cases the catalog alone cannot establish
that `a` and `P` refer to the same orbit or the same system interpretation;
combining them is *not defensible as a measurement*, and the cross-check is
right to flag rather than correct. Whether the discrepancy is a genuine
physical tension or a source-heterogeneity artifact is **not resolvable from
the pinned snapshot** (would require the cited primary papers — out of scope,
no downloads authorized). This is recorded as a limitation (§8), not a defect.

## 5. Uncertainty propagation and the 10% threshold (R010)

### 5.1 Propagation from reported uncertainties

For μ₁ = 4π²a³/P² (independent a, P):

    σ(μ₁)/μ₁ = sqrt( (3·σa/a)² + (2·σP/P)² )

For μ₂ = G(M★ + M_pl) (independent masses, exact in absolute kg):

    σ(μ₂) = sqrt( (σ_M★·kg/M☉)² + (σ_Mpl·kg/M⊕)² ) · (kg per M☉+M⊕ total) / (M★+M_pl)

Combined relative uncertainty of the difference (independent quantities):

    σ_rel = sqrt( (σ(μ₁)/μ₁)² + (σ(μ₂)/μ₂)² )

Consistency test: `rel_diff ≤ 2·σ_rel`. Computed for all 21 planets
(`evidence/scripts/classify_mu_mismatches.py`; numbers in
`evidence/mu-classification.md`). Caveat: several flagged planets have **no
reported σ(a)** (err1 absent or 0 — e.g. Kepler-1007 b, Kepler-32 b/c,
BD-48 738, HD 125595, BD-10 3166), so for those the combined test is
incomplete from reported sigmas alone; this is stated per-planet in the
notes column rather than papered over.

### 5.2 Is the 10% threshold justified?

The 0.10 tolerance (`config.hpp:80`) is a **conservative recording
tripwire**, not a statistical boundary:

- 8 of 21 flags are fully consistent within the reported 2σ band — i.e. the
  threshold fires on data that published uncertainties already explain. A
  statistically calibrated threshold would not flag these; the 10% rule does.
  That is acceptable *because the flag never modifies values* — it only
  forces disclosure.
- Conversely, 3 of 21 flags (Kepler-32 b at 2.1σ, Kepler-32 c at 13.8σ,
  BD-10 3166 b at 3.2σ host-mass tension) sit **outside** the reported
  sigmas and would remain flagged under any 2σ-style rule.
- Lowering or raising the threshold would silently reinterpret the record;
  per R011 no threshold adjustment is proposed. The threshold is fit for its
  stated purpose (record-and-disclose), and the classification below tells
  the reader which flags carry real scientific tension.

**Verdict:** the threshold is physically conservative and statistically
crude, but harmless-by-design given record-only semantics; no change
recommended or made.

## 6. Per-planet classification (R010, R030)

Categories (assignment R010; one sub-split of "explainable catalog mismatch"
added because the mechanism differs and is catalog-internal evidence):

1. `consistent_within_uncertainty` — 8
2. `explainable_catalog_mismatch_mixed_sources` — 7
3. `explainable_catalog_mismatch_binary_host` — 3 (st_mass is not the full
   central mass: multi-star/circumbinary hosts, sy_snum > 1 in the catalog)
4. `unresolved` — 3

No planet classified as an implementation defect. Full calculations, σ
propagation, M_enc(μ₁) = μ₁/(G·M☉), and reflinks: `evidence/mu-classification.md`
(table) and `.json` (machine-readable). Summary:

| Planet | rel.diff | Classification | One-line rationale |
|---|---|---|---|
| 11 UMi b | 0.358 | consistent_within_uncertainty | within 2σ (0.566); σ(M★)=0.69 M☉ dominates |
| HD 145675 c | 3.411 | mixed_sources | a (Bardalez) vs P (Feng 2022); also within combined 2σ |
| 16 Cyg B b | 0.115 | consistent_within_uncertainty | within 2σ (0.131); sy_snum=3 noted |
| 2MASS J19383260+4603591 b | 0.308 | mixed_sources | a (Baran 2015) vs P/M★ (Esmer 2022); sy_snum=2 |
| BD+03 2562 b | 0.101 | consistent_within_uncertainty | within 2σ (0.635) |
| BD+14 4559 b | 0.783 | consistent_within_uncertainty | within 2σ (1.398); σ(M★)/M★ = 67% |
| BD+48 738 b | 0.168 | consistent_within_uncertainty | within 2σ (1.054); σ(a) not reported |
| BD+48 740 b | 0.118 | consistent_within_uncertainty | within 2σ (0.460) |
| BD-10 3166 b | 0.523 | **unresolved** | M_enc=0.70 vs M★=1.47±0.24 (3.2σ); σ(a)=0 reported — cannot be reconciled from reported sigmas |
| BD-13 2130 b | 0.438 | consistent_within_uncertainty | within 2σ (1.448); σ(M★)=1.47 M☉ huge |
| BD-14 3065 b | 0.440 | binary_host | M_enc=2.05 vs M★=1.41±0.05 (12.5σ); sy_snum=3 — circumbinary |
| BEBOP-3 b | 0.239 | binary_host | M_enc=1.34 vs M★=1.083±0.026 (10.0σ); sy_snum=2 — known circumbinary (BEBOP survey) |
| BEBOP-4 AB b | 0.257 | binary_host | M_enc=1.93 vs M★=1.507±0.152 (2.6σ); designation "AB b" names the pair as orbit center |
| CFBDSIR J145829+101343 b | 0.250 | consistent_within_uncertainty | within 2σ (1.443); planetary-mass host |
| HD 125595 b | 1.428 | mixed_sources | M_pl from Kiefer 2021 vs orbit from STASSUN; within combined 2σ (1.663) |
| HD 160691 c | 0.453 | mixed_sources | a (McCarthy 2004) vs P/M★ (Benedict 2022) |
| HIP 41378 d | 1.260 | mixed_sources | a/M★ (Lund 2019) vs P/M_pl (Grouffal 2026) |
| HIP 41378 e | 0.777 | mixed_sources | same split as d; within combined 2σ |
| **Kepler-1007 b** | **0.248** | **mixed_sources** | a = KOI DR25 table vs P/M★ = Morton 2016, M_pl calculated; representative system, carried into Phase 3 tests |
| Kepler-32 b | 0.180 | **unresolved** | 2.1σ host-mass tension; σ(a) not reported; needs ~7.3% σ(a) to reconcile — not reported |
| Kepler-32 c | 1.187 | **unresolved** | 13.8σ tension; needs ~18.1% σ(a) to reconcile — not reported |

The 3 `unresolved` cases are genuine catalog tensions (orbit-implied central
mass inconsistent with the published stellar mass beyond reported sigmas, in
single-source systems). They are preserved as flagged; resolving them would
require re-deriving a from the primary literature, which is out of scope and
prohibited (no downloads, no snapshot modification).

## 7. Corrections: none made (R011)

- Phase 1 touched **no production code**: `git status` shows only additions
  under `assignments/K1007-008/` (this audit, evidence, scripts). The
  pre-existing `tests/CMakeLists.txt` modification is K1007-007 work,
  preserved.
- No input value, tolerance, or flag semantics was adjusted. The 21 flags
  remain exactly as K1007-007 produced them.
- No correction is *proposed*: the flags are correct recordings of catalog
  heterogeneity. Any future "correction" (e.g. preferring μ₁ over μ₂ — which
  the pipeline already does by R-CMP-MU1 priority) would need its own owner
  authorization, physical rationale, before/after evidence, and regression
  tests; this audit finds the current priority chain scientifically
  appropriate (orbit-based μ is measurement-direct; mass-based μ inherits
  stellar-evolution model uncertainty).

## 8. Limitations and unresolved scientific choices

1. **Same-orbit assumption unverifiable for 7 mixed-source systems** (§4):
   resolvable only from primary papers (out of scope).
2. **3 unresolved tensions** (BD-10 3166 b, Kepler-32 b, Kepler-32 c): real
   catalog inconsistencies between orbit-implied and published stellar masses;
   flagged, preserved, not resolvable offline.
3. **Missing σ(a)** on several flagged planets limits the formal 2σ test;
   documented per-planet rather than assumed away.
4. **M·sin i convention**: μ₂ uses published M·sin i for RV planets (never
   inflated); small systematic bias direction documented in §3.3.
5. Binary-host classification uses catalog-internal evidence (sy_snum,
   designation, M_enc excess) — strong but not a direct literature check
   (BEBOP-3/4 are known circumbinary systems from the BEBOP survey; noted as
   external corroboration, not fetched).

## 9. Citations and fact/convention classes (R032)

**Measured facts (from pinned snapshot / literature):**
- Kepler's third law two-body forms μ = 4π²a³/P² and μ = G(M★+M_pl)
  (standard celestial mechanics; K1007-003 §6.4, K1007-006 generation-rules §5.4).
- G = 6.67430e-11 m³·kg⁻¹·s⁻² (CODATA 2018); AU = 1.495978707e11 m (IAU
  2012 exact); 1 d = 86400 s (SI exact).
- Per-planet a, P, σ, masses, reflinks: the pinned K1007-004 snapshot itself.

**Design conventions (project decisions, not measurements):**
- The 0.10 relative-difference tripwire and strict `>` comparison
  (`config.hpp:80`, `completion.cpp:335`).
- Record-only flag semantics ("flagged never corrected", R-CMP-MU1).
- μ priority MU1 → MU2 (`completion.cpp:311-367`).
- M·sin i used as published, never inflated (R-CMP-MU2).
- Classification categories and the binary-host sub-split introduced by this
  audit (documented here, §6).

**External corroboration (not fetched; literature knowledge, marked as such):**
- BEBOP-3 and BEBOP-4 AB are circumbinary planets of binary hosts (BEBOP
  survey, 2025 discoveries); consistent with sy_snum=2 and the M_enc excess.
- Kepler-32 is a Kepler multisystem; the c-tension suggests the catalog `a`
  for c may predate later dynamical mass measurements. Recorded as hypothesis
  only.