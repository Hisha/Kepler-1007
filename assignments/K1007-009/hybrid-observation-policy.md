# K1007-009 — Hybrid orbital-data policy C as a deterministic selection contract (REQ-009-003)

Binding owner decision (assignment §0), quoted:

> Prefer internally coherent observational solutions; derive missing elements
> only when scientifically justified; permit explicitly flagged approximate
> fallback orbits only where needed and safe. Preserve original NASA
> observations unchanged. Preserve per-element provenance and scientific
> warnings. Do not silently combine incompatible sources or treat generated
> assumptions as measurements.

This document turns that decision into a reproducible, testable contract.
Every diagnostic example uses **actual K1007-008 findings**
(`scientific-audit.md`, `final-report.md` §3), not invented values.

## 1. Scope and preserved invariants

1. **Preservation outranks consistency.** No policy step may alter, overwrite,
   delete, or "correct" a `catalog_observations` row or a reported snapshot
   value. Conflicts are retained and flagged, exactly as the K1007-007/008
   core already does (flags never change values — `completion.hpp:121-124`).
2. **Generated values are never measurements.** Every generated/derived
   element carries its class and method (`ElementProvenance`,
   `completion.hpp:54-79`); a mixed-source orbit is never labeled wholly
   observed (K1007-006 R10).
3. **Gameplay eligibility is separate from scientific quality.** A planet may
   be gameplay-eligible (system passed R-ELIG-01) while carrying scientific
   warnings (μ mismatch, low-quality Tperi). Warnings never gate eligibility
   and eligibility never suppresses warnings (§7).
4. **Determinism.** The policy is a pure function of (canonical snapshot
   bytes, observation records, config, seed). Same inputs ⇒ same selection
   decisions, byte-identical canonical output (the existing K1007-007
   determinism contract, `contracts.md` §4.4–§4.5).

## 2. What constitutes a coherent solution (predicate)

An **observational solution** is a set of catalog values for one planet that
the source archive treats as describing one orbit. Coherence is evaluated by
the following predicate; a candidate element set is **COH** iff all hold:

| ID | Coherence condition | Basis in actual data |
|---|---|---|
| COH-1 | **Source identity**: every element used traces to `catalog_observations` rows of the **same `source_id`** (same `catalog_sources` release) | all current rows come from one pinned `pscomppars` release |
| COH-2 | **Solution identity**: elements used trace to the **same orbit solution** of that source. For `pscomppars` today, one row per planet is itself the composite solution, so same-row ⇒ same solution; where a source publishes per-reference solutions (e.g. the `ps` table, or per-element `*_reflink` pointing at different literature solutions), the solution key is the reflink-derived solution id. **a and P from different reflink solutions ⇒ not COH** | K1007-008 audit found exactly this for Kepler-1007 b: a from the KOI-table solution, P from Morton 2016 (`final-report.md` §3, class `explainable_catalog_mismatch_mixed_sources`) |
| COH-3 | **Uncertainty consistency**: each used element carries its reported σ (D-ERRSIGN `err1`; `err2` preserved when asymmetric) or an explicit "no reported uncertainty" state; zero-uncertainty reports are retained as reported but marked (they weaken any cross-check) | BD-10 3166 b: a reported with zero uncertainty — retained, flagged (`scientific-audit.md`) |
| COH-4 | **Parameter dependency**: elements combined in a derived quantity must be mutually consistent inputs of that quantity. Kepler III (a, P) ⇒ μ requires a and P from the **same** solution; G(M★+M_pl) requires M★ of the **same** central object (binary-host caveat, COH-5) | K1007-008: 7/21 flags are mixed-source combinations; 3/21 are binary-host central-mass mismatches |
| COH-5 | **Central-mass validity**: for μ cross-checks the host mass must represent the full gravitating central mass; `sy_snum ≥ 2` hosts require an explicit binary/multi-star classification before G(M★+M_pl) is treated as a valid comparison | BD-14 3065 b (sy_snum=3), BEBOP-3 b, BEBOP-4 AB b (K1007-008 `final-report.md` §3) |
| COH-6 | **Epoch/time scale**: elements referring to different epochs (e.g. Tperi vs a solution epoch) are combined only under the documented convention (§5 of `frame-epoch-compatibility.md`); BJD is treated as a plain day offset from E0 = 2450000.0 (K1007-006 §3.1, K1007-008 §4.2) | all current drafts use `epoch_game_us = 0`; Tperi→M0 derivation is the only cross-time use and is formula-recorded |

A candidate selection is **COH-complete** when every element of the final
element set is either (a) observed from a COH-complete subset of one solution,
or (b) derived/generated under §3 from that subset, with per-element
provenance recording which.

## 3. Precedence policy (the deterministic decision ladder)

For each planet of an eligible system, the selector evaluates in strict
order and stops at the first applicable rung. The rung chosen is recorded
per planet and per element; ties are impossible (strict order).

| Rung | Name | Condition | Action | Provenance consequence |
|---|---|---|---|---|
| **P0** | Coherent observed solution | A COH-complete observational solution exists supplying every element the rules need (a, P, e, i, Tperi as available) | Use it verbatim; apply only the documented completion rules for structurally absent elements (Ω, ω, M0-when-no-Tperi, epoch) | observed elements: class `observed`, frame per K1007-008; completions: class `generated`/`derived` with formula ids |
| **P1** | Justified derivation from observations | P0 impossible because a scale-relevant element is Missing, **but** the remaining observed values admit a physically justified derivation (currently only R-CMP-A2/R-CMP-P1: Kepler III between a and P with observed host mass; R-CMP-M0-1: Tperi→M0) | Derive, recording formula id + exact inputs + inputs' observation keys | derived class; inputs remain observed and unchanged |
| **P2** | Flagged approximate fallback | P0 and P1 impossible, but at least one scale element is observed and the missing element can be filled by an explicitly flagged assumption that is **safe** (no stability claim, no fabricated precision — e.g. generated e=0 with canonical ω=0 per R-CMP-E1/W1) | Fill, flag, record; the row is **never** presented as fully observed | generated class + warning code (W-03/W-04) |
| **P3** | Defer / reject | No scale element observed, or any required coherence condition fails in a way that cannot be honestly completed (e.g. only mixed-source a+P with no defensible choice) | **Defer**: emit `Uncompleted` with reason code (existing fail-closed state, `contracts.md` §4.2); no fabricated scale/mu/phase | no draft row for gameplay; observations and decision record retained |

**Mixed-source handling inside a rung.** When two candidate solutions
disagree (different a, or different P), the selector does **not** average,
prefer silently, or "pick the better one by eye". The deterministic rule is:

1. If exactly one candidate solution is COH-complete for the required
   elements, that solution wins (P0/P1).
2. If multiple COH-complete candidates exist and agree within reported
   uncertainties, the **canonical first-present order** of the existing
   R-CMP-REC dominant-observation rule selects deterministically
   ([pl_orbsmax, pl_orbper, pl_orbtper, pl_orbeccen, pl_orbincl]); the
   discarded candidates are retained as observations and recorded as
   conflicts (warning W-02), never deleted.
3. If no candidate is COH-complete for a required derived quantity (e.g.
   a and P provably from different solutions and the source offers no
   coherent pairing), the dependent derivation is **not performed**; the
   element falls to the next rung independently, and if it cannot be
   honestly completed the planet defers (P3) with reason
   `mixed_source_incoherent` (new stable reason code — see §8 OD-1).

This mirrors the K1007-008 audit conclusion that a mixed-source a/P ratio
"is not a physical measurement" (`final-report.md` §3) and the owner
decision's "do not silently combine incompatible sources".

## 4. Retention of conflicting observations

- All conflicting values remain `catalog_observations` rows (immutable;
  importer policy INSERT-only, K1007-004).
- A conflict is a first-class record: (subject, property_key, candidate
  values with observation ids, solution keys, reported σs, decision taken).
  Proposed storage: `orbit_solutions` + `orbit_scientific_warnings`
  (`persistence-contracts.md` §5, §8).
- The μ cross-check pattern is retained as the model behavior: compute both
  μ estimates, compare with the config tolerance (0.10, strict `>`),
  **flag, never modify** (existing flag string format preserved:
  `mu_crosscheck_mismatch: relative difference <rel> exceeds tolerance 0.1
  (values preserved)`).

## 5. Mixed-source detection (how the policy knows)

Detection inputs, all already present in the actual data model:

1. **Per-value reflink provenance**: `pscomppars` carries `*_reflink` per
   element (K1007-004 mapping §2.1); the normalization layer preserves the
   source cell. Two elements whose reflinks resolve to different literature
   solutions ⇒ COH-2 fails. (Today's snapshot is composite-single-row, so
   same-row is same-solution; the detector must still be implemented because
   the audit shows composite values themselves can originate from different
   solutions — Kepler-1007 b.)
2. **Uncertainty-consistency test**: when both μ estimates exist, the strict
   2σ-band classification of K1007-008 (`scientific-audit.md` §5–§6) is the
   reproducible diagnostic: rel-diff vs tolerance (tripwire 0.10) and σ-band
   membership. Classes: `consistent_within_uncertainty` (8),
   `explainable_catalog_mismatch_mixed_sources` (7),
   `explainable_catalog_mismatch_binary_host` (3), `unresolved` (3).
3. **Host-composition test**: `sy_snum ≥ 2` ⇒ COH-5 requires explicit
   classification before G(M★+M_pl) comparisons.

Detection is deterministic: it is a pure function of observation records +
config; no judgment overrides (K1007-008 discipline).

## 6. Diagnostic examples (actual K1007-008 findings)

### 6.1 Kepler-1007 b — mixed-source, retained and flagged

- Observed: i = 89.94° (sky frame, verbatim — never reinterpreted as
  system-plane; K1007-008 ref-frame §1.1); e = 0 observed; no Tperi ⇒ M0
  generated (M0 = 62.63677708070525° per K1007-008 final-report §6 sample);
  epoch_game_us = 0; μ = 72834028426255785984 (7.2834028426e19 m³/s²).
- Flag: `mu_crosscheck_mismatch`, relative difference **0.2482352921056694**
  > tolerance 0.1 — values preserved.
- Classification (K1007-008): a from the KOI-table solution, P from Morton
  2016 ⇒ COH-2/COH-4 fail for the μ cross-check; the ratio is not a physical
  measurement.
- Policy-C treatment: the orbit **is** persisted (P0 for the observed
  elements; the μ cross-check is diagnostic-only and does not invalidate the
  row), with warning W-01 (mixed-source cross-check) attached and the
  per-element provenance making the mixed source explicit. Under the current
  snapshot this is the standing behavior; whether a future ingestion policy
  should refuse or re-source such combinations is owner decision **OD-1**
  (§8), exactly as K1007-008 `final-report.md` §9.2 left it.

### 6.2 The three unresolved μ cases

| Planet | σ-band result (K1007-008) | Policy-C treatment |
|---|---|---|
| BD-10 3166 b | 3.2σ; a reported with **zero uncertainty** (COH-3 weakness) | Persist with flag W-01 (unresolved mismatch) + W-05 (zero-uncertainty report); no correction; values preserved |
| Kepler-32 b | 2.1σ | Persist with flag W-01; unresolved |
| Kepler-32 c | 13.8σ | Persist with flag W-01; unresolved — largest tension in the catalog; reconciliation would require unreported ~7%/~18% uncertainties on a (K1007-008 `final-report.md` §3) |

None of the three is a gameplay blocker under policy C: eligibility is
host-mass based (R-ELIG-01), scientific warnings are recorded separately
(§7). Whether they warrant follow-up observation is owner decision **OD-2**
(K1007-008 `final-report.md` §11 prerequisite b).

### 6.3 The two excluded hosts (eligibility boundary)

`2MASS J11011926-7732383` and `2MASS J16262785-2625152`: `st_mass` not
reported ⇒ `host_mass_unavailable` ⇒ excluded from playable orbital
completion, raw observations intact (K1007-006 R-ELIG-02). Policy C adds no
substitution (no 1 M☉ fallback; no Teff-derived promotion — OD-8/OQ-6).

## 7. Scientific warnings are separate from gameplay eligibility

- Eligibility decision (R-ELIG-01) depends **only** on observed host mass.
- Scientific warnings (μ mismatch, low-quality Tperi, zero-uncertainty
  reports, mixed-source notes, binary-host caveats) attach to the orbit/
  solution record, carry a severity and reproducible diagnostic values
  (`persistence-contracts.md` §8), and are rendered by consumers.
- The current 1 `low_quality_tperi` case (BD+15 2375 b, σ = 700 d >
  fraction·P) illustrates the separation: the orbit completes (M0 derived
  from the reported Tperi, flagged), eligibility is unaffected.
- Warning catalog (stable codes; future store columns `warning_code`,
  `severity`, `inputs`, `diagnostics`):

| Code | Meaning | Severity (proposal) | Current instances |
|---|---|---|---|
| W-01 | μ cross-check mismatch beyond tolerance (subclasses: mixed-source / binary-host / unresolved) | info→warn | 21 |
| W-02 | Conflicting candidate observations retained (selection decision recorded) | info | 0 today (detector ready) |
| W-03 | Approximate fallback used (P2 rung; e.g. generated e=0) | info | per-draft, recorded in provenance |
| W-04 | Canonical-ω circular convention applied | info | per-draft, recorded in provenance |
| W-05 | Zero-uncertainty report weakens cross-checks | info | BD-10 3166 b |
| W-06 | Low-quality Tperi (σ > fraction·P) | warn | 1 (BD+15 2375 b) |

## 8. Owner decisions required (recorded, not invented)

| ID | Decision needed | Options (analysis in `final-report.md` §6) |
|---|---|---|
| OD-1 | Mixed-source ingestion policy: keep today's persist+flag behavior for COH-2-failing combinations, or refuse/re-source them at ingestion | (a) persist+flag (continuity with K1007-007/008, zero data loss); (b) defer P3-style; (c) re-source per solution (needs new data model). K1007-008 `final-report.md` §9.2 explicitly left this to the owner |
| OD-2 | Follow-up observation for the 3 unresolved μ cases | yes/no; record-only either way |
| OD-3 | Confirm record-only flag semantics match owner scientific intent (K1007-008 §11 prerequisite c) | confirm/adjust |
| OD-4 | Whether the P2 approximate-fallback rung should be config-disableable per generation run (default: enabled, flagged) | enable/disable policy |

None of these blocks this design: policy C is fully specified for all four
outcomes, and the contract records which rung/decision produced each row.