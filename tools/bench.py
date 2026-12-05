#!/usr/bin/env python3
"""A fixed set of chain nets and one number for it: how much of the U gets filled, on average.

A single run says little here: the same net with one small change can end tens of modules apart. So every
change is judged on a set of nets, and on nets it was not tuned on.

    python tools/bench.py --set test --args "--roll-end touch"

The sets (random groups of about ten modules, all through --gather: chains -> one lump -> U):
    train   15 groups (about 150 modules), seeds 1-4     what tune.py tunes on
    test    15 groups, seeds 5-8                         nets the tuning never saw
    big     30 groups (about 300 modules), seeds 1-3     twice the size it was tuned on
"""
import argparse, json, os, shlex, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

SETS = {
    "train": [(15, s) for s in (1, 2, 3, 4)],
    "test": [(15, s) for s in (5, 6, 7, 8)],
    "big": [(30, s) for s in (1, 2, 3)],
}
HERE = os.path.dirname(os.path.abspath(__file__))


def run_net(binary, groups, seed, extra, tmp, timeout):
    prefix = os.path.join(tmp, f"g{groups}_s{seed}")
    cmd = [binary, "--random-groups", str(groups), "--seed", str(seed), "--gather", "--quiet", "--frames", "0", "--out", prefix] + extra
    t0 = time.time()
    try:
        subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=timeout)
    except subprocess.TimeoutExpired:
        pass
    r = {"groups": groups, "seed": seed, "seconds": round(time.time() - t0, 1), "modules": 0, "filled": 0, "lump": 0, "hours": 0.0, "ok": False}
    try:
        j = json.load(open(prefix + "_summary.json"))
        r.update(modules=j["modules"], filled=j.get("in_target", 0), lump=j.get("gather_in", 0), hours=round(j["real_time_s"] / 3600, 1),
                 failed=j.get("rolls_failed", 0), stopped=j.get("modules_stopped", 0), ok=True)
    except Exception:
        pass                    # no result in time: it counts as nothing filled
    for f in os.listdir(tmp):
        if f.startswith(os.path.basename(prefix)):
            os.remove(os.path.join(tmp, f))
    return r


def run_set(binary, name, extra, jobs=2, timeout=None):
    nets = SETS[name]
    timeout = timeout or (1800 if name == "big" else 600)
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(jobs) as ex:
        rows = list(ex.map(lambda gs: run_net(binary, gs[0], gs[1], extra, tmp, timeout), nets))
    n = max(1, len(rows))
    frac = [r["filled"] / r["modules"] if r["modules"] else 0.0 for r in rows]
    lump = [r["lump"] / r["modules"] if r["modules"] else 0.0 for r in rows]
    return {"set": name, "args": extra, "score": sum(frac) / n, "lump": sum(lump) / n, "hours": sum(r["hours"] for r in rows) / n, "nets": rows}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", default=os.path.join(HERE, "..", "build", "lattice_sim"))
    ap.add_argument("--set", default="test", choices=sorted(SETS))
    ap.add_argument("--args", default="", help="extra options for every run, in one string")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--json", help="write the result here")
    o = ap.parse_args()
    res = run_set(o.bin, o.set, shlex.split(o.args), o.jobs)
    for r in res["nets"]:
        print(f"  {r['groups']} groups, seed {r['seed']}: lump {r['lump']} / {r['modules']}, U {r['filled']} / {r['modules']}"
              f"  ({r['hours']} h of robot time, {r['seconds']} s)" + ("" if r["ok"] else "   NO RESULT IN TIME"))
    print(f"{o.set}: U filled {100 * res['score']:.1f}% on average, {100 * res['lump']:.1f}% in the lump, {res['hours']:.0f} h of robot time   [{o.args}]")
    if o.json:
        json.dump(res, open(o.json, "w"), indent=1)


if __name__ == "__main__":
    main()
