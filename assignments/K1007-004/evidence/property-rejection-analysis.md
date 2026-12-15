# K1007-004 corrective review — property rejection analysis (151 → 32)

Date: 2026-12-14. Scope: corrective review task 2 (analysis of the 151
property rejections recorded by the live import). Inputs: pinned snapshot
`build/catalog-cache/pscomppars-k1007-004.csv` (retrieved
`20261214T211546Z`, 6477 rows, sha256
`0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`),
offline reproduction harness over the pure catalog sources (no DB, no
network), and the fixed implementation. No live DB import was executed as
part of this analysis.

## 1. Totals

| State | Property rejections | Distinct hosts | Selection rejections |
|---|---|---|---|
| Original (as imported, 2026-12-14) | **151** | 56 | 241 (incl. 23 R4) |
| After corrective fixes | **32** | 19 | 218 (R4 gone) |

The 151 original rejections are fully reproduced offline from the pinned
snapshot by the unmodified code (`orig-property-rejections.tsv` in the
review workspace), confirming the live ledger was not a transient DB
artifact.

## 2. Original 151 — counts by source column and reason

| Source column | Count | Reason(s) emitted | Mechanism |
|---|---|---|---|
| `st_lum` | 100 | `malformed_number` / detail `out_of_bounds` (×2 per system) | **Implementation defect**: 50 systems × double rejection |
| `disc_year` | 38 | `inconsistent_system_parameter` (×1) + `malformed_number` with detail `inconsistent_system_parameter` (×1) | Genuine per-planet inconsistency, **double-counted and mislabelled** |
| `disc_facility` | 10 | `inconsistent_system_parameter` / detail `value differs across planet rows` | Correct single rejection |
| `discoverymethod` | 3 | `inconsistent_system_parameter` / detail `value differs across planet rows` | Correct single rejection |

By reason: `malformed_number` 119 (= 100 st_lum + 19 mislabelled disc_year
second rejections), `inconsistent_system_parameter` 32.

### 2.1 Root cause A — `st_lum` unit misread (100 of 151)

`st_lum` in `pscomppars` is **log₁₀(L/L☉)**, not a linear solar
luminosity. Decisive evidence from the snapshot itself:

- 3371 of 6147 non-empty values are negative (range −6.09 … 3.8); a linear
  reading cannot be negative.
- Stefan–Boltzmann consistency check over 6138 rows with both `st_lum` and
  `st_teff`/`st_rad`: median |st_lum − SB| = **0.028 dex** under the log₁₀
  reading vs 0.863 under a linear reading.

The registered sanity bounds had `lo = 0`, so every negative value was
rejected twice (redundant explicit pre-check plus `emit_numeric`), and the
45 accepted positive values were converted with a **linear** multiply
(`st_lum × solar_luminosity_w`) instead of `10^st_lum × solar_luminosity_w`.

**Fixes (code, not validation weakening):**

- bounds corrected to `[−20, 20]` (still enforced; snapshot range −6.09…3.8
  sits comfortably inside);
- body conversion is now `10^st_lum × solar_luminosity_w`
  (`convert_log10_luminosity_to_w`; the linear converter was removed);
- `st_lumerr1/2` bounds tightened to ±40 dex to stay coherent with dex
  semantics (observed max |err| = 1.43);
- double rejection removed — `emit_numeric` is the single rejection site.

Result: all 50 negative-`st_lum` systems accepted, **0 st_lum rejections**.
Kepler-1007's actual value (−0.56838 ≈ 0.27 L☉) is now accepted and
converts correctly.

### 2.2 Root cause B — double rejection + mislabelled reason (disc_year)

For system-scoped parameters that differ across a host's planet rows, the
old code rejected twice: once from the explicit consistency pre-check
(reason `inconsistent_system_parameter`, detail `system parameter differs
across planet rows`) and once from `emit_numeric`, which mislabelled the
same bad value as `malformed_number` with detail
`inconsistent_system_parameter`. The underlying data conflict is **real**
(see §4) — only the double-count and mislabelling were defects.

**Fix:** redundant explicit pre-check rejects removed for every affected
column (`st_mass`, `st_rad`, `st_lum`, `st_teff`, `pl_bmasse`, `pl_rade`,
`sy_snum`, `sy_pnum`, `ra`, `dec`, `sy_dist`, `sy_plx`, `disc_year`,
`st_met`); `emit_numeric` is the single rejection site and preserves the
accurate reason for `consistent()`-produced invalid values. Validation
strength is unchanged — each genuinely bad property is still rejected,
now exactly once.

### 2.3 Not defects — `pl_orbper` bound (latent, not in the 151)

`pl_orbper` upper bound 1e8 d would wrongly reject genuine wide-imaging
companions (COCONUTS-2 b: 4.02e8 d, err1 4.7e8 d — published values).
COCONUTS-2 A was never selected, so this defect is latent (0 of the 151).
Bound widened to 1e12 d (err1/err2 likewise); still enforced.

## 3. Kepler-1007 / Kepler-1007 b

- **Kepler-1007 (host)**: contributed 2 of the original 151 — the
  `st_lum` double rejection (value −0.56838, `out_of_bounds`). After the
  fix it has **zero** property rejections; `luminosity_w` converts to
  10^−0.56838 × 3.828e26 W.
- **Kepler-1007 b (planet)**: no rejections before or after (its rows are
  complete for all registered columns).

## 4. Post-fix 32 — full breakdown (genuine inconsistencies)

All 32 are `inconsistent_system_parameter`, one per host per column, across
**19 hosts**. They are per-planet discovery metadata that genuinely
conflicts within a host class — the owner-approved system-scoped model
(D-CONSTRAINTS) stores `disc_year`/`disc_facility`/`discoverymethod` once
per system, so conflicting values are rejected fail-closed rather than
guessed. Representative source values (snapshot, verbatim):

| Host | Column(s) | Conflicting source values |
|---|---|---|
| 47 UMa | disc_year | 1996 / 2001 / 2009 (b/c/d) |
| 75 Cet | disc_year | 2012 / 2023 |
| HD 176986 | disc_year | 2017 / 2017 / 2026 |
| HD 23472 | disc_year | 2019×2 / 2022×3 |
| HD 40307 | disc_year | 2009×3 / 2013×2 |
| K2-138 | disc_year | 2017×5 / 2021 |
| K2-268 | disc_year | 2018×2 / 2021×3 |
| Kepler-102 | disc_year | 2014×4 / 2013 |
| Kepler-32 | disc_year | 2011×2 / 2012×3 |
| 14 Her | disc_year, disc_facility | 2002 Keck / 2021 Multiple Observatories (merged catalog: `HD 145675 c`) |
| 2MASS J19383260+4603591 | disc_year, disc_facility | 2015 Kepler / 2022 Multiple Observatories (merged catalog: `Kepler-451 c/d`) |
| 7 CMa | disc_year, disc_facility | 2011 AAT / 2019 Multiple Observatories |
| BD-11 4672 | disc_year, disc_facility | 2014 La Silla / 2020 Roque de los Muchachos |
| Barnard's star | disc_year, disc_facility | 2024 Paranal / 2025 Gemini×3 |
| HD 108236 | disc_year, disc_facility | 2020 TESS×3 / 2021 CHEOPS / 2021 TESS (TOI-1233.01) |
| HD 160691 | disc_year, disc_facility | 2000/2004 AAT / 2004/2006 La Silla |
| HD 191939 | disc_year, disc_facility, discoverymethod | 2020 TESS Transit×3 / 2022 Keck+RV×2 / 2022 Multiple+RV |
| HIP 41378 | disc_year, disc_facility, discoverymethod | 2016 K2 Transit×5 / 2025 Keck RV |
| L 98-59 | disc_year, disc_facility, discoverymethod | 2019 TESS Transit×3 / 2021+2025 RV |

Two sub-categories: (a) **multi-epoch discoveries** (a later planet in the
same system found years later by a different instrument — e.g. 47 UMa,
HD 191939, L 98-59); (b) **merged catalogs** (the same physical system
carries planet designations from two catalogs with different discovery
metadata — 14 Her / HD 145675, 2MASS J19383260+4603591 / Kepler-451).

## 5. Availability of original values (provenance)

- **Cached snapshot**: every raw value of every row remains available in
  the pinned snapshot CSV (sha256 above). It is the immutable source of
  truth; re-running `plan`/`import` from it reproduces everything
  deterministically.
- **`catalog_observations`**: accepted properties are stored verbatim with
  their raw values and units (e.g. `st_lum` keeps the raw log₁₀ value and
  unit `solar_luminosity` — the conversion only affects the body field
  `luminosity_w`). Rejected properties produce **no** observation row by
  design (NULL ≠ 0); the rejection ledger records host/property/reason.
  The raw conflicting values are therefore still recoverable from the
  snapshot, never lost.
- No schema change was needed to preserve provenance; the fix relies on
  the existing snapshot + ledger design.

## 6. Legitimacy per category and recommended actions

| Category | Legitimate validation? | Data loss? | Recommended action |
|---|---|---|---|
| `st_lum` ×100 | **No** — implementation defect (unit misread, wrong bounds, double rejection) | No (values never left the snapshot; body field was NULL) | **Done**: bounds + log₁₀ conversion + dedup, regression tests. DB `luminosity_w` for imported stars is wrong → re-import required (owner approval; NOT executed) |
| `disc_year` double-count | Data conflict real; double-count + mislabel were defects | No | **Done**: single rejection with accurate reason |
| `disc_year`/`disc_facility`/`discoverymethod` conflicts (32) | **Yes** — correct fail-closed behavior for the owner-approved system-scoped model | No (raw values in snapshot; system still imported with the other properties) | **Owner decision** among: (a) keep fail-closed (recommended — deterministic, no guessing); (b) deterministic first-discovery adoption rule; (c) per-planet observation rows (schema change). No unilateral change made |
| `pl_orbper` bound (latent) | **No** — bound too tight for published wide-orbit companions | None yet (0 rejections observed) | **Done**: widened to 1e12 d, still enforced |

Validation was **not** weakened to cut counts: bounds remain enforced
(st_lum [−20,20], st_lumerr ±40 dex, pl_orbper ≤ 1e12 d), sign rules
unchanged, inconsistency fail-closed behavior unchanged. The count drop
151 → 32 comes from (i) accepting genuinely valid log₁₀ values and (ii)
counting each genuinely bad property exactly once.

## 7. Verification

- Regression tests added/updated in `tests/test_catalog.cpp`: negative
  `st_lum` accepted + `10^x` conversion + raw value preserved; exactly-one
  rejection per bad property (malformed and inconsistent cases); reason
  preservation for `consistent()`-produced invalid values; new bounds
  accepted/rejected at edges; log₁₀ luminosity conversion unit tests.
- Debug and Release builds: CTest 6/6 passed in both configurations
  (`timeout --kill-after=5s 300s ctest --output-on-failure`).
- Offline harness over the pinned snapshot: 151 → 32 property rejections,
  selection rejections 241 → 218 (exactly the 23 R4 rows), 0 normalize
  failures, still exactly 101 selected systems.
