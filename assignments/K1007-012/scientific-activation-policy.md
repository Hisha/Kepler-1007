# K1007-012 — Scientific activation policy (Phase 1)

Assignment: `assignments/K1007-012/assignment.md` (REQ-012-002, REQ-012-003,
REQ-012-005). Status: **PROPOSED — pending owner approval** (this policy is
the decision framework the owner-review package is built on; no activation
happens without an approved review manifest, REQ-012-003/004).

Binding upstream authority (unchanged by this document):

- K1007-009 hybrid observation **policy C** (COH-1…COH-6, P0–P3 ladder,
  W-01…W-06, OD-1…OD-5 dispositions in `final-report.md` §6).
- K1007-008 scientific audit, reference-frame/epoch audit, and the pinned
  μ-classification artifact (`evidence/mu-classification.json`).
- Assignment scientific boundaries: P3 never activates; do not fabricate
  missing scientific elements; **213 stored drafts ≠ 213 approved or
  activatable orbits**; warnings do not automatically equal gameplay
  exclusion; preserve sky-vs-system-plane, 3-1-3 frame, epoch assumptions,
  and the period-alone-cannot-determine-phase rule.

---

## 1. What activation means here

Activation inserts a scientifically committed orbit row into `orbits` (and
advances the draft's lifecycle), making it consumable by the dedicated-server
loader and the Keplerian propagator (REQ-012-006). It is therefore a stronger
commitment than the ingestion/persistence decisions OD-1…OD-5 govern. The
OD defaults ("persist+flag", "record-only") were approved for *catalog
ingestion and draft retention*; **no owner decision yet exists for activating
flagged drafts**, which is why this policy routes them to owner review instead
of inheriting an ingestion default (decision D-012-02).

## 2. Classification categories

| Category | Meaning |
|---|---|
| `activatable` | Passes every validation gate (§3) with no scientific warning, unambiguous body/parent binding, and rung P0/P1 (or P2 with the OD-4 run configuration enabled). **Eligible for approval in the review manifest — not approved.** |
| `review_required` | Carries an unresolved scientific diagnostic (μ cross-check warning, low-quality phase source, incomplete host representation). The owner must explicitly approve, defer, or reject each one in the manifest. |
| `deferred` | Rung P3, or owner decision "defer". Never activates; rows stay drafts. |
| `rejected` | A hard validation failure (missing/out-of-range elements, missing phase/epoch/μ, unresolvable binding, provenance violation). Rejection is diagnostic, not punitive: the draft and all NASA observations remain intact. |

Classification is computed by the deterministic classifier
(`kepler1007-orbit-review`) from live DB state alone, so it is reproducible
from a rebuild. Every manifest decision field starts `pending`; an
`activatable` classification alone never activates anything (REQ-012-003/004).

## 3. Validation gates (all candidates, in order)

| Gate | Check | Failure → |
|---|---|---|
| V1 elements | all 8 elements non-NULL, finite, within the ck_sol_*/ck_orbit_* domains (a∈(0,1e30), e∈[0,1), i∈[0,180], Ω∈[0,360), ω∈[0,360), M0∈[0,360), epoch≥0, μ>0) | `rejected` — `VAL-ELEMENTS-MISSING` / `VAL-ELEMENTS-RANGE` |
| V2 phase | `mean_anomaly_at_epoch_deg` present; M0 traceable to reported Tperi (R-CMP-M0-1) or explicitly generated (R-CMP-M0-2) in provenance — period alone never accepted as phase | `rejected` — `VAL-PHASE-MISSING` |
| V3 epoch | `epoch_game_us` present, ≥0, E0=2450000 BJD convention recorded | `rejected` — `VAL-EPOCH-MISSING` |
| V4 frame | inclination frame per provenance is honest (observed ⇒ `sky` verbatim, never reinterpreted as system-plane; generated ⇒ `system_plane`); ck_oep_sky_i respected | `rejected` — `VAL-FRAME-CONFLICT` |
| V5 binding | subject_key ↔ exactly one planet body; that body's system has exactly one star body; no invented bodies; circumbinary completeness (§6) | `rejected` — `BIND-NO-PLANET-BODY`/`BIND-NO-STAR`/`BIND-AMBIGUOUS`; `review_required` — `BIND-CIRCUMBINARY-INCOMPLETE` |
| V6 provenance | 8 provenance rows per solution; observed⇒source, derived⇒formula, generated/estimated⇒neither (V005 CHECKs); μ source recorded | `rejected` — `PROV-INCOMPLETE` |
| V7 lifecycle | `lifecycle_status='draft'`, `system_id` NULL (pre-activation state), not superseded | excluded with diagnostic `LIFECYCLE-NON-DRAFT` (not a science rejection) |
| V8 rung | P0/P1 ⇒ eligible path; P2 ⇒ eligible only if the run configuration enables the P2 rung (OD-4 default: enabled, flagged); P3 ⇒ never activates | P3 ⇒ `deferred` — `EL-P3-DEFERRED`; P2-disabled ⇒ `review_required` — `EL-P2-DISABLED` |

Current DB state passes V1–V8 for all 213 drafts (preflight §5, §7–§9): zero
NULL/out-of-range elements, complete provenance, unambiguous single-star
binding except the two circumbinary cases of §6.

## 4. Warning handling — review routing, never automatic exclusion

Per REQ-012-002 and policy C §7, scientific warnings are **not** gameplay
exclusions. This policy therefore never maps a warning to `rejected`. Instead:

| DB diagnostic | Reason code | Classification |
|---|---|---|
| W-01 `mu_crosscheck_mismatch` (coherence `mixed_source`) | `WARN-W01-MIXED-SOURCE` / `WARN-W01-BINARY-HOST` / `WARN-W01-UNRESOLVED` (subclass from the pinned K1007-008 audit artifact, recorded per candidate in the manifest) | `review_required` |
| W-06 low-quality Tperi (coherence `incomplete`; σ(Tperi) > 0.5·P) | `WARN-W06-LOW-QUALITY-TPERI` | `review_required` (phase quality — position at a given time is materially uncertain) |
| W-05 zero-uncertainty report | `WARN-W05-ZERO-UNCERTAINTY` (co-occurs with BD-10 3166 b W-01; recorded, never standalone) | informational |
| μ source `generated`/`estimated` (none exist today) | `WARN-MU-APPROXIMATE` | `review_required` |

Rationale: a W-01 flag means the fixed 0.1-tolerance μ cross-check failed.
The K1007-008 audit explains some of these (mixed sources, binary hosts,
within-uncertainty) and leaves three **unresolved**. Until the owner decides
whether explained/unexplained mismatches may be committed as game orbits,
every flagged candidate is routed to review with its audit subclass and
diagnostics attached. The owner may approve any subset in the manifest; the
classifier does not pre-approve on the audit's behalf.

## 5. Classification rules (deterministic, ordered)

1. V7 non-draft/superseded ⇒ excluded (`LIFECYCLE-NON-DRAFT`).
2. V8 P3 ⇒ `deferred` (`EL-P3-DEFERRED`). **P3 never activates.**
3. Any V1–V6 hard failure ⇒ `rejected` with the corresponding `VAL-*`/`BIND-*`/`PROV-*` code.
4. `BIND-CIRCUMBINARY-INCOMPLETE` (§6) ⇒ `review_required`.
5. Any §4 warning code (W-01 in any subclass, W-06, approximate μ) ⇒
   `review_required`.
6. V8 P2 with P2 rung disabled in the run configuration ⇒ `review_required`
   (`EL-P2-DISABLED`); P2 enabled ⇒ `activatable` with `WARN-W03-P2-FALLBACK`
   recorded (OD-4: enabled, flagged).
7. Otherwise ⇒ `activatable` (`EL-OK`).

No rule inspects anything outside the live DB state plus the pinned audit
artifact; the same inputs always yield the same classification.

## 6. Body/parent binding and the circumbinary cases (REQ-012-005)

- Parent binding: planet body → the single star body of its system. This is
  the DB's intended model (each catalog host component is one `systems` row
  with exactly one star; μ MU2 masses bind to that star via
  `catalog_observations.subject_body_id`). 211 of 213 drafts bind cleanly.
- **Circumbinary "AB" subjects** — `BEBOP-4 AB b` and `2MASS J01033563-5515561 AB b`:
  the designation states the planet orbits a binary *pair*, but each system
  holds one star body; the second component was never ingested and
  `orbits.parent_body_id` accepts a single body. Binding to star A alone would
  silently misrepresent the host; creating a barycenter body is forbidden
  ("do not invent bodies"). Deterministic detection: subject designation
  contains a two-letter component token (e.g. "AB") while the system has <2
  star bodies ⇒ `BIND-CIRCUMBINARY-INCOMPLETE` ⇒ `review_required`. Owner
  options: (a) defer both (recommended default — no schema/ingestion work is
  authorized in this assignment), (b) authorize a future ingestion/schema
  change representing the pair, (c) explicitly accept single-star binding as
  a documented approximation.
- Sky inclination is never reinterpreted as system-plane orientation to force
  activation (K1007-008 ref-frame §1.1); generated inclinations are honestly
  labelled `system_plane` in provenance and are not observations.
- The two eligibility exclusions (`2MASS J11011926-7732383 b`, `KOINTREAU-4 b`
  = system `2MASS J16262785-2625152`) have no drafts and are out of scope for
  activation; raw observations stay intact (R-ELIG-02, no substitution).

## 7. Named cases (REQ-012-002 explicit coverage)

| Case | Diagnostics | Classification | Owner question |
|---|---|---|---|
| **Kepler-1007 b** | W-01 mixed_sources: a from Q1_Q17_DR25_KOI_TABLE, P/M★ from MORTON_ET_AL__2016; rel_diff 0.2482352921056694 > 0.1; COH-2/COH-4 fail for the cross-check (K1007-009 §6.1); M0 generated (no Tperi); i=89.94° sky verbatim | `review_required` (`WARN-W01-MIXED-SOURCE`) | Activate the mixed-source orbit as persisted (values preserved, per-element provenance makes the mix explicit), or defer/re-source (OD-1 extension to activation)? |
| **BD-10 3166 b** | W-01 **unresolved** 3.2σ + W-05 (σ(a)=0 report, COH-3 weakness); K1007-009 §6.2 | `review_required` (`WARN-W01-UNRESOLVED`) | OD-2 was record-only for follow-up observation. Activate anyway (derived μ stands as the best available), or defer pending better data? |
| **Kepler-32 b** | W-01 **unresolved** 2.1σ; K1007-009 §6.2 | `review_required` (`WARN-W01-UNRESOLVED`) | Same as above. |
| **Kepler-32 c** | W-01 **unresolved** 13.8σ — largest tension in the catalog; reconciliation would require unreported ~7%/~18% uncertainties on a (K1007-008 final §3) | `review_required` (`WARN-W01-UNRESOLVED`) | Same as above; given 13.8σ, deferral is the scientifically conservative option unless the owner explicitly accepts the derived μ. |
| BD+15 2375 b | W-06: σ(Tperi)=700 d > 0.5·P; M0 derived from that Tperi ⇒ phase materially uncertain; coherence `incomplete` | `review_required` (`WARN-W06-LOW-QUALITY-TPERI`) | Activate with the flagged phase, or defer? |
| BEBOP-4 AB b | W-01 binary_host (sy_snum=2, circumbinary) + `BIND-CIRCUMBINARY-INCOMPLETE` (§5 rule order: the binding code is primary; the W-01 subclass `binary_host` is recorded as audit enrichment) | `review_required` | §6 owner options (a)/(b)/(c). |
| 2MASS J01033563-5515561 AB b | coherent μ (MU2 within tolerance) but `BIND-CIRCUMBINARY-INCOMPLETE` | `review_required` | §6 owner options (a)/(b)/(c). |

## 8. Expected classification of the current 213 drafts

| Classification | Count | Composition |
|---|---|---|
| `activatable` | 190 | coherent, no warnings, clean binding, P1 |
| `review_required` | 23 | 8×W-01 within-uncertainty + 7×W-01 mixed_sources (incl. Kepler-1007 b) + 3×W-01 unresolved (BD-10 3166 b, Kepler-32 b, Kepler-32 c) + 2×W-01 binary_host (BD-14 3065 b, BEBOP-3 b) + 1×W-06 (BD+15 2375 b) + 2× circumbinary binding (§6: 2MASS J01033563-5515561 AB b; BEBOP-4 AB b — which also carries W-01 binary_host, but the §5 rule order makes `BIND-CIRCUMBINARY-INCOMPLETE` its primary code) |
| `deferred` | 0 | no P3 rows exist |
| `rejected` | 0 | all 213 pass V1–V6 |

(Counts are the policy's expectation from preflight facts; the classifier run
is authoritative and must agree — any discrepancy is a defect, not a
classification choice.)

## 9. STOP condition

Owner scientific decisions are required before any activation
(D-012-02): the activation of mixed-source, unresolved-μ,
low-quality-phase, or incompletely-bound candidates is a commitment no
approved decision yet covers. Per the assignment acceptance rule, the
assignment therefore **STOPS at the end of Phase 1** with:

1. this policy,
2. `review-candidates.md` — the complete per-candidate report (all 213,
   reason codes, the named cases of §7),
3. `evidence/review-manifest-v1.json` — the versioned manifest template with
   every decision `pending`, clearly marked UNAPPROVED,

and zero activated orbits. The owner resolves the §7 questions (and may
approve the 190 `activatable` candidates in whole or in part) by recording
decisions in the manifest; phases 2–5 then proceed against an approved
manifest (REQ-012-004/008). No decision is invented here, and none of the 213
is approved by this document.