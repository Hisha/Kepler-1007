#!/usr/bin/env python3
"""K1007-006 Phase 1b: selected-subset star availability + Kepler-1007 b row."""
import csv, gzip
from collections import defaultdict

ART = "assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz"
MAN = "assignments/K1007-004/selection-manifest.csv"

sel = {}
with open(MAN) as f:
    rows = [l for l in f if not l.startswith("#")]
r = csv.reader(rows)
header = next(r)
for row in r:
    d = dict(zip(header, row))
    sel[d["hostname"]] = d

STAR_COLS = ["st_teff", "st_mass", "st_rad", "st_lum", "st_met", "st_spectype"]

def ne(v):
    return v is not None and v.strip() != ""

star_seen = defaultdict(set)   # host -> cols seen (any row)
star_vals = {}                 # host -> {col: first nonempty value}
planets = []
methods = defaultdict(int)
with gzip.open(ART, "rt", newline="") as f:
    for row in csv.DictReader(f):
        h = row["hostname"]
        if h not in sel:
            continue
        star_seen[h].add(h)
        for c in STAR_COLS:
            if ne(row.get(c)) and c not in star_vals.setdefault(h, {}):
                star_vals[h][c] = row[c]
        planets.append(row)
        methods[row["discoverymethod"]] += 1

print(f"selected hosts={len(sel)}, planet rows={len(planets)}")
print()
print("=== star parameter availability among the 101 selected hosts ===")
for c in STAR_COLS:
    n = sum(1 for h in sel if c in star_vals.get(h, {}))
    missing = [h for h in sel if c not in star_vals.get(h, {})]
    print(f"{c:12s} {n:3d}/101  missing: {missing if missing else '-'}")
print()
print("=== derivation feasibility conditioned on host st_mass (selected) ===")
need_mass_for_a = [p for p in planets if ne(p["pl_orbper"]) and not ne(p["pl_orbsmax"])]
need_mass_for_p = [p for p in planets if ne(p["pl_orbsmax"]) and not ne(p["pl_orbper"])]
ok_a = sum(1 for p in need_mass_for_a if ne(star_vals.get(p["hostname"], {}).get("st_mass")))
ok_p = sum(1 for p in need_mass_for_p if ne(star_vals.get(p["hostname"], {}).get("st_mass")))
print(f"period known, a missing: {len(need_mass_for_a)}; host st_mass available: {ok_a}")
for p in need_mass_for_a:
    print(f"   {p['pl_name']:24s} P={p['pl_orbper']} st_mass={p['hostname'] and star_vals.get(p['hostname'],{}).get('st_mass','MISSING')}")
print(f"a known, period missing: {len(need_mass_for_p)}; host st_mass available: {ok_p}")
for p in need_mass_for_p:
    print(f"   {p['pl_name']:24s} a={p['pl_orbsmax']} AU  st_mass={star_vals.get(p['hostname'],{}).get('st_mass','MISSING')}")
print()
print("=== discovery methods among selected planets ===")
for m, n in sorted(methods.items(), key=lambda kv: -kv[1]):
    print(f"   {m:28s} {n}")
print()
print("=== Kepler-1007 rows ===")
with gzip.open(ART, "rt", newline="") as f:
    for row in csv.DictReader(f):
        if row["hostname"] == "Kepler-1007":
            for k, v in row.items():
                if ne(v):
                    print(f"   {k:20s} = {v}")
print()
print("=== planets missing eccentricity (selected) — sample ===")
noecc = [p["pl_name"] for p in planets if not ne(p["pl_orbeccen"])]
print(f"   count={len(noecc)}; {noecc[:12]}")
print()
print("=== planets missing inclination (selected) — count & sample ===")
noinc = [p["pl_name"] for p in planets if not ne(p["pl_orbincl"])]
print(f"   count={len(noinc)}; {noinc[:12]}")
print()
print("=== planets missing radius (selected) ===")
norad = [p["pl_name"] for p in planets if not ne(p["pl_rade"])]
print(f"   count={len(norad)}; {norad}")
