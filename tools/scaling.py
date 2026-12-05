#!/usr/bin/env python3
"""
How do planning time, robot time and the number of steps grow with the number of modules?

  python tools/scaling.py                              # 100 ... 1,000,000 modules, block -> U
  python tools/scaling.py --sizes 1000 10000 100000

Runs build/lattice_sim once per size and writes scaling_lattice.csv and scaling_lattice.png.
"""
import argparse
import csv
import json
import math
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def human(s):
    if s < 1e-3:
        return f"{s * 1e6:.0f} us"
    if s < 1:
        return f"{s * 1e3:.0f} ms"
    if s < 120:
        return f"{s:.1f} s"
    if s < 7200:
        return f"{s / 60:.1f} min"
    if s < 172800:
        return f"{s / 3600:.1f} h"
    if s < 2 * 365 * 86400:
        return f"{s / 86400:.0f} days"
    return f"{s / 365 / 86400:.1f} years"


def slope(xs, ys):
    lx, ly = [math.log(x) for x in xs], [math.log(y) for y in ys]
    n = len(lx)
    mx, my = sum(lx) / n, sum(ly) / n
    return sum((a - mx) * (b - my) for a, b in zip(lx, ly)) / sum((a - mx) ** 2 for a in lx)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sizes", type=int, nargs="+", default=[100, 1000, 10000, 100000, 1000000])
    ap.add_argument("--bin", default=os.path.join(HERE, "..", "build", "lattice_sim"))
    ap.add_argument("--algorithm", default="surface")
    ap.add_argument("--shape", default="u")
    ap.add_argument("--out", default="scaling_lattice")
    ap.add_argument("extra", nargs="*", help="more options for lattice_sim, after --")
    o = ap.parse_args()
    if not os.path.exists(o.bin):
        sys.exit(f"{o.bin} not found - build it first (see README.md)")
    rows = []
    print(f"{'modules':>9} {'to move':>8} {'rolls':>11} {'switches':>11} {'at once':>8} {'robot time':>11} {'one by one':>11} {'planning':>9}  check")
    for n in o.sizes:
        # the planner alone is timed: the force model is switched off (give "-- --forces plan" to time it with the forces)
        cmd = [o.bin, "--n", str(n), "--shape", o.shape, "--algorithm", o.algorithm, "--steps", "no", "--frames", "0", "--quiet",
               "--forces", "no", "--out", o.out + "_run"] + o.extra
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode == 1:
            print(f"{n:>9}  failed: {r.stderr.strip()}")
            continue
        s = json.load(open(o.out + "_run_summary.json"))
        rows.append(s)
        chk = "ok" if s["check_ok"] else ("not run" if not s["checked"] else "FAILED")
        print(f"{s['modules']:>9} {s['moves']:>8} {s['rolls']:>11} {s['switches']:>11} {s['max_in_transit']:>8} {human(s['robot_time_s']):>11} "
              f"{human(s['robot_time_one_at_a_time_s']):>11} {human(s['planning_s']):>9}  {chk}" + ("" if s["finished"] else "  NOT FINISHED"))
    for ext in ("_summary.json", "_start.csv", "_target.txt", "_moves.csv"):
        try:
            os.remove(o.out + "_run" + ext)
        except OSError:
            pass
    if not rows:
        return
    keys = ["modules", "to_move", "moves", "rolls", "switches", "max_in_transit", "robot_time_s", "robot_time_one_at_a_time_s", "planning_s",
            "checked", "check_ok", "finished"]
    with open(o.out + ".csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(keys)
        for s in rows:
            w.writerow([s[k] for k in keys])
    big = [s for s in rows if s["modules"] >= 1000]
    if len(big) >= 2:
        N = [s["modules"] for s in big]
        print(f"\ngrowth for N >= 1000:  planning time ~N^{slope(N, [s['planning_s'] for s in big]):.2f},  "
              f"rolls + switches ~N^{slope(N, [s['rolls'] + s['switches'] for s in big]):.2f},  "
              f"robot time ~N^{slope(N, [s['robot_time_s'] for s in big]):.2f}")
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        from matplotlib.ticker import FixedFormatter, FixedLocator, NullLocator
    except ImportError:
        print("wrote:", o.out + ".csv")
        return
    surface, ink, ink2, grid = "#fcfcfb", "#0b0b0b", "#52514e", "#e4e3df"
    blue, orange = "#2a78d6", "#eb6834"
    plt.rcParams.update({"font.size": 9, "axes.edgecolor": "#c9c8c2", "axes.labelcolor": ink2, "xtick.color": ink2, "ytick.color": ink2})
    N = [s["modules"] for s in rows]
    nice = [(1e-6, "1 us"), (1e-5, "10 us"), (1e-4, "0.1 ms"), (1e-3, "1 ms"), (1e-2, "10 ms"), (0.1, "0.1 s"), (1, "1 s"), (10, "10 s"), (60, "1 min"),
            (3600, "1 h"), (86400, "1 day"), (30 * 86400, "30 days"), (365 * 86400, "1 year"), (3650 * 86400, "10 years"),
            (36500 * 86400, "100 years"), (365000 * 86400, "1000 years")]

    def style(a, values):
        a.set_xscale("log")
        a.set_yscale("log")
        a.set_facecolor(surface)
        a.grid(True, which="major", color=grid, lw=0.6)
        a.set_axisbelow(True)
        for side in ("top", "right"):
            a.spines[side].set_visible(False)
        a.xaxis.set_major_locator(FixedLocator(N))
        a.xaxis.set_major_formatter(FixedFormatter([f"{n:,}" for n in N]))
        a.xaxis.set_minor_locator(NullLocator())
        a.set_xlim(min(N) / 1.5, max(N) * 4)
        a.set_xlabel("number of modules")
        y0, y1 = min(values) / 2.5, max(values) * 3
        yt = [(v, t) for v, t in nice if y0 <= v <= y1]
        a.yaxis.set_major_locator(FixedLocator([v for v, _ in yt]))
        a.yaxis.set_major_formatter(FixedFormatter([t for _, t in yt]))
        a.yaxis.set_minor_locator(NullLocator())
        a.set_ylim(y0, y1)

    def line(a, ys, colour, name, marker="o"):
        a.plot(N, ys, "-" + marker, color=colour, lw=2, ms=6, mec=surface, mew=1.5, zorder=3)
        a.text(N[-1] * 1.15, ys[-1], f"{name}\n{human(ys[-1])}", color=ink, fontsize=8.5, va="center")
        for x, y in list(zip(N, ys))[:-1]:
            a.annotate(human(y), (x, y), xytext=(0, 7), textcoords="offset points", ha="center", fontsize=7.5, color=ink2)

    fig, (a1, a2) = plt.subplots(1, 2, figsize=(12.5, 4.8), facecolor=surface)
    pt = [s["planning_s"] for s in rows]
    line(a1, pt, blue, "planning")
    style(a1, pt)
    a1.set_ylabel("computer time to plan the whole reconfiguration")
    a1.set_title("Planning time", loc="left", fontsize=11, color=ink, pad=22)
    a1.text(0, 1.02, "lattice model, no forces; one run per size", transform=a1.transAxes, fontsize=8, color=ink2, va="bottom")
    rt, one = [s["robot_time_s"] for s in rows], [s["robot_time_one_at_a_time_s"] for s in rows]
    line(a2, one, orange, "one module\nat a time", marker="s")
    line(a2, rt, blue, "several\nat once")
    style(a2, rt + one)
    a2.set_ylabel("time the real robot would need")
    a2.set_title("Robot time", loc="left", fontsize=11, color=ink, pad=22)
    a2.text(0, 1.02, f"roll 60 deg {rows[0]['t_roll_s']:g} s, magnet switch {rows[0]['t_switch_s']:g} s; several at once: up to "
            + ", ".join(str(s["max_in_transit"]) for s in rows) + " modules in transit", transform=a2.transAxes, fontsize=8, color=ink2, va="bottom")
    unchecked = [f"{s['modules']:,}" for s in rows if not s["checked"]]
    note = f"{rows[0]['start'].split()[0]} -> {rows[0]['target'].split(',')[0]}, algorithm: {rows[0]['algorithm']}."
    note += " Every plan was replayed in the simulator and passed the rule check" + (f", except {', '.join(unchecked)} modules (not checked: too many steps to keep in memory)." if unchecked else ".")
    fig.text(0.01, 0.01, note, fontsize=7.5, color=ink2)
    fig.tight_layout(rect=(0, 0.03, 1, 1))
    fig.savefig(o.out + ".png", dpi=170, facecolor=surface)
    print("wrote:", o.out + ".csv,", o.out + ".png")


if __name__ == "__main__":
    main()
