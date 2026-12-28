#!/usr/bin/env python3
"""Bootstrap check of a contrast AUC on real text: is the real corpus different from its shuffled-order null?

Reads two PAIR_OUT files of eval_contrast (same pairs, brain of the real corpus and brain of the shuffled corpus) and
one representation. Prints the AUC (negation insert vs. control insert) on both, the difference real - shuffled with
a 95% bootstrap interval (400 resamples of the pairs, seed 1), and the AUC per negation token.

usage: tools_bootstrap_contrast.py <pairs_real.tsv> <pairs_shuffled.tsv> "<representation>" """
import csv
import random
import sys
from collections import defaultdict


def load(path, rep):
    d = defaultdict(list)
    for r in csv.DictReader(open(path), delimiter="\t"):
        if r["representation"] == rep and r["distance"] is not None:
            d[r["kind"]].append((float(r["distance"]), r["changed"]))
    return d


def auc(pos, neg):
    s = 0
    for a in pos:
        for b in neg:
            s += 1 if a[0] > b[0] + 1e-12 else (0.5 if abs(a[0] - b[0]) <= 1e-12 else 0)
    return s / (len(pos) * len(neg))


def main():
    rep = sys.argv[3]
    real, shuf = load(sys.argv[1], rep), load(sys.argv[2], rep)
    a_real = auc(real["neg_insert"], real["ctrl_insert"])
    a_shuf = auc(shuf["neg_insert"], shuf["ctrl_insert"])
    rng = random.Random(1)
    resample = lambda xs: [rng.choice(xs) for _ in xs]
    diffs, reals = [], []
    for _ in range(400):
        a = auc(resample(real["neg_insert"]), resample(real["ctrl_insert"]))
        b = auc(resample(shuf["neg_insert"]), resample(shuf["ctrl_insert"]))
        diffs.append(a - b)
        reals.append(a)
    diffs.sort()
    reals.sort()
    print(f"{rep}: real {a_real:.3f} [{reals[10]:.3f},{reals[389]:.3f}]  shuffled {a_shuf:.3f}  "
          f"diff {a_real - a_shuf:+.3f} 95% CI [{diffs[10]:+.3f},{diffs[389]:+.3f}]  "
          f"n={len(real['neg_insert'])}/{len(real['ctrl_insert'])}")
    for t in sorted({x[1] for x in real["neg_insert"]}):
        print(f"    {t:8s} real {auc([x for x in real['neg_insert'] if x[1] == t], real['ctrl_insert']):.3f}"
              f"  shuffled {auc([x for x in shuf['neg_insert'] if x[1] == t], shuf['ctrl_insert']):.3f}")


if __name__ == "__main__":
    main()
