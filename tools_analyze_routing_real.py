#!/usr/bin/env python3
"""Routing on the real corpora (diag_routing output), without sentinel distortion.

For every method (clusters, raw words) and gate R: coverage@R (share of queries whose target is among the R routed
sources), A@1 and MRR of the final ranking on all queries, A@1 and MRR on the covered queries, and BM25 on exactly the
same covered queries (no selection bias). Several diag files of one corpus (e.g. one per page of a disease) are
combined per query by the best rank.

usage: tools_analyze_routing_real.py <name> <diag.tsv> [<diag.tsv> ...]"""
import csv
import sys
from collections import defaultdict

RS = (1, 3, 5, 10, 20)


def main():
    name, files = sys.argv[1], sys.argv[2:]
    best = defaultdict(dict)  # (method, query) -> field -> best rank
    for path in files:
        for r in csv.DictReader(open(path), delimiter="\t"):
            k = (r["method"], r["query"])
            for f in ["route_rank", "bm25_rank"] + [f"bm25_rank_R{R}" for R in RS]:
                v = int(r[f])
                best[k][f] = min(best[k].get(f, 10 ** 9), v)
    print(f"== {name}: {len({q for _, q in best})} queries")
    print(f"{'method':9s} {'R':>3s} {'coverage':>8s} {'A@1':>6s} {'MRR':>6s} | {'covered':>7s} {'A@1|cov':>8s} {'MRR|cov':>8s} {'BM25 A@1|same':>14s} {'BM25 MRR|same':>14s}")
    for method in ("clusters", "words"):
        rows = [v for (m, _), v in best.items() if m == method]
        n = len(rows)
        for R in RS:
            cov = [v for v in rows if v["route_rank"] <= R]
            fin = lambda v: v[f"bm25_rank_R{R}"]
            a1 = sum(fin(v) == 1 for v in rows) / n
            mrr = sum(1 / fin(v) for v in rows if fin(v) < 1000) / n
            c = len(cov)
            a1c = sum(fin(v) == 1 for v in cov) / c if c else float("nan")
            mrrc = sum(1 / fin(v) for v in cov if fin(v) < 1000) / c if c else float("nan")
            b1 = sum(v["bm25_rank"] == 1 for v in cov) / c if c else float("nan")
            bm = sum(1 / v["bm25_rank"] for v in cov if v["bm25_rank"] < 1000) / c if c else float("nan")
            print(f"{method:9s} {R:3d} {c / n:8.3f} {a1:6.3f} {mrr:6.3f} | {c:7d} {a1c:8.3f} {mrrc:8.3f} {b1:14.3f} {bm:14.3f}")
    rows = [v for (m, _), v in best.items() if m == "clusters"]
    print(f"{'bm25':9s} {'-':>3s} {'1.000':>8s} {sum(v['bm25_rank'] == 1 for v in rows) / len(rows):6.3f} "
          f"{sum(1 / v['bm25_rank'] for v in rows if v['bm25_rank'] < 1000) / len(rows):6.3f}")


if __name__ == "__main__":
    main()
