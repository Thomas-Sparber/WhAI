#!/usr/bin/env python3
"""Analysis of the explanation benchmark (src/eval_explain.cpp + three blinded judges).

Reads benchmark/explanations/key.tsv, judge_<n>.tsv and answers_<n>.tsv and prints
- accuracy, confidence and usefulness per explanation method (all judges, and per judge),
- paired comparison per (query, paragraph) case: which method let its judge decide correctly,
- a mechanical baseline: deciding "relevant" from the number of shared words alone,
- the correlation between usefulness and correctness.
Writes docs/figures/explanations.png."""
import csv
import math
import os
import re
from collections import defaultdict

D = os.environ.get("EXPLAIN_DIR", "benchmark/explanations")
FIG = os.environ.get("EXPLAIN_FIG", "docs/figures/explanations.png")
key = {r["item"]: r for r in csv.DictReader(open(f"{D}/key.tsv"), delimiter="\t")}
evidence = {}
for j in range(3):
    for r in csv.DictReader(open(f"{D}/judge_{j}.tsv"), delimiter="\t"):
        evidence[r["item"]] = r["evidence"]
answers = {}
for j in range(3):
    path = f"{D}/answers_{j}.tsv"
    if os.path.exists(path):
        for r in csv.DictReader(open(path), delimiter="\t"):
            answers[r["item"]] = r

rows = []
for item, k in key.items():
    if item not in answers:
        continue
    a = answers[item]
    rows.append({"item": item, "judge": int(k["judge"]), "method": k["method"], "truth": int(k["relevant"]),
                 "said": int(a["relevant"]), "conf": int(a["confidence"]), "use": int(a["usefulness"]),
                 "case": item.split("_")[1], "evidence": evidence[item]})
print(f"{len(rows)} judged items of {len(key)}")


def binom_two_sided(k, n):
    if n == 0:
        return 1.0
    m = min(k, n - k)
    return min(1.0, 2 * sum(math.comb(n, i) for i in range(m + 1)) / 2 ** n)


methods = ["words", "ppmi", "cluster"]
print("\nmethod    n   accuracy  recall(rel)  specificity  confidence  usefulness")
summary = {}
for m in methods:
    r = [x for x in rows if x["method"] == m]
    acc = sum(x["said"] == x["truth"] for x in r) / len(r)
    rel = [x for x in r if x["truth"] == 1]
    neg = [x for x in r if x["truth"] == 0]
    recall = sum(x["said"] for x in rel) / max(1, len(rel))
    spec = sum(1 - x["said"] for x in neg) / max(1, len(neg))
    conf = sum(x["conf"] for x in r) / len(r)
    use = sum(x["use"] for x in r) / len(r)
    summary[m] = (acc, recall, spec, conf, use)
    print(f"{m:8s} {len(r):3d}   {acc:.3f}     {recall:.3f}        {spec:.3f}        {conf:.2f}        {use:.2f}")

print("\naccuracy per judge (Latin square: every judge sees every case once)")
for j in range(3):
    line = f"judge {j}: "
    for m in methods:
        r = [x for x in rows if x["method"] == m and x["judge"] == j]
        if r:
            line += f"{m} {sum(x['said'] == x['truth'] for x in r) / len(r):.3f} (n={len(r)})  "
    print(line)

print("\npaired per case (the same query and paragraph, explained by two methods for two judges)")
by_case = defaultdict(dict)
for x in rows:
    by_case[x["case"]][x["method"]] = x["said"] == x["truth"]
for a, b in (("cluster", "words"), ("cluster", "ppmi"), ("ppmi", "words")):
    better = sum(1 for c in by_case.values() if a in c and b in c and c[a] and not c[b])
    worse = sum(1 for c in by_case.values() if a in c and b in c and c[b] and not c[a])
    print(f"{a} vs {b}: {better} cases only {a} correct, {worse} only {b} correct, sign test p = {binom_two_sided(min(better, worse), better + worse):.3f}")

# mechanical baseline: relevant if at least t shared words
def shared_count(e):
    m = re.match(r"Shared words: (.*?)\.", e)
    if not m or m.group(1) == "none":
        return 0
    return len(m.group(1).split(", "))
best = None
for t in range(0, 6):
    acc = sum((shared_count(x["evidence"]) >= t) == bool(x["truth"]) for x in rows if x["method"] == "words") / max(1, sum(1 for x in rows if x["method"] == "words"))
    if best is None or acc > best[1]:
        best = (t, acc)
print(f"\nmechanical baseline (relevant if >= t shared words, best t on the data): t={best[0]}, accuracy {best[1]:.3f}")

# usefulness vs correctness
xs = [x["use"] for x in rows]
ys = [1.0 if x["said"] == x["truth"] else 0.0 for x in rows]
mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
cov = sum((a - mx) * (b - my) for a, b in zip(xs, ys))
var = sum((a - mx) ** 2 for a in xs) * sum((b - my) ** 2 for b in ys)
if var > 0:
    r = cov / math.sqrt(var)
    print(f"point-biserial correlation usefulness ~ correct decision: r = {r:.3f} (n={len(rows)})")
else:
    print("point-biserial correlation usefulness ~ correct decision: undefined (the judges gave one constant usefulness)")

for m in methods:
    r_ = [x for x in rows if x["method"] == m]
    none = [x for x in r_ if "none." in x["evidence"].split("Shared words:")[-1][-6:] or x["evidence"].endswith("none.")]
    print(f"{m}: extra evidence empty in {len(none)} of {len(r_)} items")

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    fig, axes = plt.subplots(1, 2, figsize=(8, 3))
    axes[0].bar(methods, [summary[m][0] for m in methods], color=["#333", "#c33", "#2a5"])
    axes[0].axhline(best[1], color="k", ls=":", lw=1, label=f"count shared words (t={best[0]})")
    axes[0].set_ylim(0.4, 1.0)
    axes[0].set_title("Judges decide relevance from the explanation")
    axes[0].set_ylabel("accuracy")
    axes[0].legend(fontsize=7)
    axes[1].bar(methods, [summary[m][4] for m in methods], color=["#333", "#c33", "#2a5"])
    axes[1].set_ylim(1, 5)
    axes[1].set_title("Usefulness rating (1-5)")
    fig.tight_layout()
    fig.savefig(FIG, dpi=120)
    print("written", FIG)
except ImportError:
    pass
