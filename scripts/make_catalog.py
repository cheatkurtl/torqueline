#!/usr/bin/env python3
"""Writes data/catalog/ktm.csv: every KTM EXC model year 2000-2026 (plus the XC-W two-strokes that carry on the small classes).

Weights, seat heights and wheelbases are published figures. Columns named in `est` are estimates: crank power throughout,
and values carried over from the neighbouring model year where no figure was found.
"""
import pathlib

# mass by year; a gap means "same as the year before"
M = {
    "125 EXC": (125, 124.8, 2, 36, {2000: 100, 2001: 104, 2003: 101.4, 2005: 98.6, 2008: 97, 2012: 95, 2015: 94}, 2000, 2016),
    "125 XC-W": (125, 124.8, 2, 38, {2017: 91, 2025: 102}, 2017, 2026),
    "150 XC-W": (150, 143.9, 2, 39, {2017: 91.5, 2021: 96.8, 2025: 102}, 2017, 2026),
    "150 EXC": (150, 143.7, 2, 39, {2020: 96.8}, 2020, 2025),
    "200 EXC": (200, 193, 2, 44, {2000: 101, 2003: 102.4, 2005: 99.8, 2008: 97, 2014: 99.5}, 2000, 2016),
    "250 EXC": (250, 249, 2, 49, {2000: 109, 2003: 108.2, 2004: 105.2, 2005: 102.6, 2008: 100.8, 2011: 103, 2012: 104, 2014: 101.9,
                                  2017: 100, 2018: 103, 2021: 103.9, 2022: 103.4}, 2000, 2025),
    "250 XC-W": (250, 249, 2, 49, {2026: 106}, 2026, 2026),
    "300 EXC": (300, 293.2, 2, 53, {2000: 109, 2003: 108.2, 2004: 105.2, 2005: 102.8, 2007: 102.6, 2008: 105.7, 2009: 103.1, 2012: 104,
                                    2014: 102.1, 2017: 100, 2018: 103, 2020: 103.4, 2024: 104.4}, 2000, 2026),
    "380 EXC": (380, 368, 2, 57, {2000: 109}, 2000, 2002),
    "250 EXC Racing": (250, 249.6, 4, 34, {2002: 116.7, 2004: 115.7, 2005: 113.7, 2006: 113.5}, 2002, 2006),
    "250 EXC-F": (250, 248.6, 4, 38, {2007: 107.2, 2008: 105.7, 2012: 107.5, 2014: 105.5, 2017: 103, 2021: 103.5, 2022: 103,
                                      2024: 106}, 2007, 2026),
    "350 EXC-F": (350, 349.7, 4, 46, {2012: 108.5, 2014: 109.5, 2015: 107.2, 2017: 104, 2020: 103.8, 2024: 106}, 2012, 2026),
    "400 EXC Racing": (400, 398, 4, 43, {2000: 112, 2003: 117.2, 2005: 113.5}, 2000, 2007),
    "400 EXC": (400, 393.4, 4, 45, {2009: 113.9}, 2009, 2011),
    "450 EXC Racing": (450, 447.9, 4, 50, {2003: 118.2, 2004: 117.2, 2005: 113.5}, 2003, 2007),
    "450 EXC": (450, 449.3, 4, 53, {2008: 113.5, 2009: 113.9, 2012: 111, 2013: 112, 2014: 111}, 2008, 2016),
    "450 EXC-F": (450, 449.3, 4, 55, {2017: 106, 2020: 105.5, 2024: 107.5}, 2017, 2026),
    "520 EXC Racing": (520, 510.4, 4, 54, {2000: 112}, 2000, 2002),
    "525 EXC Racing": (525, 510.4, 4, 56, {2003: 118.2, 2004: 117.2, 2005: 113.8}, 2003, 2007),
    "530 EXC": (530, 510.4, 4, 58, {2008: 113.9}, 2008, 2011),
    "500 EXC": (500, 510.4, 4, 60, {2012: 111.5, 2013: 112.5, 2014: 111.5}, 2012, 2016),
    "500 EXC-F": (500, 510.9, 4, 63, {2017: 106.5, 2020: 105.6, 2024: 108.2}, 2017, 2026),
}
SKIP = {("125 XC-W", y) for y in range(2020, 2025)} | {("150 XC-W", 2020), ("150 XC-W", 2024), ("400 EXC Racing", 2003)}
SURE_GAP = {2002, 2024, 2025, 2026}  # years without a full data sheet: the weight is an estimate
KNOWN = {("300 EXC", 2024), ("300 EXC", 2025), ("300 EXC", 2026), ("500 EXC-F", 2026)}


def seat(y, four):
    if y < 2008:
        return 925
    if y == 2008:
        return 960
    if y < 2012:
        return 985
    return 970 if four and y < 2017 else 963 if y >= 2024 else 960


def wheelbase(n, y, four):
    if n in (125, 150, 200):
        return 1461 if y < 2004 else 1471
    if y >= 2012 or y < 2004:
        return 1482 if y >= 2012 else 1481
    return 1475 if not four or y >= 2009 or n == 250 else 1481


def gears(name, n, y, four):
    return 5 if not four and n in (250, 300, 380) and y < 2011 or name == "350 EXC-F" and y == 2012 else 6


rows = []
for name, (n, cc, st, ps, mass, a, b) in M.items():
    kg = None
    for y in range(a, b + 1):
        kg = mass.get(y, kg)
        if (name, y) in SKIP:
            continue
        label = name
        if name in ("250 EXC", "300 EXC") and 2018 <= y <= 2022 or name == "150 EXC" and y <= 2022 or name == "150 XC-W" and 2021 <= y <= 2022:
            label += " TPI"
        if name in ("450 EXC", "530 EXC") and y == 2008:
            label += "-R"
        if name == "300 EXC" and y == 2008:
            label += "-E"
        vol = 297 if name == "300 EXC" and y < 2004 else 249.9 if name == "250 EXC-F" and y >= 2021 else cc
        four = st == 4
        # later engines of the same size rev a little freer
        p = ps * (1 + .10 * max(0, min(1, (y - a) / 14)) if four else 1 + .05 * max(0, min(1, (y - 2000) / 17)))
        est = "ps" + ("+kg" if y in SURE_GAP and (name, y) not in KNOWN else "")
        rows.append(f"KTM,{label},{name},{y},{vol},{st},{p:.0f},{kg},{seat(y, four)},{wheelbase(n, y, four)},{gears(name, n, y, four)},Enduro,{est}")
out = pathlib.Path(__file__).resolve().parent.parent / "data" / "catalog" / "ktm.csv"
out.write_text("# brand,model,family,year,ccm,strokes,ps,kg,seat_mm,wheelbase_mm,gears,category,estimated\n" + "\n".join(rows) + "\n", encoding="utf-8", newline="\n")
print(len(rows), "model years")
