#!/usr/bin/env python3
"""Analysis of eval_gate runs, following benchmark/gate/plan.md.

  tune    <enc.tsv> <medquad.tsv> <cases.tsv>
          A@1 of every adaptive grid point minus bm25 per corpus, the minimum over the corpora, the mean share of
          candidate paragraphs, and the grid point chosen by the pre-registered rule.
  confirm <arm> <enc.tsv> <medquad.tsv> <cases.tsv>
          A@1, MRR, candidate share and gated share of bm25, fixed3 and the frozen arm; the hypotheses H1a-c
          (non-inferiority to bm25, margin 0.01) and H2 (better than fixed3 on the encyclopedia) with Holm correction,
          and the decision.

The order of the files is fixed: encyclopedia, MedQuAD, case reports."""
import csv
import math
import sys
from collections import defaultdict

NAMES = ("encyclopedia", "MedQuAD", "case reports")
MARGIN = 0.01
ALPHA = 0.05


def load(path):
    arms = defaultdict(dict)  # arm -> query -> row
    for r in csv.DictReader(open(path), delimiter="\t"):
        arms[r["arm"]][r["query"]] = {
            "rank": int(r["rank"]), "gated": r["gated"] == "1", "share": int(r["candidates"]) / int(r["total"])}
    return arms


def a1(rows):
    return sum(r["rank"] == 1 for r in rows.values()) / len(rows)


def mrr(rows):
    return sum(1 / r["rank"] for r in rows.values() if r["rank"] < 1000) / len(rows)


def share(rows):
    return sum(r["share"] for r in rows.values()) / len(rows)


def discordant(x, y):
    b = sum(1 for q in x if x[q]["rank"] == 1 and y[q]["rank"] != 1)
    c = sum(1 for q in x if x[q]["rank"] != 1 and y[q]["rank"] == 1)
    return b, c


def noninferiority_p(x, y):
    n = len(x)
    b, c = discordant(x, y)
    d = (b - c) / n
    if b + c == 0:
        return 0.0, d, b, c
    se = math.sqrt(max(((b + c) / n - d * d) / n, 1e-18))
    z = (d + MARGIN) / se
    return 0.5 * math.erfc(z / math.sqrt(2)), d, b, c


def mcnemar_one_sided(b, c):
    n = b + c
    if n == 0:
        return 1.0
    return sum(math.comb(n, k) for k in range(b, n + 1)) / 2 ** n


def tune(paths):
    data = [load(p) for p in paths]
    grid = [a for a in data[0] if a.startswith("adaptive(")]
    base = [a1(d["bm25"]) for d in data]
    print("bm25 A@1: " + ", ".join(f"{n} {b:.3f}" for n, b in zip(NAMES, base)))
    print("fixed3 A@1: " + ", ".join(f"{n} {a1(d['fixed3']):.3f}" for n, d in zip(NAMES, data)))
    print(f"{'arm':22s} " + " ".join(f"{n[:12]:>12s}" for n in NAMES) + f" {'min diff':>9s} {'share':>7s} {'gated':>7s}")
    rows = []
    for arm in grid:
        diffs = [a1(d[arm]) - b for d, b in zip(data, base)]
        s = sum(share(d[arm]) for d in data) / len(data)
        g = sum(sum(r["gated"] for r in d[arm].values()) / len(d[arm]) for d in data) / len(data)
        rows.append((arm, diffs, min(diffs), s, g))
        print(f"{arm:22s} " + " ".join(f"{x:+12.3f}" for x in diffs) + f" {min(diffs):+9.3f} {s:7.3f} {g:7.3f}")
    best = max(r[2] for r in rows)
    tied = [r for r in rows if r[2] >= best - 0.001]
    low = min(r[3] for r in tied)
    chosen = [r for r in tied if r[3] <= low + 1e-12][0]
    print(f"\nchosen by the pre-registered rule: {chosen[0]} (min diff {chosen[2]:+.3f}, mean candidate share {chosen[3]:.3f})")


def confirm(arm, paths):
    data = [load(p) for p in paths]
    print(f"frozen arm: {arm}\n")
    print(f"{'corpus':13s} {'n':>4s} | {'A@1 bm25':>8s} {'fixed3':>7s} {'adaptive':>8s} | {'MRR bm25':>8s} {'fixed3':>7s} {'adaptive':>8s} | {'share':>6s} {'gated':>6s}")
    for n, d in zip(NAMES, data):
        x = d[arm]
        gated = sum(r["gated"] for r in x.values()) / len(x)
        print(f"{n:13s} {len(x):4d} | {a1(d['bm25']):8.3f} {a1(d['fixed3']):7.3f} {a1(x):8.3f} | "
              f"{mrr(d['bm25']):8.3f} {mrr(d['fixed3']):7.3f} {mrr(x):8.3f} | {share(x):6.3f} {gated:6.3f}")
    tests = []
    for key, n, d in zip(("H1a", "H1b", "H1c"), NAMES, data):
        p, diff, b, c = noninferiority_p(d[arm], d["bm25"])
        tests.append((key, f"{n}: adaptive non-inferior to bm25 (d = {diff:+.3f}, better {b} / worse {c})", p))
    b, c = discordant(data[0][arm], data[0]["fixed3"])
    tests.append(("H2", f"encyclopedia: adaptive > fixed3 (better {b} / worse {c})", mcnemar_one_sided(b, c)))
    # Holm
    order = sorted(range(len(tests)), key=lambda i: tests[i][2])
    holds = [False] * len(tests)
    for rank, i in enumerate(order):
        if tests[i][2] <= ALPHA / (len(tests) - rank):
            holds[i] = True
        else:
            break
    print()
    for (key, text, p), h in zip(tests, holds):
        print(f"{key:4s} {text:70s} p = {p:.4g}  {'holds' if h else 'NOT confirmed'}")
    shares = sorted(r["share"] for d in data for r in d[arm].values())
    median = shares[len(shares) // 2] if len(shares) % 2 else (shares[len(shares) // 2 - 1] + shares[len(shares) // 2]) / 2
    print(f"\npooled median share of candidate paragraphs: {median:.3f} (must be < 1)")
    ok = all(holds) and median < 1
    print("decision: " + ("the adaptive gate becomes the default" if ok else "default stays gate = none (plain BM25); negative result"))


def main():
    if len(sys.argv) == 5 and sys.argv[1] == "tune":
        tune(sys.argv[2:])
    elif len(sys.argv) == 6 and sys.argv[1] == "confirm":
        confirm(sys.argv[2], sys.argv[3:])
    else:
        print(__doc__)
        sys.exit(1)


if __name__ == "__main__":
    main()
