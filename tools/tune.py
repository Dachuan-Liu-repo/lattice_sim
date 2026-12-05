#!/usr/bin/env python3
"""Tune the hand-set rules, and learn an order for the free places, on the train set of bench.py.

    python tools/tune.py search --budget 16 --log tune.jsonl      # the rules: random search, then one rule at a time
    python tools/tune.py learn --budget 20 --base "<the options found>" --log learn.jsonl

search   the rules that were set by hand (after how many failures a module stays put, how far it walks on, how the
         lump grows, which side is dug first, ...). A handful of random settings, then from the best one a single rule
         is changed at a time and kept if the average gets better.
learn    which free place is filled next. The planner scores a place by three weights (--rank a,b,c: per neighbour
         while gathering; per neighbour and per step from the middle while the shape is made); all zero is the order
         set by hand. The weights are searched with the cross-entropy method: sample weights, run the nets, keep the
         best, sample around those. The reward of a set of weights is what bench.py measures.

Every evaluation is one pass over the train set (four nets of about 150 modules). What comes out has to be checked on
the test set and on the big set (bench.py): four nets are few, and results on one net jump about.
"""
import argparse, json, os, random, shlex, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench

SPACE = {                                   # option: the values tried (the first is the default)
    "--tries": [4, 2, 3, 6, 8, 12],
    "--walk-steps": [60, 20, 40, 100],
    "--walk-patience": [6, 3, 10],
    "--gather-pull": [4, 1, 2, 6, 8],
    "--gather-room": [1.3, 1.15, 1.5],
    "--gather-step": [1, 2],
    "--peel": ["to-the-rest", "outside-in", "root"],
    "--pockets": ["allow", "avoid", "last"],
    "--thaw": [0, 2, 6],
    "--balance": [0, 2, 4],
    "flag --skip-layers": [0, 1],
    "flag --leave-out": [0, 1],
}


def to_args(cfg):
    a = []
    for k, v in cfg.items():
        if k.startswith("flag "):
            if v:
                a.append(k[5:])
        elif v != SPACE[k][0]:
            a += [k, str(v)]
    return a


class Runner:
    def __init__(self, o):
        self.o, self.n, self.best, self.best_what = o, 0, -1.0, None

    def score(self, what, extra):
        res = bench.run_set(self.o.bin, "train", shlex.split(self.o.base) + extra, self.o.jobs)
        self.n += 1
        if res["score"] > self.best:
            self.best, self.best_what = res["score"], what
        rec = {"n": self.n, "what": what, "args": " ".join(extra), "score": round(res["score"], 4), "lump": round(res["lump"], 4),
               "hours": round(res["hours"], 1), "filled": [r["filled"] for r in res["nets"]], "best_so_far": round(self.best, 4)}
        with open(self.o.log, "a") as f:
            f.write(json.dumps(rec) + "\n")
        print(json.dumps(rec), flush=True)
        return res["score"]


def search(o):
    rng, run = random.Random(o.seed), Runner(o)
    cur = {k: v[0] for k, v in SPACE.items()}
    cur_s = run.score(cur, to_args(cur))
    for _ in range(min(o.random, o.budget - 1)):                 # a handful of settings at random
        c = {k: rng.choice(v) for k, v in SPACE.items()}
        s = run.score(c, to_args(c))
        if s > cur_s:
            cur, cur_s = c, s
    while run.n < o.budget:                                      # then one rule at a time, from the best
        k = rng.choice(list(SPACE))
        c = dict(cur)
        c[k] = rng.choice([v for v in SPACE[k] if v != cur[k]])
        s = run.score(c, to_args(c))
        if s > cur_s:
            cur, cur_s = c, s
    print("best:", " ".join(to_args(cur)) or "(the defaults)", f"-> {100 * cur_s:.1f}%")


def learn(o):
    rng, run = random.Random(o.seed), Runner(o)
    mean, sd, floor = [0.0, 0.0, 0.0], [1.0, 1.0, 0.3], [0.15, 0.15, 0.05]
    arg = lambda w: ["--rank", ",".join(f"{x:.3f}" for x in w)]
    best_w, best_s = list(mean), run.score(mean, arg(mean))      # all zero: the order set by hand
    while run.n < o.budget:
        pop = [[rng.gauss(m, s) for m, s in zip(mean, sd)] for _ in range(o.pop)]
        scored = sorted(((run.score(w, arg(w)), w) for w in pop if run.n < o.budget), reverse=True)
        if scored and scored[0][0] > best_s:
            best_s, best_w = scored[0]
        elite = [w for _, w in scored[:max(2, o.pop // 3)]] + [best_w]
        mean = [sum(w[i] for w in elite) / len(elite) for i in range(3)]
        sd = [max(floor[i], (sum((w[i] - mean[i]) ** 2 for w in elite) / len(elite)) ** 0.5) for i in range(3)]
    print("best:", " ".join(arg(best_w)), f"-> {100 * best_s:.1f}%")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mode", choices=["search", "learn"])
    ap.add_argument("--bin", default=os.path.join(bench.HERE, "..", "build", "lattice_sim"))
    ap.add_argument("--base", default="--roll-end touch", help="options every run gets")
    ap.add_argument("--budget", type=int, default=16, help="passes over the train set")
    ap.add_argument("--random", type=int, default=6, help="search: how many of them are settings at random")
    ap.add_argument("--pop", type=int, default=5, help="learn: weights sampled per round")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--log", default="tune.jsonl")
    o = ap.parse_args()
    (search if o.mode == "search" else learn)(o)


if __name__ == "__main__":
    main()
