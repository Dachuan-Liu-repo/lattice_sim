#!/usr/bin/env python3
"""
Tests of the framework.

  python tools/run_tests.py            # everything (about 900 runs, a few minutes)
  python tools/run_tests.py --quick    # a small selection (a few seconds)

1. Many start / target combinations: the plan of every run must pass the simulator's rule check,
   and the run must finish - except for U shapes whose opening is one module wide, which this
   kind of module cannot form (it cannot roll out of a gap that narrow).
2. Broken plans: a correct run is damaged in different ways (a step too early, a missing magnet
   switch, a module started while its neighbour is passing, ...). The check must reject every one.
"""
import argparse
import csv
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", default=os.path.join(HERE, "..", "build", "lattice_sim"))
    ap.add_argument("--quick", action="store_true")
    o = ap.parse_args()
    if not os.path.exists(o.bin):
        sys.exit(f"{o.bin} not found - build it first (see README.md)")
    tmp = tempfile.mkdtemp(prefix="lattice_tests_")
    failures = []

    def run(args, prefix="t"):
        # parts 1 and 2 test the rules of the lattice, so they run without the force model (part 3 tests that)
        r = subprocess.run([o.bin, "--out", os.path.join(tmp, prefix), "--quiet", "--frames", "0", "--forces", "no"] + args, capture_output=True, text=True)
        if r.returncode == 1:
            return None, r.stderr.strip()
        return json.load(open(os.path.join(tmp, prefix + "_summary.json"))), ""

    # ------------------------------------------------------------------ 1. shapes
    blocks = [(3, 4), (4, 5), (5, 6), (6, 8), (7, 9), (9, 12), (12, 15)]
    if not o.quick:
        blocks += [(16, 20), (20, 31), (28, 36), (40, 50), (13, 40), (30, 12)]
    caps = (0,) if o.quick else (0, -1, 1)
    n_ok = n_impossible = 0
    for rows, cols in blocks:
        n = rows * cols
        cases = []
        for uw in sorted({cols, cols + 2, cols + 5, max(4, cols - 2), max(4, cols - 5), cols * 2}):
            for ut in sorted({1, 2, 3, max(1, uw // 4), max(1, uw // 3), max(1, uw // 6)}):
                if uw - 2 * ut >= 1 and n >= uw * ut + 2 * ut:
                    cases.append((["--u-width", str(uw), "--u-thick", str(ut)], f"U width {uw} walls {ut}", uw - 2 * ut == 1))
        if n <= 320:
            cases.append((["--shape", "line"], "line", False))
        for rw in sorted({max(2, cols // 2), cols + 3, max(2, cols // 3)}):
            cases.append((["--shape", "rect", "--rect-width", str(rw)], f"rectangle width {rw}", False))
        for extra, name, narrow in cases:
            for cap in caps:
                label = f"{rows} x {cols} -> {name}, cap {cap}"
                s, err = run(["--rows", str(rows), "--cols", str(cols), "--verify", "yes", "--steps", "no", "--max-movers", str(cap)] + extra)
                if s is None:
                    failures.append((label, "error: " + err))
                elif not s["check_ok"]:
                    failures.append((label, "the plan breaks a rule"))
                elif not s["finished"] and not narrow:
                    failures.append((label, f"not finished: {s['moves']} of {s['to_move']} moves"))
                elif not s["finished"]:
                    n_impossible += 1
                else:
                    n_ok += 1
    print(f"shapes: {n_ok} runs finished and passed the rule check; {n_impossible} runs with a one-module-wide opening stopped, as they must")

    # ------------------------------------------------------------------ 2. broken plans must be rejected
    base = os.path.join(tmp, "good")
    subprocess.run([o.bin, "--rows", "9", "--cols", "12", "--max-movers", "-1", "--steps", "yes", "--frames", "0", "--forces", "no", "--quiet", "--out", base], check=False)

    def check(prefix, extra=()):
        r = subprocess.run([o.bin, "--check", prefix] + list(extra), capture_output=True, text=True)
        lines = r.stdout.strip().splitlines()
        return r.returncode, (lines[-1].strip() if lines else r.stderr.strip())

    code, text = check(base)
    if code != 0:
        failures.append(("check of an untouched run", text))
    steps = list(csv.reader(open(base + "_steps.csv")))
    moves = list(csv.reader(open(base + "_moves.csv")))
    head_s, steps = steps[0], steps[1:]
    head_m, moves = moves[0], moves[1:]
    by_mod = {}
    for i, r in enumerate(steps):
        by_mod.setdefault(r[0], []).append(i)
    order = sorted(range(len(moves)), key=lambda k: float(moves[k][5]))   # by departure

    def write(name, st, mv):
        p = os.path.join(tmp, name)
        for ext in ("_start.csv", "_target.txt", "_summary.json"):
            shutil.copy(base + ext, p + ext)
        with open(p + "_steps.csv", "w", newline="") as f:
            csv.writer(f).writerows([head_s] + st)
        with open(p + "_moves.csv", "w", newline="") as f:
            csv.writer(f).writerows([head_m] + mv)
        return p

    def copy():
        return [list(r) for r in steps], [list(r) for r in moves]

    def shifted(k, dt):
        """the whole trip of the k-th departing module, dt seconds earlier"""
        st, mv = copy()
        m = moves[order[k]][0]
        for i in by_mod[m]:
            st[i][8], st[i][9] = repr(float(st[i][8]) - dt), repr(float(st[i][9]) - dt)
        mv[order[k]][5], mv[order[k]][6] = repr(float(mv[order[k]][5]) - dt), repr(float(mv[order[k]][6]) - dt)
        return st, mv

    broken = []
    m_first = moves[order[0]][0]
    rolls = [i for i in by_mod[m_first] if steps[i][1] == "roll"]
    switches = [i for i in by_mod[m_first] if steps[i][1] == "switch"]

    st, mv = copy()                                   # a roll that starts before the magnet has switched
    i = next(i for i in rolls if i - 1 in switches)
    st[i][8], st[i][9] = repr(float(st[i][8]) - 5.0), repr(float(st[i][9]) - 5.0)
    broken.append(("a roll starts before the magnet switch has ended", write("b1", st, mv), ()))

    st, mv = copy()                                   # a magnet switch is left out
    del st[switches[0]]
    broken.append(("a magnet switch is missing", write("b2", st, mv), ()))

    st, mv = copy()                                   # a roll to a site that is not next to the module
    st[rolls[0]][4] = str(int(st[rolls[0]][4]) + 3)
    broken.append(("a roll jumps three sites", write("b3", st, mv), ()))

    st, mv = copy()                                   # a magnet switch done in one second
    st[switches[0]][9] = repr(float(st[switches[0]][8]) + 1.0)
    broken.append(("a magnet switch takes one second", write("b4", st, mv), ()))

    st, mv = copy()                                   # the module arrives holding the wrong neighbour
    mv[order[0]][9] = str(int(mv[order[0]][9]) + 1)
    broken.append(("the arrival names the wrong neighbour", write("b5", st, mv), ()))

    st, mv = copy()                                   # the steps are given to a module in the middle of the block
    start = list(csv.reader(open(base + "_start.csv")))[1:]
    moving = {r[0] for r in moves}
    inner = next(r[0] for r in start if r[0] not in moving)
    for i in by_mod[m_first]:
        st[i][0] = inner
    mv[order[0]][0] = inner
    broken.append(("a module that is not there does the steps", write("b6", st, mv), ()))

    late = [k for k in range(len(order)) if float(moves[order[k]][5]) > 0]
    for j, k in enumerate(late[:: max(1, len(late) // 6)][:6]):   # modules sent off much too early
        st, mv = shifted(k, float(moves[order[k]][5]))
        broken.append((f"module {moves[order[k]][0]} leaves at t = 0 instead of waiting", write(f"b7_{j}", st, mv), ()))

    broken.append(("more modules in transit than the cap allows", base, ("--max-movers", "2")))

    reasons = set()
    for what, prefix, extra in broken:
        code, text = check(prefix, extra)
        if code == 0:
            failures.append((f"broken plan accepted: {what}", text))
        else:
            reasons.add(text.split(": ", 1)[-1].split(" at (")[0].split(" (")[0])
            print(f"  rejected: {what:55s} <- {text}")
    print(f"broken plans: {len(broken) - sum(1 for f in failures if f[0].startswith('broken'))} of {len(broken)} rejected, "
          f"{len(reasons)} different rules triggered")

    # ------------------------------------------------------------------ 6. several groups on the floor at once
    r = subprocess.run([o.bin, "--out", os.path.join(tmp, "g1"), "--quiet", "--n", "300", "--groups", "4", "--forces", "no", "--view", "--no-open"], capture_output=True, text=True)
    g1 = json.load(open(os.path.join(tmp, "g1_summary.json"))) if os.path.exists(os.path.join(tmp, "g1_summary.json")) else {}
    page = open(os.path.join(tmp, "g1_view.html"), encoding="utf-8").read() if os.path.exists(os.path.join(tmp, "g1_view.html")) else ""
    again = subprocess.run([o.bin, "--check", os.path.join(tmp, "g1"), "--forces", "no"], capture_output=True, text=True)
    if not (r.returncode == 0 and g1.get("groups") == 4 and g1.get("finished") and g1.get("check_ok") and 280 <= g1.get("modules", 0) <= 320
            and not g1.get("carry") and again.returncode == 0 and page.count("{name: ") == 4):
        failures.append(("4 groups with 300 modules", f"exit {r.returncode}, groups {g1.get('groups')}, finished {g1.get('finished')}, check {g1.get('check_ok')}, "
                         f"modules {g1.get('modules')}, the files checked again {again.returncode}, groups in the page {page.count('{name: ')}"))
    # one group through --groups is the same run as without it
    def plain(args, prefix):
        subprocess.run([o.bin, "--out", os.path.join(tmp, prefix), "--quiet", "--frames", "0", "--forces", "no"] + args, capture_output=True, text=True)
        f = os.path.join(tmp, prefix + "_summary.json")
        return json.load(open(f)) if os.path.exists(f) else {}
    one, s1 = plain(["--groups", "line:20"], "g2"), plain(["--rows", "4", "--cols", "5", "--shape", "line"], "g2b")
    if not one or one.get("rolls") != s1.get("rolls") or one.get("robot_time_s") != s1.get("robot_time_s"):
        failures.append(("one group through --groups", f"rolls {one.get('rolls')} / {s1.get('rolls')}, time {one.get('robot_time_s')} / {s1.get('robot_time_s')}"))
    # as listed, with a block of its own; and what is refused
    r = subprocess.run([o.bin, "--out", os.path.join(tmp, "g3"), "--quiet", "--frames", "0", "--forces", "no", "--groups", "u:120,line:24,rect:60:4x15,u:40"],
                       capture_output=True, text=True)
    g3 = json.load(open(os.path.join(tmp, "g3_summary.json"))) if os.path.exists(os.path.join(tmp, "g3_summary.json")) else {}
    bad = [subprocess.run([o.bin, "--out", os.path.join(tmp, "g4"), "--quiet", "--groups", spec], capture_output=True, text=True).returncode
           for spec in ("tri:20", "u", "0")]  # (refused before any force is asked for)
    if not (g3.get("groups") == 4 and g3.get("check_ok") and g3.get("modules") == 120 + 24 + 60 + 42 and all(bad)):
        failures.append(("groups as listed", f"groups {g3.get('groups')}, check {g3.get('check_ok')}, modules {g3.get('modules')}, refused {bad}"))
    print(f"groups: {g1.get('modules')} modules in 4 separate groups, each turning into its own shape at the same time, pass the check as one plan "
          f"(at most {g1.get('max_in_transit')} in transit)")

    shutil.rmtree(tmp, ignore_errors=True)
    if failures:
        print(f"\n{len(failures)} FAILURES")
        for label, why in failures[:30]:
            print("   ", label, "|", why)
        sys.exit(1)
    print("\nall tests passed")


if __name__ == "__main__":
    main()
