#!/usr/bin/env python3
"""The four tests of benchmark/medical/confirmatory_plan.md (disease@10, paired sign test, Bonferroni p < 0.0125).

usage: tools_confirm_medical.py <dir with <brain>_wikipedia.tsv / <brain>_medlineplus.tsv from eval_retrieval>"""
import csv
import sys
from math import comb

ALPHA = 0.05 / 4
CLUSTER = "bm25+cluster L2(k=3,a=0.3)"
TESTS = [("H1", "A4m2", "bm25"), ("H2", "A4m2", "bm25+ppmi(k=3,a=0.3)"),
         ("H3", "Oi", "bm25"), ("H4", "Oi", "bm25+ppmi(k=3,a=0.3)")]


def disease_ranks(directory, brain):
    per_source = []
    for s in ("wikipedia", "medlineplus"):
        d = {}
        for r in csv.DictReader(open(f"{directory}/{brain}_{s}.tsv"), delimiter="\t"):
            d.setdefault(r["method"], []).append(int(r["rank"]))
        per_source.append(d)
    return {m: [min(a, b) for a, b in zip(per_source[0][m], per_source[1][m])] for m in per_source[0]}


def sign_p(a, b):
    n, k = a + b, min(a, b)
    return min(1.0, 2 * sum(comb(n, i) for i in range(k + 1)) / 2 ** n) if n else 1.0


def main():
    directory = sys.argv[1]
    for name, brain, ref in TESTS:
        r = disease_ranks(directory, brain)
        x, y = r[CLUSTER], r[ref]
        better = sum(1 for u, v in zip(x, y) if u <= 10 < v)
        worse = sum(1 for u, v in zip(x, y) if v <= 10 < u)
        p = sign_p(better, worse)
        hit_x = sum(u <= 10 for u in x) / len(x)
        hit_y = sum(v <= 10 for v in y) / len(y)
        verdict = "CONFIRMED" if better > worse and p < ALPHA else "not confirmed"
        print(f"{name}: {brain} cluster L2 vs {ref}: @10 {hit_x:.3f} vs {hit_y:.3f}, "
              f"{better} better / {worse} worse, p = {p:.4f} -> {verdict} (alpha {ALPHA:.4f})")


if __name__ == "__main__":
    main()
