#!/usr/bin/env python3
"""K1007-008 Phase 1 — mu-mismatch classification analysis (EVIDENCE SCRIPT).

Reads the per-planet inventory CSV produced by mu_inventory_probe (which
re-runs the pure K1007-007 pipeline over the pinned K1007-004 snapshot) and
classifies every flagged mu_crosscheck_mismatch:

  1. mixed-source test — compares the catalog reflink of pl_orbsmax,
     pl_orbper, st_mass and pl_bmasse (parsed from the snapshot CSV with
     proper RFC 4180 quoting); different reference strings indicate the
     combined parameters come from different published solutions;
  2. uncertainty-consistency test — propagates the reported sigmas:
       delta_mu1/mu1 ~= sqrt((3*sa/a)^2 + (2*sp/P)^2)      (a, P only)
       delta_mu2/mu2 ~= sqrt((sm/M)^2 + (mp/Mtot * smp/mp)^2)  (masses only)
     and asks whether the observed relative difference is explainable by
     the reported uncertainties alone (within 2 sigma combined, where
     both sigmas exist);
  3. classification per the assignment's four categories.

Outputs a markdown table + a JSON sidecar. Read-only: opens the two inputs
for reading only.
"""
import csv
import json
import math
import re
import sys

AU_M = 1.495978707e11
DAY_S = 86400.0
G = 6.67430e-11
SOLAR_KG = 1.98847e30
EARTH_KG = 5.9722e24
THRESHOLD = 0.10


def reflink_short(html):
    """Extract the human-readable reference label from a pscomppars
    reflink <a> element (empty string when absent)."""
    if not html:
        return ""
    m = re.search(r"<a refstr=(\S+) ", html)
    return m.group(1) if m else html.strip()


def main(snapshot_csv, inventory_csv, out_md, out_json):
    # --- snapshot rows keyed by pl_name, proper CSV parsing ---
    with open(snapshot_csv, newline="", encoding="utf-8") as fh:
        reader = csv.DictReader(fh)
        rows = {row["pl_name"]: row for row in reader}

    flagged = []
    with open(inventory_csv, newline="", encoding="utf-8") as fh:
        for row in csv.DictReader(fh):
            if row["mu_mismatch_flagged"] == "yes":
                flagged.append(row)

    results = []
    for row in flagged:
        planet = row["planet"]
        raw = rows.get(planet, {})
        a = float(row["a_observed_au"])
        p = float(row["p_observed_days"])
        mu1 = float(row["mu_mu1_m3_s2"])
        mu2 = float(row["mu_mu2_m3_s2"])
        rel = float(row["mu_rel_diff"])

        sa = float(row["a_sigma_au"]) if row["a_sigma_au"] else None
        sp = float(row["p_sigma_days"]) if row["p_sigma_days"] else None
        sm = float(row["st_mass_msun"]) if row["st_mass_msun"] else None
        sm_sig = float(row["st_mass_sigma_msun"]) if row["st_mass_sigma_msun"] else None
        smp = float(row["pl_bmasse_sigma_mearth"]) if row["pl_bmasse_sigma_mearth"] else None
        mp = float(row["pl_bmasse_mearth"]) if row["pl_bmasse_mearth"] else None

        # --- independent recomputation of both mu (verification) ---
        mu1_re = 4.0 * math.pi**2 * (a * AU_M) ** 3 / (p * DAY_S) ** 2
        mtot = (sm * SOLAR_KG if sm else 0.0) + (mp * EARTH_KG if mp else 0.0)
        mu2_re = G * mtot
        assert math.isclose(mu1_re, mu1, rel_tol=1e-12), (planet, "mu1")
        assert math.isclose(mu2_re, mu2, rel_tol=1e-12), (planet, "mu2")

        # --- mixed-source test ---
        refs = {
            "st_mass": reflink_short(raw.get("st_mass_reflink", "")),
            "pl_orbsmax": reflink_short(raw.get("pl_orbsmax_reflink", "")),
            "pl_orbper": reflink_short(raw.get("pl_orbper_reflink", "")),
            "pl_bmasse": reflink_short(raw.get("pl_bmasse_reflink", "")),
        }
        distinct = len({v for v in refs.values() if v})
        mixed = distinct > 1

        # --- uncertainty propagation (reported sigmas only) ---
        # mu1 relative sigma from a and P; mu2 relative sigma from masses.
        sig_mu1 = 0.0
        if sa is not None and sa > 0:
            sig_mu1 += (3.0 * sa / a) ** 2
        if sp is not None and sp > 0:
            sig_mu1 += (2.0 * sp / p) ** 2
        sig_mu1 = math.sqrt(sig_mu1)
        # Exact propagation for mu2 = G*(M_star + M_pl): independent masses
        # add in quadrature in ABSOLUTE kg, then normalize by the total.
        sig_mtot_kg = 0.0
        if sm_sig is not None:
            sig_mtot_kg += (sm_sig * SOLAR_KG) ** 2
        if smp is not None:
            sig_mtot_kg += (smp * EARTH_KG) ** 2
        sig_mu2 = (math.sqrt(sig_mtot_kg) / mtot) if mtot > 0 else 0.0
        # combined relative difference uncertainty (independent quantities)
        sig_rel = math.hypot(sig_mu1, sig_mu2)
        within_2sigma = rel <= 2.0 * sig_rel
        # a-P-only consistency: does (a, P) alone imply a mass consistent
        # with st_mass within its sigma?  Enclosed mass from mu1:
        m_enclosed_sun = mu1 / (G * SOLAR_KG)
        mass_mismatch_sigma = (
            abs(mu1 - mu2) / (G * SOLAR_KG * (sm_sig if sm_sig else 0.0))
            if sm and sm_sig else None
        )
        # Multi-star context (catalog-internal evidence): sy_snum > 1.
        sy_snum = int(raw.get("sy_snum", "0") or 0)
        multi_star = sy_snum > 1
        # Circumbinary signature: the orbit-implied central mass exceeds the
        # catalog st_mass beyond ~2.5 sigma AND the system is cataloged
        # multi-star — the two-body assumption mu=G(M_star+M_pl) does not
        # hold when st_mass is not the full central mass. (Threshold 2.5
        # sigma: BEBOP-4 AB b sits at 2.6 sigma but its planet designation
        # "…AB b" independently names the AB pair as the orbit's center.)
        circumbinary_signature = (
            multi_star and mass_mismatch_sigma is not None
            and mass_mismatch_sigma > 2.5 and mu1 > mu2
        )

        # --- classification (assignment R010 categories, fine-grained) ---
        notes = []
        if sa is None:
            notes.append("a has no reported uncertainty")
        elif sa == 0.0:
            notes.append("a reported with zero uncertainty (err1=0)")
        if circumbinary_signature:
            cls = "explainable_catalog_mismatch_binary_host"
            notes.append(
                f"sy_snum={sy_snum}; orbit-implied central mass "
                f"{m_enclosed_sun:.3f} Msun exceeds st_mass {sm:.3f} Msun "
                f"by {mass_mismatch_sigma:.1f} sigma; st_mass is not the "
                f"full central mass (circumbinary/multiple-host system)")
            if " AB " in f" {planet} ":
                notes.append("planet designation names the AB component "
                             "(circumbinary orbit around both stars)")
        elif mixed:
            cls = "explainable_catalog_mismatch_mixed_sources"
            if within_2sigma:
                notes.append("also within 2-sigma of combined reported sigmas")
        elif within_2sigma:
            cls = "consistent_within_uncertainty"
        else:
            cls = "unresolved"
            if sm_sig is not None and mass_mismatch_sigma is not None:
                notes.append(
                    f"orbit-implied mass {m_enclosed_sun:.3f} Msun vs "
                    f"st_mass {sm:.3f} +/- {sm_sig} "
                    f"({mass_mismatch_sigma:.1f} sigma tension)")
            if sa is None and sig_rel > 0:
                need_da = a * abs(mu2 - mu1) / (3.0 * mu1)
                notes.append(
                    f"reported sigmas do not explain the mismatch: it is "
                    f"{rel / (2 * sig_rel):.2f}x the combined 2-sigma band "
                    f"({2 * sig_rel:.3f}); reconciling would require a "
                    f"~{need_da:.4f} AU ({need_da / a * 100:.1f}%) 1-sigma "
                    f"uncertainty on a, which is not reported")
        if multi_star and not circumbinary_signature:
            notes.append(f"sy_snum={sy_snum} (multi-star host)")

        results.append({
            "system": row["system"],
            "planet": planet,
            "a_au": a, "a_sigma_au": sa,
            "p_days": p, "p_sigma_days": sp,
            "st_mass_msun": sm, "st_mass_sigma_msun": sm_sig,
            "pl_bmasse_mearth": mp, "pl_bmasse_sigma_mearth": smp,
            "mu1_m3_s2": mu1, "mu2_m3_s2": mu2,
            "rel_diff": rel, "threshold": THRESHOLD,
            "sigma_mu1_from_a_P": sig_mu1,
            "sigma_mu2_from_masses": sig_mu2,
            "sigma_rel_combined": sig_rel,
            "within_2sigma": within_2sigma,
            "mass_mismatch_sigma_host": mass_mismatch_sigma,
            "m_enclosed_from_mu1_msun": m_enclosed_sun,
            "sy_snum": sy_snum,
            "discoverymethod": raw.get("discoverymethod", ""),
            "notes": notes,
            "reflinks": refs,
            "mixed_source": mixed,
            "classification": cls,
        })

    # --- markdown report ---
    with open(out_md, "w", encoding="utf-8") as fh:
        fh.write("# K1007-008 Phase 1 — mu mismatch classification\n\n")
        fh.write(f"Flagged planets: {len(results)} "
                 f"(all flagged with rel_diff > {THRESHOLD}).\n\n")
        fh.write("| planet | a [AU] ±σ | P [d] ±σ | M★ [M☉] ±σ | rel.diff | "
                 "σ(a,P)→μ1 | σ(masses)→μ2 | 2σ(μ1,μ2) | M_enc(μ1) [M☉] | "
                 "mixed | classification | notes |\n")
        fh.write("|---|---|---|---|---|---|---|---|---|---|---|---|\n")
        for r in results:
            sa = "—" if r["a_sigma_au"] is None else f"{r['a_sigma_au']:g}"
            sp = "—" if r["p_sigma_days"] is None else f"{r['p_sigma_days']:g}"
            sm = "—" if r["st_mass_sigma_msun"] is None else \
                f"{r['st_mass_sigma_msun']:g}"
            fh.write(
                f"| {r['planet']} | {r['a_au']:g} ±{sa} | "
                f"{r['p_days']:g} ±{sp} | "
                f"{r['st_mass_msun']:g} ±{sm} | {r['rel_diff']:.3f} | "
                f"{r['sigma_mu1_from_a_P']:.3f} | "
                f"{r['sigma_mu2_from_masses']:.3f} | "
                f"{2*r['sigma_rel_combined']:.3f} | "
                f"{r['m_enclosed_from_mu1_msun']:.3f} | "
                f"{'YES' if r['mixed_source'] else 'no'} | "
                f"{r['classification']} | "
                f"{'; '.join(r['notes']) or '—'} |\n")
        fh.write("\n## Reflink detail\n\n")
        for r in results:
            refs = r["reflinks"]
            fh.write(f"- **{r['planet']}**: st_mass={refs['st_mass'] or '—'}, "
                     f"a={refs['pl_orbsmax'] or '—'}, "
                     f"P={refs['pl_orbper'] or '—'}, "
                     f"M_pl={refs['pl_bmasse'] or '—'}\n")

    with open(out_json, "w", encoding="utf-8") as fh:
        json.dump(results, fh, indent=2)
        fh.write("\n")

    # console summary
    counts = {}
    for r in results:
        counts[r["classification"]] = counts.get(r["classification"], 0) + 1
    print(json.dumps(counts, indent=2))
    for r in results:
        print(f"{r['planet']:38s} rel={r['rel_diff']:.3f} "
              f"mixed={'Y' if r['mixed_source'] else 'n'} "
              f"2sig={2*r['sigma_rel_combined']:.3f} "
              f"Menc={r['m_enclosed_from_mu1_msun']:.3f} "
              f"-> {r['classification']}"
              + (" | " + "; ".join(r["notes"]) if r["notes"] else ""))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4])