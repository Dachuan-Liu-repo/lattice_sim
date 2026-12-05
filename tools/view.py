#!/usr/bin/env python3
"""
Pictures of a lattice_sim run: how the modules move.

  python tools/view.py lattice                 # all pictures of the run "lattice"
  python tools/view.py big --no-gif            # skip the animation
  python tools/movie.py --n 1000               # the long movie with a close-up (runs lattice_sim itself)

Reads PREFIX_summary.json, _start.csv, _target.txt, _moves.csv, _frames.csv (and _steps.csv if it is there).
Writes
  PREFIX_story.png     six moments from start to end
  PREFIX.gif           a short animation of the whole run
  PREFIX_timeline.png  how many modules are in transit, and how many have arrived, over time
  PREFIX_routes.png    every route that was rolled, coloured by departure time (needs _steps.csv)

Every module is drawn as a short cylinder: blue = in place from the start, green = arrived,
grey = still has to leave, orange = in transit; pale rings = target sites that are still empty.
"""
import argparse
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import numpy as np

S3 = math.sqrt(3) / 2
C_BG, C_INK, C_INK2, C_GRID = "#fcfcfb", "#0b0b0b", "#52514e", "#e4e3df"


def xy(q, r):
    return np.asarray(q, float) + 0.5 * np.asarray(r, float), S3 * np.asarray(r, float)


def human(s):
    if s < 120:
        return f"{s:.0f} s"
    if s < 7200:
        return f"{s / 60:.1f} min"
    if s < 172800:
        return f"{s / 3600:.1f} h"
    if s < 2 * 365 * 86400:
        return f"{s / 86400:.1f} days"
    return f"{s / 86400 / 365:.1f} years"


def time_unit(T):
    for limit, div, name in ((120, 1, "seconds"), (7200, 60, "minutes"), (172800, 3600, "hours"), (2 * 365 * 86400, 86400, "days")):
        if T < limit:
            return div, name
    return 365 * 86400, "years"


def table(path, cols, **kw):
    a = np.loadtxt(path, delimiter=",", skiprows=1, usecols=cols, ndmin=2, **kw)
    return a


class Run:
    def __init__(self, prefix):
        self.prefix = prefix
        self.info = json.load(open(prefix + "_summary.json"))
        s = table(prefix + "_start.csv", (0, 1, 2)).astype(int)
        s = s[np.argsort(s[:, 0])]
        self.n = len(s)
        self.sq, self.sr = s[:, 1], s[:, 2]
        t = np.loadtxt(prefix + "_target.txt", comments="#", ndmin=2).astype(int)
        self.tq, self.tr = t[:, 0], t[:, 1]
        # which modules already stand on a target site
        q0, r0 = min(self.sq.min(), self.tq.min()), min(self.sr.min(), self.tr.min())
        w = max(self.sq.max(), self.tq.max()) - q0 + 1
        tkey = np.zeros((max(self.sr.max(), self.tr.max()) - r0 + 1) * w, bool)
        tkey[(self.tr - r0) * w + (self.tq - q0)] = True
        self.keeper = tkey[(self.sr - r0) * w + (self.sq - q0)]
        mv = table(prefix + "_moves.csv", (0, 1, 2, 3, 4, 5, 6))
        self.mod = mv[:, 0].astype(int)
        self.dq, self.dr = mv[:, 3].astype(int), mv[:, 4].astype(int)
        self.dep, self.arr = mv[:, 5], mv[:, 6]
        self.T = float(self.arr.max()) if len(mv) else 0.0
        self.dt = float(self.info.get("frame_dt_s", 0.0))
        self.F = int(self.info.get("frames", 0)) if self.dt > 0 else 0
        allx, ally = xy(np.concatenate([self.sq, self.tq]), np.concatenate([self.sr, self.tr]))
        self.box = (allx.min() - 2.5, allx.max() + 2.5, ally.min() - 2.5, ally.max() + 2.5)
        self.sx, self.sy = xy(self.sq, self.sr)
        self.dx, self.dy = xy(self.dq, self.dr)


# ---------------------------------------------------------------- the pictures
def story(run):
    import movie
    return movie.story(movie.Run(run.prefix), run.prefix + "_story.png")


def animation(run, n_frames, width):
    import movie
    return movie.small_animation(movie.Run(run.prefix), run.prefix + ".gif", n_frames, width)


def timeline(run):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    if not len(run.mod):
        return None
    div, unit = time_unit(run.T)
    ev = np.concatenate([np.column_stack([run.dep, np.ones(len(run.dep))]), np.column_stack([run.arr, -np.ones(len(run.arr))])])
    ev = ev[np.lexsort((ev[:, 1], ev[:, 0]))]
    t = np.concatenate([[0.0], ev[:, 0]]) / div
    moving = np.concatenate([[0.0], np.cumsum(ev[:, 1])])
    arr = np.sort(run.arr) / div
    plt.rcParams.update({"font.size": 9, "axes.edgecolor": "#c9c8c2", "axes.labelcolor": C_INK2, "xtick.color": C_INK2, "ytick.color": C_INK2})
    fig, (a1, a2) = plt.subplots(2, 1, figsize=(9.5, 5.6), sharex=True, facecolor=C_BG)
    for a in (a1, a2):
        a.set_facecolor(C_BG)
        a.grid(True, color=C_GRID, lw=0.6)
        a.set_axisbelow(True)
        for side in ("top", "right"):
            a.spines[side].set_visible(False)
    a1.step(t, moving, where="post", color="#eb6834", lw=1.4)
    a1.set_ylabel("modules in transit")
    a1.set_ylim(0, max(moving) * 1.15 + 0.5)
    i = run.info
    cap = i.get("max_movers", 0)
    a1.set_title(f"At most {i['max_in_transit']} in transit at once" + (f" (limit {cap})" if cap else " (no limit, only the spacing rules)")
                 + f", {i['mean_in_transit']:.1f} on average", loc="left", fontsize=10, color=C_INK)
    a2.step(np.concatenate([[0.0], arr]), np.arange(len(arr) + 1), where="post", color="#1baf7a", lw=1.8)
    a2.set_ylabel("modules arrived")
    a2.set_ylim(0, len(arr) * 1.05)
    a2.set_xlabel(f"time on the real robot ({unit})")
    a2.set_xlim(0, run.T / div)
    a2.set_title(f"All {len(arr)} modules that have to move arrive within {human(run.T)}", loc="left", fontsize=10, color=C_INK)
    fig.suptitle(f"{i['modules']} modules, {i['start']} -> {i['target']}", fontsize=10, color=C_INK2, x=0.01, ha="left")
    fig.tight_layout(rect=(0, 0, 1, 0.96))
    path = run.prefix + "_timeline.png"
    fig.savefig(path, dpi=150, facecolor=C_BG)
    plt.close(fig)
    return path


def routes(run):
    path_in = run.prefix + "_steps.csv"
    if not os.path.exists(path_in):
        return None
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.collections import LineCollection
    from matplotlib.colors import LinearSegmentedColormap
    st = table(path_in, (0, 2, 3, 4, 5))
    st = st[(st[:, 1] != st[:, 3]) | (st[:, 2] != st[:, 4])]          # rolls only
    if not len(st):
        return None
    dep = np.zeros(run.n)
    dep[run.mod] = run.dep
    fx, fy = xy(st[:, 1], st[:, 2])
    tx, ty = xy(st[:, 3], st[:, 4])
    segs = np.stack([np.column_stack([fx, fy]), np.column_stack([tx, ty])], axis=1)
    div, unit = time_unit(run.T)
    w, h = run.box[1] - run.box[0], run.box[3] - run.box[2]
    fw = 8.5
    fig, ax = plt.subplots(figsize=(fw, fw * h / w + 1.0), facecolor=C_BG)
    ax.set_xlim(run.box[0], run.box[1])
    ax.set_ylim(run.box[2], run.box[3])
    ax.set_aspect("equal")
    ax.axis("off")
    size = (72 * fw / w) ** 2 * 0.62                                  # marker area for a disc of one lattice pitch
    ax.scatter(*xy(run.tq, run.tr), s=size, color="#dff1ea", linewidths=0, marker="o")
    surplus = ~run.keeper
    ax.scatter(run.sx[surplus], run.sy[surplus], s=size, color="#deddd8", linewidths=0, marker="o")
    cmap = LinearSegmentedColormap.from_list("one_hue", ["#a9cdf4", "#2a78d6", "#0d2f5c"])   # one hue, light -> dark
    lc = LineCollection(segs, array=dep[st[:, 0].astype(int)] / div, cmap=cmap, linewidths=max(0.35, min(1.4, 60 / math.sqrt(run.n))), alpha=0.9)
    ax.add_collection(lc)
    cb = fig.colorbar(lc, ax=ax, orientation="horizontal", fraction=0.035, pad=0.02, aspect=50)
    cb.set_label(f"departure time of the module ({unit})", fontsize=8, color=C_INK2)
    cb.ax.tick_params(labelsize=8, colors=C_INK2)
    cb.outline.set_visible(False)
    i = run.info
    ax.set_title(f"{i['modules']} modules, {i['start']} -> {i['target']}: all {len(run.mod)} routes ({i['rolls']:,} rolls)\n"
                 "grey = where modules left, pale green = the target, lines = routes (light = early, dark = late)",
                 fontsize=9, color=C_INK, loc="left")
    fig.tight_layout()
    out = run.prefix + "_routes.png"
    fig.savefig(out, dpi=150, facecolor=C_BG)
    plt.close(fig)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("prefix")
    ap.add_argument("--gif-frames", type=int, default=120, help="frames in the animation (at most what the run recorded)")
    ap.add_argument("--width", type=int, default=720, help="width of the animation in pixels")
    ap.add_argument("--no-gif", action="store_true")
    o = ap.parse_args()
    run = Run(o.prefix)
    if not run.F:
        print("note: the run has no frames (it was made with --frames 0): only the start can be drawn, and no animation")
    wrote = [story(run)]
    if not o.no_gif:
        wrote.append(animation(run, o.gif_frames, o.width))
    wrote.append(timeline(run))
    wrote.append(routes(run))
    print("wrote:", ", ".join(w for w in wrote if w))


if __name__ == "__main__":
    main()
