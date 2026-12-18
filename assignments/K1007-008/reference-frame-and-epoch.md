# K1007-008 Phase 2 — Reference frame, epoch, and time conventions

Assignment: `assignment.md` (REQ-008-003, REQ-008-004; register R012–R017).
Date: 2026-12-15.

Authority chain: K1007-006 `reference-frame-and-provenance.md` (§1–§3) and
`generation-rules.md` (R-CMP-OM1/W1/M0-1/M0-2/EP1/E1/E2/I1/I2) remain the
governing specifications. This document audits the *implementation* against
them, makes the frame/angle/state-vector contract explicit where the code
leaves it implicit (as REQ-008-003 requires), and defines the golden cases
for the Phase 3 tests. **No production code was changed in Phase 2.**

---

## 1. Frame model (R013, R014)

Three frame tags exist in the DTO (`src/generation/completion.hpp:39`):

```
enum class ReferenceFrame { NotApplicable, Sky, SystemPlane, UnspecifiedCompletion };
```

### 1.1 Sky frame (observational) — measured facts

Catalog `pl_orbincl` is the standard exoplanet inclination: the angle between
the orbit normal and the line of sight (i = 0° face-on, 90° edge-on/transit,
> 90° the retrograde-labeled branch of the same convention). Observed values
are stored **verbatim with frame tag `Sky`** (`completion.cpp:405-424`); the
6 reported values > 90° in the snapshot (up to 164.5°) are preserved as
reported, never relabeled.

**Kepler-1007 b (representative):** i = 89.94° means "nearly edge-on as seen
from Earth". It is **not** "nearly polar relative to the system plane" — that
conflation is exactly what K1007-006 owner decision R02 forbids, and the
implementation complies: the value passes through untouched
(`completion.cpp:410-414`), the provenance note states "never reinterpreted
as system-plane", and the frame tag is `Sky`.

### 1.2 System reference plane (game/dynamical) — design convention

Generated inclinations are drawn in the system-plane frame from the
configured bands (`completion.cpp:425-437`; bands `config.hpp:44-49`:
near_coplanar 90% [0,5), moderate 6% [5,40), polar 2% [85,95), retrograde
2% [90,180)). In this frame i = 90° genuinely means polar and i > 90°
retrograde — meanings that differ by frame and are disambiguated by the tag.

### 1.3 What is unknown (R014 — stated explicitly, never fabricated)

- The snapshot contains **no** stellar spin axis, no disk orientation, no
  mutual-inclination data, and **no** Ω/ω/M0/epoch columns (0/215 published —
  K1007-006 §2.2, re-confirmed against the pinned snapshot in Phase 1).
- Therefore the orientation of any system's plane relative to the sky is
  **unknown per system**. No code path converts between frames; none is
  permitted. Any claim of absolute 3D orientation from these elements would
  be fabricated and is out of contract.
- Consequence for consumers: a row mixes frames per element (observed
  sky-frame i + generated `unspecified-completion` Ω/ω + derived M0/epoch).
  The mix is recorded per element in provenance and must never be used as if
  all elements shared one frame (K1007-006 §1, §6).

## 2. Per-element contract (R012)

| Element | Source rule | Value semantics | Frame tag (code) |
|---|---|---|---|
| a | R-CMP-A1/A2/A3 | observed `pl_orbsmax`·AU→m, or Kepler III from P + host mass | NotApplicable (scalar) |
| e | R-CMP-E1/E2 | observed verbatim (incl. reported e=0 — an **observation**), or generated e=0 assumption | NotApplicable |
| i | R-CMP-I1/I2 | observed sky-frame verbatim, or seeded system-plane band draw | `Sky` / `SystemPlane` (`completion.cpp:418,432`) |
| Ω | R-CMP-OM1 | **always generated** uniform[0,360), seeded; ascending-node standard per Murray & Dermott 1999 | `UnspecifiedCompletion` (`completion.cpp:444`) |
| ω | R-CMP-W1 | generated uniform[0,360); canonical 0 when e is the generated assumption (R01) | `UnspecifiedCompletion` (`completion.cpp:458,466`) |
| M0 | R-CMP-M0-1/M0-2 | derived from reported Tperi (§4.3), else generated uniform[0,360) — "a period alone never determines absolute phase" | NotApplicable (scalar angle) |
| epoch | R-CMP-EP1 | `epoch_game_us = 0` for every row (`completion.cpp:169`) | NotApplicable |
| μ | R-CMP-MU1/MU2 | orbit inversion or G(M★+M_pl); cross-check flags never correct | NotApplicable |

The `unspecified-completion` tag is the honest record for Ω/ω: these angles
are *not* sky-frame observables (the source publishes none) and *not*
system-plane physical quantities — they are deterministic completions in an
undeclared frame, needed only to make the element set well-formed. They must
not be interpreted as physical node longitudes of the real system.

## 3. Right-handed frame and element→state-vector convention (R012)

**Audit finding:** no element→state-vector conversion exists anywhere in the
codebase (verified by grep over `src/`: no `state_vector`, `true_anomaly`,
`eccentric_anomaly`, position/velocity fields; `src/sim/fixed_step_runtime.hpp:20,45`
states orbital mechanics is a future extension point). The completion core
stores elements only. This document therefore **specifies** the convention
that the Phase 3 preview CLI adopts for any derived position display, and
that any future propagation slice must implement identically:

- **Handedness / axes:** right-handed Cartesian frame. Reference plane =
  the xy-plane; +z along the frame normal. Angles Ω, ω, and true anomaly ν
  are all measured **counterclockwise (positive)** in this right-handed
  convention (Murray & Dermott 1999, §2.2–2.4 standard construction).
- **Origin / parent:** the orbit's parent body (for planets: the host star /
  system barycenter per the `orbits` hierarchy; two-body relative orbit —
  the same approximation the μ cross-check uses; no third-body terms).
- **Construction (elements → position at time t):**
  1. Mean motion `n = +360°/P_days` (degrees per day, positive; the sign
     encodes prograde motion in the right-handed convention). Mean anomaly
     `M(t) = normalize360(M0 + n·(t − t_epoch))`, `t_epoch` = epoch.
  2. Solve Kepler's equation `M = E − e·sin E` for eccentric anomaly E
     (deterministic Newton–Raphson with fixed iteration cap; e = 0 → E = M).
  3. Perifocal position: `r = a(1 − e·cos E)`,
     `ν = atan2(√(1−e²)·sin E, cos E − e)`.
  4. Rotate perifocal → reference frame by `R_z(Ω)·R_x(i)·R_z(ω)` applied to
     the perifocal vector (standard 3-1-3 sequence).
- **Epoch:** all stored rows have `epoch_game_us = 0` (R-CMP-EP1), so M(t)
  is referred to game-time zero; the BJD mapping of §4.1 converts to
  astronomical time when needed.
- **Ranges enforced** (validator `src/db/orbit_rules.cpp:77-107`, applied to
  every draft at `completion.cpp:570-595`): a > 0 finite; 0 ≤ e < 1;
  0 ≤ i ≤ 180; Ω, ω, M0 ∈ [0, 360); epoch ≥ 0; μ > 0 finite.

This convention is a **design convention** (citation class), not a measured
fact; it is the standard two-body construction and introduces no new
information about real systems.

## 4. Epoch and time model (R016)

### 4.1 BJD anchor and game-time mapping

- Anchor `E0 = 2450000.0` BJD (`config.hpp:63-65`; owner-tunable OQ-4, no
  physical significance — K1007-006 §3.1).
- Forward: `epoch_game_us = llround((t_BJD − E0) · 86400 · 10⁶)`
  (`orbital_math.hpp:76-79`). Inverse: `t_BJD = E0 + epoch_game_us /
  (86400·10⁶)` (`orbital_math.hpp:82-87`). Exact linear map; `llround` is
  the only rounding (≤ 0.5 µs, monotone, invertible within rounding).
- All 213 drafts carry `epoch_game_us = 0` (`completion.cpp:169`, set even
  on failure paths) ⟺ every stored M0 refers to t_BJD = E0.

### 4.2 Timescale ambiguity — flagged, not hidden (R016)

The catalog's BJD values are barycentric-corrected day counts on the TDB
family; the game clock is a plain day count, **not** a relativistic timescale
(K1007-006 §3.1: "the convention treats it as a plain day offset from E0 …
recorded as an assumption, not hidden"). Concretely:

- The TDB−UTC/TT offset (tens of seconds historically, growing) and the
  barycentric correction (up to ~±500 s for Earth-orbit observers) are
  **ignored** by the linear map. For phase purposes at P ≳ days this is a
  sub-degree effect only for ultra-short periods; it is a convention-level
  approximation, documented here as the assignment requires.
- **Finding:** the ambiguity is real but benign for the read-only preview;
  it becomes material only if a future slice introduces absolute dating —
  that assignment owns the fix (K1007-006 §3.1 explicitly defers it). No
  code change is warranted now (R011/R015 discipline).

### 4.3 Tperi handling and M0 derivation

- A phase anchor exists **iff** `pl_orbtper` is reported and finite
  (`completion.cpp:477-480`). 77/215 rows have Tperi in the snapshot
  (measured in Phase 1; matches K1007-006 §3.2's 77/215).
- `M0 = 360·frac((E0 − Tperi)/P_days)` normalized to [0,360)
  (`orbital_math.hpp:93-98`; `completion.cpp:481-483`). Exact for the
  two-body problem: mean anomaly is linear in time and Tperi is the M = 0
  passage. Sign: the formula runs the orbit **backwards** from Tperi to E0
  (E0 < Tperi for all 77 rows → negative argument → frac handles it).
- Tperi uncertainty propagates to phase: `σ_M0 = 360·σ_Tperi/P` recorded as
  `uncertainty_kind = "propagated_from_tperi_sigma"`
  (`completion.cpp:496-501`). If `σ_Tperi > 0.5·P`
  (`tperi_low_quality_fraction`, `config.hpp:84`) the row is flagged
  `low_quality_tperi` — value preserved (exactly 1 row: BD+15 2375 b,
  σ = 700 d).
- **Phase when absent (R-CMP-M0-2):** Tperi not reported → M0 is a seeded
  uniform[0,360) draw labeled `Generated` (`completion.cpp:511-520`); no
  derivation is attempted (a period alone never determines absolute phase).
  Kepler-1007 b is this case (Tperi not reported ⇒ generated M0).

### 4.4 Circular conventions and angle normalization

- **Observed e = 0 is an observation** (R-CMP-E2): preserved verbatim with
  its own provenance ("a reported e=0 is an observation, not the circular
  assumption", `completion.cpp:377-392`). Its ω is still an unconstrained
  generated element (no ω column exists).
- **Generated e = 0 assumption** (R-CMP-E1) ⇒ canonical ω = 0
  (`config.canonical_omega_deg`, `completion.cpp:454-461`); phase is carried
  by Ω + M0 (mean longitude). The two e=0 cases are provenance-distinct.
- **Angle normalization:** Ω, ω, M0 are normalized to [0,360) via
  `normalize_angle_deg` (`orbital_math.hpp:30-41`, fmod + fold guard).
  Generation already produces values in range, so the post-assembly guard
  (`completion.cpp:544-557`) flags any activation as a bug — it never fires
  silently. Inclination is deliberately **not** wrapped (legal range
  [0,180], validator-enforced).
- **Mean-motion sign/units:** n = +360°/P (deg/day, positive) per §3; the
  codebase stores no mean-motion field today (elements only), so the sign
  convention is contractual, stated here for the preview and future slices.

## 5. DTO semantics audit (R015)

Candidate incompatibilities checked against the DTO
(`src/generation/completion.hpp:94-133`) and their consumers:

| # | Candidate issue | Verdict |
|---|---|---|
| 1 | `epoch_game_us` int64 vs validator `>= 0` | consistent — always 0, set on all paths (`completion.cpp:169`) |
| 2 | Observed i > 90° (up to 164.5°) vs "inclination" intuition | consistent — validator allows [0,180]; sky-frame branch preserved verbatim by design (R02) |
| 3 | Mixed frames within one row (Sky i + UnspecifiedCompletion Ω/ω) | consistent by design — per-element provenance records it (K1007-006 §2.2); DTO supports it via `elements[8]` |
| 4 | Observed vs generated e=0 conflation risk | consistent — distinct provenance notes + classes (R-CMP-E2 vs E1) |
| 5 | `mu_source` strings vs schema vocabulary | consistent — `derived_from_relative_orbit` / `derived_from_parent_mass` (+ `host_mass_unavailable` on excluded hosts, never a draft) |
| 6 | `elements` empty on non-Completed drafts | consistent — "no fabricated provenance for missing data" (`completion.hpp:117-119`) |

**Finding: no incompatible DTO semantics found; no correction made or
needed.** No silent reinterpretation occurred or was required. (The
Phase 1 μ audit reached the same conclusion for the μ chain: `scientific-audit.md` §3.5.)

## 6. Golden cases and round-trip checks (R017 — definitions for Phase 3 tests)

Permanent tests (Phase 3, `tests/`) must assert:

1. **Round-trip time map:** for E0 = 2450000.0:
   `epoch_game_us_to_bjd(bjd_to_epoch_game_us(t, E0), E0) == t` within
   1 µs-equivalent for representative t (e.g. t = E0 → 0; t = E0 + 1 d →
   86 400 000 000 µs; t = 2450000.5 → 43 200 000 000 µs). Exact integer
   cases must round-trip bit-exactly.
2. **M0 from Tperi (golden, real snapshot data):** 11 Com b —
   Tperi = 2454519.4, P = 323.21 d ⇒ M0 = 360·frac((2450000 − 2454519.4)/323.21)
   = **6.170601157…°** (computed in Phase 1 from the pinned snapshot;
   σ_Tperi = 1.5 d ⇒ σ_M0 = 360·1.5/323.21 = 1.6707…°).
3. **Kepler-1007 b element golden:** i = 89.94° preserved verbatim with
   frame `Sky`; e = 0 with class `Observed` (not Generated); Ω ∈ [0,360)
   frame `UnspecifiedCompletion`; ω drawn (e is observed 0, so canonical-ω
   does **not** apply); M0 class `Generated`; epoch_game_us = 0;
   μ = 7.2834028426e19 m³/s² with `mu_crosscheck_mismatch` flag (rel 0.2482).
4. **Angle normalization guard:** inputs like 360.0, −90.0, 720.5 normalize
   to [0,360); the completion guard flag must not fire on pipeline output
   (assert zero `normalization_guard:*` flags in the 213-draft run).
5. **low_quality_tperi golden:** BD+15 2375 b flagged (σ_Tperi = 700 d >
   0.5·153.22 d), value preserved; exactly one such flag in the run.
6. **Validator ranges:** e = 1, i = 181, a ≤ 0, μ ≤ 0 all Blocked with
   `element_validation` reason (negative paths).

## 7. Citation classes (R032)

**Measured facts:** snapshot column inventory (no Ω/ω/M0/epoch columns,
0/215); 77/215 Tperi-reported rows; per-row values above (all from the
pinned K1007-004 snapshot).

**Design conventions (this project):** E0 = 2450000.0 anchor; linear
BJD↔game-time map treating BJD as a plain day offset (timescale subtleties
deferred); right-handed 3-1-3 state-vector construction with positive
counterclockwise angles (standard Murray & Dermott 1999 form, adopted as
project contract); canonical ω = 0 for generated circular assumption;
uniform[0,360) completion draws for unknown Ω/ω/M0; band policy for
generated inclinations.

**Literature:** Murray & Dermott, *Solar System Dynamics* (1999) —
ascending-node convention and element construction; Kepler's third law and
the linear-in-time mean anomaly (standard two-body results, also cited in
K1007-003 §6.4 / K1007-006 generation-rules §5.4).