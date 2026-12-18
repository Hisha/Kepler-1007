#!/usr/bin/env python3
"""K1007-006 Phase 1 read-only data-gap analysis over the pinned pscomppars
snapshot artifact (assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz),
filtered to the 101 selected systems from selection-manifest.csv.

No network access; no database access. Read-only statistics only.
"""
import csv, gzip, sys
from collections import defaultdict

ART = "assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz"
MAN = "assignments/K1007-004/selection-manifest.csv"

# Selected hostnames (slot,hostname,tier,...)
selected = {}  # hostname -> (slot, tier)
with open(MAN) as f:
    for line in f:
        if line.startswith("#") or line.startswith("slot,"):
            continue
        parts = line.rstrip("\n").split(",")
        # slot,hostname,tier,... hostname may contain spaces but not commas?
        # manifest planets field is semicolon-joined; notes may contain commas?
        # Safer: slot is parts[0], tier is parts[2]; hostname = join of parts[1:-4]?
        # Actually columns: slot,hostname,tier,sy_snum,sy_pnum,planet_count,planets,notes
        # hostname can contain spaces. planets/notes are last two fields.
        slot, tier = parts[0], parts[2]
        # hostname is everything between slot and tier
        rest = line.rstrip("\n")
        # split with maxsplit to recover hostname robustly:
        # find tier after hostname: hostname known to not contain commas in manifest?
        selected[None] = None  # placeholder
        break

# Robust re-read: use csv reader
rows = []
with open(MAN) as f:
    for line in f:
        if line.startswith("#"):
            continue
        rows.append(line)
r = csv.reader(rows)
header = next(r)
sel = {}
for row in r:
    d = dict(zip(header, row))
    sel[d["hostname"]] = (d["slot"], d["tier"], int(d["sy_snum"]), int(d["sy_pnum"]))

PLANET_COLS = ["pl_orbper", "pl_orbsmax", "pl_orbeccen", "pl_orbtper",
               "pl_orbincl", "pl_rade", "pl_bmasse", "pl_eqt",
               "pl_controv_flag"]
STAR_COLS = ["st_teff", "st_mass", "st_rad", "st_lum", "st_met", "st_spectype"]
SYS_COLS = ["ra", "dec", "sy_dist", "sy_plx", "sy_snum", "sy_pnum",
            "discoverymethod", "disc_facility", "disc_year"]

def nonempty(v):
    return v is not None and v.strip() != ""

planet_counts = defaultdict(int)   # col -> rows with value
planet_missing = defaultdict(int)
star_present = defaultdict(set)    # col -> hostnames with value
star_total = set()
sys_present = defaultdict(set)
total_planet_rows = 0
sel_planet_rows = 0

# per-planet completeness patterns
have = defaultdict(int)  # pattern -> count for selected rows
combos = defaultdict(int)

with gzip.open(ART, "rt", newline="") as f:
    rd = csv.DictReader(f)
    for row in rd:
        host = row["hostname"]
        star_total.add(host)
        for c in STAR_COLS:
            if nonempty(row.get(c)):
                star_present[c].add(host)
        for c in SYS_COLS:
            if nonempty(row.get(c)):
                sys_present[c].add(host)
        total_planet_rows += 1
        if host in sel:
            sel_planet_rows += 1
            pat = []
            for c in PLANET_COLS:
                if nonempty(row.get(c)):
                    planet_counts[c] += 1
                    pat.append(c)
                else:
                    planet_missing[c] += 1
            # orbital completeness pattern (key subset)
            key = tuple(c for c in
                        ["pl_orbper", "pl_orbsmax", "pl_orbeccen",
                         "pl_orbtper", "pl_orbincl"]
                        if nonempty(row.get(c)))
            combos[key] += 1
            # derived-a feasibility
            if nonempty(row.get("pl_orbper")) and not nonempty(row.get("pl_orbsmax")):
                have["period_without_a"] += 1
            if nonempty(row.get("pl_orbsmax")) and not nonempty(row.get("pl_orbper")):
                have["a_without_period"] += 1
            if not nonempty(row.get("pl_orbper")) and not nonempty(row.get("pl_orbsmax")):
                have["neither_period_nor_a"] += 1
            if nonempty(row.get("pl_orbeccen")):
                have["ecc_known"] += 1
            else:
                have["ecc_missing"] += 1
            if nonempty(row.get("pl_bmasse")) and not nonempty(row.get("pl_rade")):
                have["mass_no_radius"] += 1
            if nonempty(row.get("pl_rade")) and not nonempty(row.get("pl_bmasse")):
                have["radius_no_mass"] += 1
            if not nonempty(row.get("pl_bmasse")) and not nonempty(row.get("pl_rade")):
                have["neither_mass_nor_radius"] += 1

print(f"snapshot: total planet rows={total_planet_rows}, "
      f"distinct hostnames={len(star_total)}")
print(f"selected systems={len(sel)}, selected planet rows={sel_planet_rows}")
print()
print("=== SELECTED-SUBSET planet column availability (of %d rows) ===" % sel_planet_rows)
for c in PLANET_COLS:
    print(f"{c:16s} present={planet_counts[c]:4d}  missing={planet_missing[c]:4d}")
print()
print("=== orbital-element completeness patterns (selected subset) ===")
for k, v in sorted(combos.items(), key=lambda kv: -kv[1]):
    print(f"{v:4d}  {'+'.join(k) if k else '(no orbital elements)'}")
print()
print("=== derivation feasibility (selected subset) ===")
for k in ["period_without_a", "a_without_period", "neither_period_nor_a",
          "ecc_known", "ecc_missing", "mass_no_radius", "radius_no_mass",
          "neither_mass_nor_radius"]:
    print(f"{k:26s} {have[k]:4d}")
print()
print("=== host-star parameter availability (distinct hostnames, all %d) ===" % len(star_total))
for c in STAR_COLS:
    print(f"{c:12s} hosts_with_value={len(star_present[c]):4d} / {len(star_total)}")
print()
print("=== multi-star among selected ===")
multi = {h: v for h, v in sel.items() if v[2] >= 2}
print(f"selected systems with sy_snum>=2: {len(multi)}")
tiers = defaultdict(int)
for h, v in sel.items():
    tiers[v[1]] += 1
print("tier counts:", dict(tiers))
print()
# sy_pnum vs actual planet rows for selected systems
manifest_pnum = {h: v[3] for h, v in sel.items()}
actual = defaultdict(int)
with gzip.open(ART, "rt", newline="") as f:
    for row in csv.DictReader(f):
        if row["hostname"] in sel:
            actual[row["hostname"]] += 1
mismatch = {h: (manifest_pnum[h], actual[h]) for h in sel
            if manifest_pnum[h] != actual[h]}
print(f"sy_pnum vs actual row-count mismatches: {len(mismatch)}")
for h, (m, a) in list(mismatch.items())[:10]:
    print(f"  {h}: sy_pnum={m} rows={a}")
