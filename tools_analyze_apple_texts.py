#!/usr/bin/env python3
"""Which Apple? Analysis of the unseen apple texts (benchmark/apple_texts/).

eval_retrieval is run twice per brain and set: once with the right article as target (queries_<set>.tsv), once with the
other Apple article as target (swapped_<set>.tsv), both with PER_QUERY_OUT. From the two ranks per text and method:
- sense accuracy: the right Apple article ranks above the other one,
- A@1: the right article is the first of all 59 articles,
- confusions: the other Apple article is the first one.
Paired sign tests on the sense decision against BM25 and against routing by raw words.

usage: tools_analyze_apple_texts.py <dir with apple_<brain>_<set>_<queries|swapped>.tsv> <brain> [<brain> ...]"""
import csv
import sys
from math import comb


def ranks(path):
    result = {}
    for r in csv.DictReader(open(path), delimiter="\t"):
        result.setdefault(r["method"], []).append(int(r["rank"]))
    return result


def sign_p(a, b):
    n, k = a + b, min(a, b)
    return min(1.0, 2 * sum(comb(n, i) for i in range(k + 1)) / 2 ** n) if n else 1.0


def main():
    directory, brains = sys.argv[1], sys.argv[2:]
    for brain in brains:
        for s in ("normal", "hard", "both"):
            sets = ["normal", "hard"] if s == "both" else [s]
            right, other = {}, {}
            for x in sets:
                for m, v in ranks(f"{directory}/apple_{brain}_{x}_queries.tsv").items():
                    right.setdefault(m, []).extend(v)
                for m, v in ranks(f"{directory}/apple_{brain}_{x}_swapped.tsv").items():
                    other.setdefault(m, []).extend(v)
            print(f"== {brain} {s} ({len(right['bm25'])} texts)")
            print(f"{'method':28s} {'sense acc':>9s} {'A@1':>6s} {'confused':>8s}   vs bm25 (better/worse, p)   vs route words(R=3)")
            sense = {m: [a < b for a, b in zip(right[m], other[m])] for m in right}
            for m in right:
                n = len(right[m])
                acc = sum(sense[m]) / n
                a1 = sum(r == 1 for r in right[m]) / n
                conf = sum(r == 1 for r in other[m]) / n
                line = f"{m:28s} {acc:9.3f} {a1:6.3f} {conf:8.3f}"
                for ref in ("bm25", "route words(R=3)"):
                    if ref in sense and m != ref:
                        b = sum(1 for x, y in zip(sense[m], sense[ref]) if x and not y)
                        w = sum(1 for x, y in zip(sense[m], sense[ref]) if y and not x)
                        line += f"   {b:2d}/{w:2d} p={sign_p(b, w):.3f}"
                    else:
                        line += "   " + " " * 13
                print(line)
            print()


if __name__ == "__main__":
    main()
