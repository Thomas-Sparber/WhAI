#!/usr/bin/env python3
"""Contrast test on real text with frequency control (PAIR_OUT files of eval_contrast).

On real text the changed tokens are not balanced (e.g. "not" 2542x, "seldom" 2x vs. "also" 2159x), and any idf-weighted
distance grows for rare tokens. Three AUCs per representation (contrast pair distance > control pair distance):
  plain      all contrast pairs against all control pairs
  matched    only combinations whose changed tokens differ in corpus frequency by at most a factor of 2
  adjusted   distance residualized on log(1 + frequency of the changed token) (least squares over both groups)
for negation insert vs. control insert and antonym vs. synonym; real corpus vs. shuffled-order corpus.

usage: tools_analyze_contrast_real.py <pairs_real.tsv> <pairs_shuffled.tsv>"""
import csv
import math
import sys
from collections import defaultdict


def load(path):
    d = defaultdict(lambda: defaultdict(list))
    for r in csv.DictReader(open(path), delimiter="\t"):
        d[r["representation"]][r["kind"]].append((float(r["distance"]), float(r["changed_count"]), r["changed"]))
    return d


def auc(pos, neg, pair_ok=lambda a, b: True):
    s = n = 0
    for a in pos:
        for b in neg:
            if not pair_ok(a, b):
                continue
            n += 1
            s += 1 if a[0] > b[0] + 1e-12 else (0.5 if abs(a[0] - b[0]) <= 1e-12 else 0)
    return (s / n if n else float("nan")), n


def adjusted(pos, neg):
    xs = [math.log1p(x[1]) for x in pos + neg]
    ys = [x[0] for x in pos + neg]
    mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
    var = sum((x - mx) ** 2 for x in xs)
    beta = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / var if var else 0
    res = lambda t: (t[0] - (my + beta * (math.log1p(t[1]) - mx)), t[1], t[2])
    return auc([res(t) for t in pos], [res(t) for t in neg])[0]


def main():
    real, shuf = load(sys.argv[1]), load(sys.argv[2])
    matched = lambda a, b: abs(math.log((a[1] + 1) / (b[1] + 1))) <= math.log(2)
    for contrast, control in (("neg_insert", "ctrl_insert"), ("antonym", "ctrl_synonym")):
        first = real[next(iter(real))]
        if not first[contrast] or not first[control]:
            continue  # e.g. corpus-derived pairs have no antonym / synonym kinds
        print(f"=== {contrast} vs {control}")
        print(f"{'representation':22s} {'plain real':>10s} {'shuffled':>9s} {'matched real':>13s} {'shuffled':>9s} {'(n pairs)':>9s} {'adjusted real':>14s} {'shuffled':>9s}")
        for rep in real:
            row = []
            for d in (real, shuf):
                row.append(auc(d[rep][contrast], d[rep][control])[0])
            m_r, n_m = auc(real[rep][contrast], real[rep][control], matched)
            m_s, _ = auc(shuf[rep][contrast], shuf[rep][control], matched)
            a_r = adjusted(real[rep][contrast], real[rep][control])
            a_s = adjusted(shuf[rep][contrast], shuf[rep][control])
            print(f"{rep:22s} {row[0]:10.3f} {row[1]:9.3f} {m_r:13.3f} {m_s:9.3f} {n_m:9d} {a_r:14.3f} {a_s:9.3f}")
        tok = [(t[1], t[2]) for t in real[next(iter(real))][contrast]]
        ctl = [(t[1], t[2]) for t in real[next(iter(real))][control]]
        print(f"changed tokens: {contrast}: " + ", ".join(sorted({f'{w}({int(c)})' for c, w in tok})))
        print(f"                {control}: " + ", ".join(sorted({f'{w}({int(c)})' for c, w in ctl})))
        print()


if __name__ == "__main__":
    main()
