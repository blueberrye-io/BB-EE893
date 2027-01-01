#!/usr/bin/env python3
"""Evaluate a log of the ManySensors sketch (written by log_serial.py).

    python3 tools/evaluate.py messung.csv [--plots DIR] [--from HH:MM --to HH:MM]

Prints a table per EE893 (serial number, mean, deviation from the median of all EE893, deviation from each
reference sensor, failed reads) and a summary of the spread. With --plots it draws the time series, the spread
and old against new. Needs numpy; the plots need matplotlib.
"""
import csv
import datetime
import sys
from collections import defaultdict

import numpy as np


def read(path, start=None, end=None):
    ids, ee, ref = {}, defaultdict(list), defaultdict(list)
    bad = defaultdict(int)
    with open(path, encoding="utf-8") as f:
        for z in csv.reader(f, delimiter=";"):
            if len(z) < 3:
                continue
            try:
                t = datetime.datetime.fromisoformat(z[0])
            except ValueError:
                continue
            if (start and t.time() < start) or (end and t.time() > end):
                continue
            kind = z[1]
            if kind == "ID" and len(z) >= 5 and z[2].isdigit():
                ids[int(z[2])] = z[4] if z[4] != "no answer" else ""
            elif kind == "D" and len(z) >= 8 and z[3].isdigit():
                n = int(z[3])
                if z[7] == "0" and not int(z[6]) & 0x08:
                    ee[n].append((t, float(z[4]), float(z[5])))
                else:
                    bad[n] += 1
            elif kind in ("S41", "S30") and len(z) >= 4 and z[3]:
                try:
                    ref[kind].append((t, float(z[3])))
                except ValueError:
                    pass
    return ids, ee, ref, bad


def on_grid(series, grid):
    """Value of a series at the times of the grid (nearest earlier sample, at most 30 s old)."""
    ts = np.array([s[0].timestamp() for s in series])
    vs = np.array([s[-1] for s in series])
    i = np.searchsorted(ts, grid, side="right")-1
    out = np.where(i >= 0, vs[np.clip(i, 0, len(vs)-1)], np.nan)
    out[(i < 0) | (grid-ts[np.clip(i, 0, len(ts)-1)] > 30)] = np.nan
    return out


def main(argv):
    opt = {}
    for key in ("--plots", "--from", "--to"):
        if key in argv:
            k = argv.index(key)
            opt[key] = argv[k+1]
            argv = argv[:k]+argv[k+2:]
    if len(argv) != 1:
        print(__doc__)
        return 2
    clock = lambda s: datetime.time(*map(int, s.split(":"))) if s else None
    ids, ee, ref, bad = read(argv[0], clock(opt.get("--from")), clock(opt.get("--to")))
    if not ee:
        print("no EE893 values in the file")
        return 1
    t0 = min(v[0][0] for v in ee.values()).timestamp()
    t1 = max(v[-1][0] for v in ee.values()).timestamp()
    grid = np.arange(t0, t1+1, 15.0)
    names = sorted(ee)
    M = np.array([on_grid(ee[n], grid) for n in names])               # averaged value of every sensor
    median = np.nanmedian(M, axis=0)
    R = {k: on_grid(v, grid) for k, v in ref.items()}
    print("%d EE893, %d rounds, %.1f h; references: %s" % (len(names), len(grid), (t1-t0)/3600, ", ".join(sorted(R)) or "none"))
    print("| No. | serial | mean ppm | to median ppm | " + " | ".join("to %s ppm" % k for k in sorted(R)) + " | noise ppm | failed |")
    print("|---:|:---|---:|---:|" + "---:|"*len(R) + "---:|---:|")
    offs = []
    for n, m in zip(names, M):
        d = np.nanmean(m-median)
        offs.append(d)
        noise = np.nanstd(np.diff(m))/np.sqrt(2)
        cols = ["%+.0f" % np.nanmean(m-R[k]) for k in sorted(R)]
        print("| %d | %s | %.0f | %+.0f | %s | %.1f | %d |" % (n, ids.get(n, ""), np.nanmean(m), d, " | ".join(cols), noise, bad.get(n, 0)) if R else
              "| %d | %s | %.0f | %+.0f | %.1f | %d |" % (n, ids.get(n, ""), np.nanmean(m), d, noise, bad.get(n, 0)))
    offs = np.array(offs)
    level = np.nanmean(median)
    spec = 50+0.02*level
    print("\nspread of the EE893 among each other: standard deviation %.0f ppm, from %+.0f to %+.0f ppm" % (offs.std(ddof=1) if len(offs) > 1 else 0, offs.min(), offs.max()))
    print("data sheet at %.0f ppm: +-%.0f ppm; outside of it (against the median): %d of %d" % (level, spec, int((np.abs(offs) > spec).sum()), len(offs)))
    for k in sorted(R):
        d = median-R[k]
        ok = ~np.isnan(d)
        if ok.sum() > 10:
            slope, icpt = np.polyfit(R[k][ok], median[ok], 1)
            print("median of the EE893 against %s: mean difference %+.0f ppm, slope %.3f, offset %+.0f ppm" % (k, np.nanmean(d), slope, icpt))
    if "--plots" in opt:
        import os
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        os.makedirs(opt["--plots"], exist_ok=True)
        h = (grid-t0)/3600
        f, a = plt.subplots(figsize=(9, 4))
        for m in M:
            a.plot(h, m, color="#2980b9", lw=.6, alpha=.5)
        a.plot(h, median, color="#1a5276", lw=1.6, label="EE893, median of %d" % len(names))
        for k, c in zip(sorted(R), ("#c0392b", "#e67e22")):
            a.plot(h, R[k], color=c, lw=1.4, label={"S41": "SCD41", "S30": "SCD30"}.get(k, k))
        a.set(xlabel="time in h", ylabel="CO2 in ppm"); a.legend(frameon=False); a.grid(True, color="#dddddd")
        f.savefig(os.path.join(opt["--plots"], "zeitverlauf.svg"), bbox_inches="tight")
        f, a = plt.subplots(figsize=(6, 3.4))
        a.bar(range(1, len(offs)+1), np.sort(offs), color="#2980b9")
        for y in (spec, -spec):
            a.axhline(y, color="#c0392b", ls="--", lw=1)
        a.set(xlabel="sensors, sorted", ylabel="deviation from the median in ppm"); a.grid(True, axis="y", color="#dddddd")
        f.savefig(os.path.join(opt["--plots"], "streuung.svg"), bbox_inches="tight")
        for k in sorted(R):
            f, a = plt.subplots(figsize=(4.6, 4.4))
            a.plot(R[k], median, ".", ms=2, color="#2980b9")
            lim = [np.nanmin(R[k]), np.nanmax(R[k])]
            a.plot(lim, lim, color="#7f8c8d", lw=1)
            a.set(xlabel={"S41": "SCD41", "S30": "SCD30"}.get(k, k)+" in ppm", ylabel="EE893 (median) in ppm"); a.grid(True, color="#dddddd")
            f.savefig(os.path.join(opt["--plots"], "alt_gegen_%s.svg" % k.lower()), bbox_inches="tight")
        print("plots in", opt["--plots"])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
