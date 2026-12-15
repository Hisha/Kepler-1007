# K1007-004 corrective review — selection impact analysis

Date: 2026-12-14. Scope: corrective review task 3 (recompute deterministic
selection with corrected R4 and compare against the imported manifest).
Inputs: pinned snapshot `build/catalog-cache/pscomppars-k1007-004.csv`
(retrieved `20261214T211546Z`, 6477 rows, sha256
`0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`),
offline reproduction harness, and the fixed `plan` tool path. **The
original manifest `assignments/K1007-004/selection-manifest.csv` is
preserved untouched** (sha256
`5f88f7fc110e9b437e8ae946f86cf242d1aba87a775beda59331c4ca3bf14b75`,
re-verified after this analysis). The proposed replacement is kept as a
separate file for owner review:
`assignments/K1007-004/evidence/proposed-selection-manifest.csv` (sha256
`23c181ecbd4dd1983ff690b3d0480dd985b0bd9a9f5eeb3c28a22e6ea57137a5`).
**No live DB import was executed** (proposed manifest differs from the
imported one; per assignment rules this requires owner approval).

## 1. Headline result

The corrected R4 changes the selected set. Both runs select **exactly 101
systems** including **Kepler-1007 at slot 0 (reserved)**, but the proposed
set differs from the imported set by **3 swaps and 2 tier demotions**:

| | Original (imported) | Proposed |
|---|---|---|
| Systems | 101 | 101 |
| Tier composition | reserved 1, A 10, B 20, C 10, D 60 | identical |
| Total confirmed planets | 214 | 215 (+1) |
| Selection rejections | 241 (incl. 23 `planet_suffix_as_hostname`) | 218 (R4 gone) |
| Kepler-1007 | slot 0, reserved, 1 planet | identical |

### Added (3)

| Host | Tier | Planets | st_lum |
|---|---|---|---|
| 16 Cyg B | A | 2 (b, c) | 0.09729 |
| 55 Cnc B | A | 2 (b, c) | −2.10811 |
| CD-35 2722 B | D | 1 (b) | −3.62000 |

### Removed (3)

| Host | Original tier | Planets | st_lum |
|---|---|---|---|
| CFHTWIR-Oph 98 A | D (slot 69) | 1 | −2.85000 |
| CHXR 73 | D (slot 70) | 1 | (empty) |
| CI Tau | D (slot 71) | 1 | −0.25458 |

### Tier changes (2, both still selected)

| Host | Original | Proposed |
|---|---|---|
| BD+05 4868 A | A | D |
| BD-14 3065 A | A | D |

All other 96 systems: identical hostname, tier, sy_snum, sy_pnum,
planet_count, planet set, and notes. Slot numbers shift for hosts sorting
after the two Tier-A insertions (manifest slots are byte-ascending over
all selected hostnames).

## 2. Mechanism (deterministic, fully explained)

Corrected R4 (rejection requires planet-designation evidence: the hostname
appears somewhere as a `pl_name`, or the final token is lower-case) makes
**23 genuine stellar components** eligible — all have upper-case final
tokens (`B`/`C`/`N`/`S`), `sy_snum ≥ 2`, and none appears as any `pl_name`
in the snapshot (verified against all 6477 rows):

`16 Cyg B`, `55 Cnc B`, `CD-35 2722 B`, `GJ 338 B`, `GJ 667 C`,
`Gl 725 B`, `HD 133131 B`, `HD 178911 B`, `HD 41004 B`, `HIP 81208 C`,
`K2-288 B`, `OGLE-2013-BLG-0341L B`, `ROXs 42 B`, `TOI-2267 B`,
`TOI-5811 B`, `TOI-7265 B`, `TOI-7394 B`, `TOI-858 B`, `WASP-160 B`,
`WASP-94 B`, `XO-2 N`, `XO-2 S`, `psi1 Dra B`.

Selection then proceeds unchanged (§4 of the mapping doc):

1. **Tier A (cap 10, byte-ascending)**: `16 Cyg B` and `55 Cnc B` sort
   before the old Tier-A tail (`BD+05 4868 A`, `BD-14 3065 A`) and take
   the last two A slots → those two **overflow to the D pool** (still
   selected, tier A→D). All other newly eligible components also qualify
   for A (every one has `sy_snum ≥ 2`) but sort after `91 Aqr`, and the
   A cap is full → they are eligible-but-unselected (recorded Phase B
   decision: tier-qualified but cap-excluded hosts fall to D; D budget is
   exhausted before their sort positions).
2. **Tier D fill (remaining 60 slots, byte-ascending)**: the D stream
   gains three entries sorting before `CI Tau` — the two overflowed
   `BD…` hosts and `CD-35 2722 B` — pushing the last three of the
   original D tail (`CFHTWIR-Oph 98 A`, `CHXR 73`, `CI Tau`) past the
   60-slot cutoff.

The 23 → 3/20 split and the 3-swap result are therefore exact
consequences of the unchanged deterministic rules applied to a corrected
eligibility set — no rule beyond R4 was touched.

## 3. Kepler-1007 effect

**None.** Slot 0 reserved, tier `reserved`, `sy_snum=1`, `sy_pnum=1`,
1 planet (`Kepler-1007 b`), empty notes — byte-identical row in both
manifests. Its property rejections (2 × st_lum) are fixed independently
of selection (see property-rejection-analysis.md).

## 4. Planet-count and completeness checks

- Planet total 214 → 215: +2 (16 Cyg B) +2 (55 Cnc B) +1 (CD-35 2722 B)
  −1 −1 −1 (removed) = +1. ✓
- **All-planet completeness**: for all 101 proposed systems, the manifest
  `planet_count`/`planets` columns match every snapshot row for that
  hostname (101/101 checked against the CSV). No confirmed planet of any
  selected system is dropped. ✓
- No fabricated orbits: the manifest carries only designations/counts;
  the importer writes no `orbits` rows (D-ORBITS, unchanged).

## 5. Reproducibility and determinism evidence

- **Original-manifest reproducibility**: the offline harness built from the
  *unmodified* pre-fix sources reproduces the imported manifest exactly —
  hostname, tier, planet_count and full planet set for all 101 rows
  (`orig-selection.tsv` vs `selection-manifest.csv`: EXACT match). The
  pre-fix state also reproduces 151 property rejections and 241 selection
  rejections, matching the live ledger.
- **Determinism (fixed code)**: the real `plan` tool ran twice over the
  pinned snapshot → byte-identical outputs
  (manifest sha256 `23c181ec…` both runs; rejections sha256 `15e8fb49…`
  both runs). The offline harness independently produces the identical
  selection (hosts, tiers, planet sets all equal the tool manifest).
- Snapshot identity re-verified at every run: retrieved
  `20261214T211546Z`, 6477 rows, sha256 `0ce2537e…`.
- Original artifacts preserved: `selection-manifest.csv`
  (`5f88f7fc…`) and `evidence/selection-rejections.csv`
  (`0551ac20…`) unchanged; proposed outputs are new files under
  `evidence/` only.

## 6. Database impact (requires owner approval — NOT executed)

The live DB currently holds the **original** 101-system import (source_id
14, `ingest_batch=k1007-004-20261214T211546Z`; 315 bodies, 7556
observations). If the owner approves the proposed manifest:

1. **`luminosity_w` correction** (independent of the swap): stars with
   0 < st_lum ≤ 3.8 were imported with the wrong linear conversion. That
   is 45 of the 101 imported systems; the proposed set contains 46
   (composition: 50 negative st_lum, 46 positive, 5 empty vs the
   imported 50/45/6). Correcting them requires a re-import — an operation
   that changes the imported dataset.
2. **Selection-set change**: 3 systems would be replaced and 2 tier
   demotions applied — also a change to the imported dataset.
3. Per D-REVISION, existing rows are never modified in place; any
   correction is a new ingest batch decision for the owner.

**No live import, DB write, or manifest replacement was performed as part
of this corrective review.** Per assignment rules, execution stops here
for owner approval.

## 7. Files

| File | Role | sha256 (prefix) |
|---|---|---|
| `assignments/K1007-004/selection-manifest.csv` | original imported manifest — **preserved** | `5f88f7fc…` |
| `assignments/K1007-004/evidence/selection-rejections.csv` | original 241-row ledger — **preserved** | `0551ac20…` |
| `assignments/K1007-004/evidence/proposed-selection-manifest.csv` | proposed 101-system manifest (new) | `23c181ec…` |
| `assignments/K1007-004/evidence/proposed-selection-rejections.csv` | proposed 218-row ledger (new) | `15e8fb49…` |
