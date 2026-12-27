#!/usr/bin/env python3
"""Diagnosis report for source routing (output of diag_routing plus the per-query files of eval_retrieval).

  tools_diag_routing.py h1 <diag dir> <per_query dir> <brain> [<brain> ...]
  tools_diag_routing.py h2 <diag dir> <reference brain> <collapsed brain> [--variants <dir of variant runs>]

H1 separates coverage (is the target among the R routed sources: route_rank <= R) from ranking quality on the covered
queries (accuracy@1, MRR, nDCG of the final rank given coverage), and checks how the sentinel rank 1000 enters A@1 and
the sense accuracy of tools_analyze_apple_texts.py (right < other, where "other = 1000" counts as correct).
H2 lists the queries that were at rank 1-3 with the reference brain and at 1000 with the collapsed brain, and
attributes the collapse to the gate (R), to the vote (route rank of the target) and to the query words that voted."""
import csv
import math
import sys

SETS = ("normal", "hard")


def load(diag, brain):
    rows = []
    for s in SETS:
        for r in csv.DictReader(open(f"{diag}/{brain}_{s}.tsv"), delimiter="\t"):
            r["set"] = s
            rows.append(r)
    return rows


def per_query(pq, brain, kind):
    d = {}
    for s in SETS:
        for r in csv.DictReader(open(f"{pq}/apple_{brain}_{s}_{kind}.tsv"), delimiter="\t"):
            d.setdefault(r["method"], []).append(int(r["rank"]))
    return d


def ndcg(rank):
    return 1.0 / math.log2(rank + 1) if rank < 1000 else 0.0


def h1(diag, pq, brains):
    print("H1  Coverage vs. ranking quality (80 unseen apple texts, 59 Wikipedia articles)\n")
    print(f"{'brain':16s} {'method':9s} {'R':>3s} {'coverage':>8s} {'A@1':>6s} {'A@1|cov':>8s} {'MRR':>6s} {'MRR|cov':>8s} {'nDCG|cov':>8s}  sentinel share of misses")
    for brain in brains:
        rows = load(diag, brain)
        for method in ("clusters", "words"):
            rs = [r for r in rows if r["method"] == method]
            for R in (1, 3, 5, 10, 20):
                final = [int(r[f"bm25_rank_R{R}"]) for r in rs]
                cov = [int(r["route_rank"]) <= R for r in rs]
                n = len(rs)
                c = sum(cov)
                a1 = sum(f == 1 for f in final) / n
                a1c = sum(f == 1 for f, k in zip(final, cov) if k) / c if c else 0
                mrr = sum(1 / f for f in final if f < 1000) / n
                mrrc = sum(1 / f for f, k in zip(final, cov) if k) / c if c else 0
                ndc = sum(ndcg(f) for f, k in zip(final, cov) if k) / c if c else 0
                misses = sum(f != 1 for f in final)
                sentinel = sum(f == 1000 for f in final)
                print(f"{brain:16s} {method:9s} {R:3d} {c / n:8.3f} {a1:6.3f} {a1c:8.3f} {mrr:6.3f} {mrrc:8.3f} {ndc:8.3f}  "
                      f"{sentinel}/{misses}")
        bm = [int(r["bm25_rank"]) for r in rows if r["method"] == "clusters"]
        print(f"{brain:16s} {'bm25':9s} {'-':>3s} {sum(b < 1000 for b in bm) / len(bm):8.3f} {sum(b == 1 for b in bm) / len(bm):6.3f}"
              f" {'':8s} {sum(1 / b for b in bm if b < 1000) / len(bm):6.3f}")
        print()

    print("Sense accuracy (which Apple?) as computed in tools_analyze_apple_texts.py: correct if rank(right) < rank(other),")
    print("with both ranks from the gated final ranking; 1000 = not returned. Categories of the 80 texts:\n")
    print(f"{'brain':16s} {'method':22s} {'reported':>8s} | {'both':>5s} {'right only':>10s} {'other only':>10s} {'neither':>7s} | "
          f"{'acc|both':>8s} {'routing decision':>16s} {'decided':>7s}")
    for brain in brains:
        right = per_query(pq, brain, "queries")
        other = per_query(pq, brain, "swapped")
        rows = load(diag, brain)
        for m, dm in (("bm25", None), ("route cluster(R=3)", "clusters"), ("route words(R=3)", "words"),
                      ("route cluster(R=10)", "clusters"), ("route words(R=10)", "words")):
            x, y = right[m], other[m]
            reported = sum(a < b for a, b in zip(x, y)) / len(x)
            both = [(a, b) for a, b in zip(x, y) if a < 1000 and b < 1000]
            r_only = sum(1 for a, b in zip(x, y) if a < 1000 <= b)
            o_only = sum(1 for a, b in zip(x, y) if b < 1000 <= a)
            neither = sum(1 for a, b in zip(x, y) if a >= 1000 and b >= 1000)
            acc_both = sum(a < b for a, b in both) / len(both) if both else float("nan")
            if dm:
                rr = [(int(r["route_rank"]), int(r["other_route_rank"])) for r in rows if r["method"] == dm]
                decided = [(a, b) for a, b in rr if a < 1000 or b < 1000]
                routing = sum(a < b for a, b in decided) / len(decided) if decided else float("nan")
                print(f"{brain:16s} {m:22s} {reported:8.3f} | {len(both):5d} {r_only:10d} {o_only:10d} {neither:7d} | "
                      f"{acc_both:8.3f} {routing:16.3f} {len(decided):7d}")
            else:
                print(f"{brain:16s} {m:22s} {reported:8.3f} | {len(both):5d} {r_only:10d} {o_only:10d} {neither:7d} | {acc_both:8.3f}")
        print()


def h2(diag, ref, col):
    a = {(r["set"], r["query"]): r for r in load(diag, ref) if r["method"] == "clusters"}
    b = {(r["set"], r["query"]): r for r in load(diag, col) if r["method"] == "clusters"}
    keys = [k for k in a if int(a[k]["bm25_rank_R3"]) <= 3 and int(b[k]["bm25_rank_R3"]) == 1000]
    print(f"H2  Queries at final rank 1-3 with {ref} and at 1000 with {col} (route cluster, R=3): {len(keys)} of {len(a)}\n")
    cols = ["route_rank", "bm25_rank_R3", "bm25_rank_R10", "bm25_rank_R20", "words_with_votes", "clusters_hit",
            "mean_sources_per_cluster", "sources_voted", "entropy_norm", "target_share"]
    short = {"route_rank": "route", "bm25_rank_R3": "final R3", "bm25_rank_R10": "final R10", "bm25_rank_R20": "final R20",
             "words_with_votes": "words", "clusters_hit": "clusters", "mean_sources_per_cluster": "src/cluster",
             "sources_voted": "sources", "entropy_norm": "entropy", "target_share": "tgt share"}
    print(f"{'set':6s} {'q':>3s} {'target':15s} " + " ".join(f"{short[c]:>12s}" for c in cols))
    for k in keys:
        for name, d in ((ref, a), (col, b)):
            r = d[k]
            print(f"{k[0]:6s} {k[1]:>3s} {r['target'][:15]:15s} " + " ".join(f"{float(r[c]):12.3f}" if "." in r[c] else f"{r[c]:>12s}" for c in cols) + f"   {name}")
    # aggregate
    def mean(d, c):
        return sum(float(d[k][c]) for k in keys) / len(keys) if keys else 0
    print("\nmeans over the collapsed queries:")
    for c in cols:
        print(f"  {c:26s} {ref}: {mean(a, c):8.3f}   {col}: {mean(b, c):8.3f}")
    for R in (3, 5, 10, 20):
        rec = sum(int(b[k][f"bm25_rank_R{R}"]) < 1000 for k in keys)
        print(f"  recovered by R={R:2d}: {rec} of {len(keys)} (target among the {R} routed sources of {col})")
    return keys


if __name__ == "__main__":
    if sys.argv[1] == "h1":
        h1(sys.argv[2], sys.argv[3], sys.argv[4:])
    else:
        h2(sys.argv[2], sys.argv[3], sys.argv[4])
