# K1007-009 — Time, frame, and orbital-mathematics compatibility (REQ-009-005)

This document carries forward K1007-008's exact documented conventions
(`reference-frame-and-epoch.md`, `scientific-audit.md`) and the K1007-006
frame/time authorities, maps them onto the proposed storage
(`persistence-contracts.md`), and flags every DTO↔storage mismatch instead
of silently redefining it.

## 1. Frame model — carried forward verbatim

From K1007-008 `reference-frame-and-epoch.md` §1 (audited against
`completion.cpp` there; re-verified against `completion.hpp:39` here):

- Three frame tags in the DTO: `NotApplicable`, `Sky`, `SystemPlane`,
  `UnspecifiedCompletion` (`completion.hpp:39` — note the header comment
  lists four; `NotApplicable` is the fourth token, emitted as `n/a`).
- **Sky frame**: catalog `pl_orbincl` is the line-of-sight inclination;
  stored **verbatim** with tag `Sky`; the 6 snapshot values > 90° (up to
  164.5°) preserved as reported; Kepler-1007 b's 89.94° is "nearly edge-on
  from Earth", **never** "nearly polar in the system plane" (R02).
- **System plane**: generated inclinations drawn from config bands
  (near_coplanar 90% [0,5), moderate 6% [5,40), polar 2% [85,95),
  retrograde 2% [90,180) — `config.hpp:44-49`), tag `SystemPlane`.
- **No frame conversion exists and none is permitted** (K1007-008 §1.3):
  the snapshot has no stellar spin axis / disk orientation / mutual
  inclination data and 0/215 Ω/ω/M0/epoch columns; per-system plane
  orientation relative to the sky is unknown. A persisted row therefore
  **mixes frames per element**; consumers must read the frame per element
  from provenance, never assume one frame per row.
- `UnspecifiedCompletion` is the honest tag for Ω/ω completions: not sky
  observables, not system-plane physical quantities; never to be interpreted
  as physical node longitudes.

**Storage mapping**: frames live **only** in
`orbit_element_provenance.reference_frame` (ENUM extended with `n/a` —
mismatch M1 below). `orbit_solutions`/`orbits` element columns carry no
frame column, by design: adding one would invite the single-frame reading
the model forbids.

**Synthetic planes/Ω never as measured sky orientation** (REQ-009-004):
guaranteed by (a) the frame ENUM, (b) the per-element provenance shape
CHECKs, (c) optional strict CHECK `reference_frame='sky' ⇒
element_key='inclination_deg'` (owner decision OD-5), (d) future tests
(`verification-plan.md` T-14/T-15).

## 2. Right-handed convention and reference parent — carried forward

From K1007-008 §3 (design convention, citation class — not a measured
fact):

- Right-handed Cartesian frame; reference plane xy; +z frame normal;
  Ω, ω, ν all positive counter-clockwise (Murray & Dermott 1999 §2.2–2.4).
- **Origin/parent = the orbit's parent body** (`orbits.parent_body_id`;
  two-body relative orbit, same approximation the μ cross-check uses; no
  third-body terms). Planets orbit the host star or system barycenter per
  the R1 hierarchy matrix (`orbit_rules.hpp`).
- Construction: n = +360°/P_days; M(t) = normalize360(M₀ + n·(t − t_epoch));
  Kepler equation via Newton–Raphson (fixed iteration cap; e=0 ⇒ E=M);
  r = a(1 − e·cos E); ν = atan2(√(1−e²)·sin E, cos E − e); perifocal →
  reference by R_z(Ω)·R_x(i)·R_z(ω) (3-1-3).
- Enforced ranges (validator `orbit_rules.cpp:77-107`, applied to every
  draft): a > 0 finite; 0 ≤ e < 1; 0 ≤ i ≤ 180; Ω, ω, M0 ∈ [0, 360);
  epoch ≥ 0; μ > 0 finite — identical to the `orbits` CHECK constraints
  quoted in `current-state-inventory.md` §1.3, and mirrored in the proposed
  `orbit_solutions` CHECKs (§12.1).

## 3. Angle normalization and phase provenance

- All angles stored normalized to [0, 360) (Ω/ω/M0) — the `frac`/
  `normalize360` helpers in `orbital_math.hpp` run before any output; the
  `orbits` CHECKs make a violation a hard DB failure, and the proposed
  solution-layer CHECKs mirror it.
- **Phase provenance**: M0 is `derived` from Tperi (R-CMP-M0-1) **iff**
  Tperi is Observed + finite + P available + convention accepted;
  otherwise `generated` (R-CMP-M0-2, seeded uniform). **"A period alone
  never determines absolute phase"** (K1007-007 contracts §4.3; K1007-008
  §2) — no storage design may imply otherwise: the proposed schema records
  M0's class and inputs per element, and there is no path by which a period
  value alone produces a stored phase.
- Observed e=0 (an observation, e.g. 14 And b, 55 Cnc B b/c) and generated
  e=0 + canonical ω=0 (1RXS J160929.1-210524 b) remain distinct provenance
  classes in storage (K1007-008 §5).

## 4. BJD time scale, anchor, and `epoch_game_us`

From K1007-008 §4 (unchanged authorities):

- Anchor **E0 = 2450000.0 BJD**, config constant (`config.hpp:63-65`),
  owner-tunable (OQ-4), no physical significance. It is **not** stored in
  the database; it is part of `config_identity` (run parameters,
  `persistence-contracts.md` §6), so a changed anchor is a new run by
  construction.
- Forward: `epoch_game_us = llround((t_BJD − E0) · 86400 · 10⁶)`
  (`orbital_math.hpp:76-79`). Inverse:
  `t_BJD = E0 + epoch_game_us / (86400·10⁶)` (`orbital_math.hpp:82-87`).
- `llround` is the only rounding: ≤ 0.5 µs, monotone, invertible within
  rounding. Storage type BIGINT (signed) matches the DTO `int64` and the
  `orbits.epoch_game_us BIGINT` CHECK ≥ 0.
- All 213 current drafts carry `epoch_game_us = 0` (R-CMP-EP1) ⟺ every
  stored M0 refers to t_BJD = E0.
- **Timescale ambiguity (flagged, not hidden)**: catalog BJD values are
  TDB-family barycentric-corrected day counts; the game clock is a plain day
  count. The TDB−TT offset and barycentric correction (up to ~±500 s) are
  ignored by the linear map; benign for preview, material only if a future
  slice introduces absolute dating — that assignment owns the fix
  (K1007-006 §3.1 deferral; K1007-008 §4.2). The proposed storage does not
  resolve or hide this: it stores the same linear-map integer.

## 5. Conversion/storage precision and round-trip requirements

- **Elements**: DOUBLE columns (IEEE-754 binary64) — identical type to
  `orbits` and to the DTO `double`. The canonical-text contract uses
  shortest-round-trip `std::format` doubles (K1007-007 contracts §4.4),
  which round-trip exactly through binary64. Requirement: any future
  store/reader path must use shortest-round-trip serialization in both
  directions; a `%.17g`-style lossy format is forbidden.
- **Bit-identity limitation (carried forward, K1007-008 §8.1)**: FP
  bit-identity is guaranteed within a platform/toolchain, not across; the
  determinism contract is byte-identity on the same platform. Storage adds
  no new rounding beyond what the DTO already holds (values are written
  as-is).
- **Epoch round-trip**: exact linear map; the K1007-008 golden tests
  (exact integer + quarter-day cases, 1e-9 bound) are the standing
  acceptance; future permanent tests must re-run them against persisted
  values (`verification-plan.md` T-19).
- **No inference of absolute phase from period alone** (§3) is restated as
  a storage-contract rule: any consumer that needs P for propagation must
  either derive P = 2π·√(a³/μ) from the stored (a, μ) pair or receive P
  through an explicitly documented channel — never fabricate it from a
  period column that does not exist (see M5).

## 6. How future analytical propagation consumes persisted data (design note, NOT implemented)

No dynamics code exists: K1007-008 §3/§5 grep-verified there is no
element→state-vector conversion anywhere in `src/` (no `state_vector`,
`true_anomaly`, `eccentric_anomaly`; `src/sim/fixed_step_runtime.hpp:20,45`
marks orbital mechanics a future extension point). The consumption contract
for that future slice is therefore:

1. Read the element set + μ + `epoch_game_us` from the applied row
   (`orbits`, authoritative for gameplay) **and** the frame tags from
   `orbit_element_provenance`;
2. refuse to propagate a row whose i provenance is not understood (sky vs
   system-plane) without an explicit frame-handling decision — propagation
   across frames requires the orientation data that does not exist (§1);
3. derive P = 2π·√(a³/μ) (two-body; consistent with the μ semantics of
   R-CMP-MU1/MU2) or use a run-recorded derived P if the future design
   chooses to persist it;
4. implement the §2 construction identically (same handedness, same
   3-1-3, same Newton–Raphson cap) so preview and propagation agree;
5. treat `epoch_game_us = 0` rows as referred to game-time zero /
   t_BJD = E0.

This section claims **no implementation**; it fixes the read contract so a
future slice cannot silently redefine the conventions.

## 7. Reference-parent semantics

- `orbits.parent_body_id` (FK RESTRICT, CHECK ≠ body) + R1/R2/R3/R4
  validator rules define the hierarchy; μ semantics are always
  "central mass of the parent system" (G(M★+M_pl) two-body approximation).
- The proposed solution layer stores no parent (it is decided at apply time
  by hierarchy rules), except through `applied_body_id` → the applied
  `orbits.parent_body_id`. This keeps draft rows hierarchy-agnostic (a
  planet draft is valid regardless of which stellar/barycenter body it will
  attach to) and avoids duplicating hierarchy state.
- Multi-star (binary-host) caveat: μ cross-checks on `sy_snum ≥ 2` hosts
  carry warning class `binary_host` (COH-5); storage records the warning,
  not a corrected mass.

## 8. DTO ↔ proposed-storage mismatches (flagged, not silently redefined)

| ID | Mismatch | Disposition |
|---|---|---|
| M1 | K1007-006 §6.3 `reference_frame` ENUM lacks `n/a`, but the DTO emits `NotApplicable` for scalar elements (a, e, M0, epoch, μ) | **Resolved in proposal**: ENUM extended with `'n/a'` (`persistence-contracts.md` §4). Any implementation must use the extended enum, not the §6.3 text verbatim |
| M2 | `orbits.mu_source` ENUM includes `catalog_gm`, `generated`, `estimated`, but the completion core emits only `derived_from_relative_orbit` / `derived_from_parent_mass`; the DTO carries `mu_source` as a free string | Proposal reuses the **existing** ENUM (no new vocabulary); the apply tool must map the DTO string onto an ENUM value and reject unmapped strings (fail closed). Surplus ENUM values remain legal-but-unused; no DDL change |
| M3 | `orbits` requires all elements NOT NULL and `orbit_provenance` has no `mixed_source` value; R-CMP-PROV maps mixed-source completions to `catalog_derived` | Accepted coarse-summary loss: the per-element provenance table is the durable record of mixed sources; the `orbits` ENUM stays as-is (K1007-006 R10 analysis). P3-deferred solutions (NULL elements) must **never** be applied to `orbits` — enforced by the apply tool + negative test T-24 |
| M4 | §6.3 `orbit_element_provenance` keyed by `orbit_id`; drafts predate `orbits` rows | **Resolved in proposal**: keyed by `solution_id`; `applied_body_id` links post-apply |
| M5 | No period column exists in `orbits` (P is used for μ/M0 but stored only in `derived_value_notes`/provenance) | Not a defect; documented consequence: propagation derives P from (a, μ) (§6.3). Adding a period column is **out of scope** and not proposed |
| M6 | Observed inclinations > 90° (up to 164.5°) vs the `0 ≤ i ≤ 180` CHECK | Compatible — CHECK covers the full reported range; frame semantics distinguish sky retrograde-labeled from system-plane retrograde |

No mismatch was found between the eight `element_key` tokens, the
`kElementKeys` array, and the `orbits` column names (verified identical).