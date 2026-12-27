#!/usr/bin/env python3
"""Symptoms -> disease: analysis of the medical retrieval test.

Corpus: one file per disease and source (<disease>__wikipedia.txt, <disease>__medlineplus.txt) from whai crawl-list.
Queries: benchmark/medical/queries.tsv (<disease> <style> <text>), written by an independent session.

eval_retrieval (article mode) ranks the files. It runs once per source with that source's file as the target
(queries_<source>.tsv, PER_QUERY_OUT=<dir>/<brain>_<source>.tsv). The rank of a disease is the better rank of its files
(rank in the file list, so a disease with two files can only push others down by one per file).

  tools_analyze_medical.py prepare <queries.tsv> <corpus dir> <out dir>   -> queries_wikipedia.tsv, queries_medlineplus.tsv
  tools_analyze_medical.py analyze <out dir> <brain> [<brain> ...]        -> disease@1/@5/@10, MRR, paired sign tests"""
import csv
import os
import sys
from math import comb

SOURCES = ("wikipedia", "medlineplus")


def prepare(queries, corpus, out):
    os.makedirs(out, exist_ok=True)
    files = set(os.listdir(corpus))
    rows = [r for r in csv.reader(open(queries), delimiter="\t") if len(r) == 3]
    for source in SOURCES:
        with open(f"{out}/queries_{source}.tsv", "w") as f:
            n = 0
            for disease, style, text in rows:
                target = f"{disease}__{source}.txt"
                # a disease without a page of this source: target it with its other page (rank is then the same twice)
                if target not in files:
                    target = next((f"{disease}__{s}.txt" for s in SOURCES if f"{disease}__{s}.txt" in files), None)
                if target is None:
                    print(f"no page for {disease}", file=sys.stderr)
                    continue
                f.write(f"{target}\t{text}\n")
                n += 1
        print(f"{out}/queries_{source}.tsv: {n} queries")
    with open(f"{out}/query_meta.tsv", "w") as f:
        for disease, style, text in rows:
            if any(f"{disease}__{s}.txt" in files for s in SOURCES):
                f.write(f"{disease}\t{style}\n")


def ranks(path):
    result = {}
    for r in csv.DictReader(open(path), delimiter="\t"):
        result.setdefault(r["method"], []).append(int(r["rank"]))
    return result


def sign_p(a, b):
    n, k = a + b, min(a, b)
    return min(1.0, 2 * sum(comb(n, i) for i in range(k + 1)) / 2 ** n) if n else 1.0


def analyze(out, brains):
    meta = [line.rstrip("\n").split("\t") for line in open(f"{out}/query_meta.tsv")]
    for brain in brains:
        per_source = [ranks(f"{out}/{brain}_{s}.tsv") for s in SOURCES]
        methods = list(per_source[0])
        disease_rank = {m: [min(a, b) for a, b in zip(per_source[0][m], per_source[1][m])] for m in methods}
        for subset in ("all", "patient", "clinical"):
            idx = [i for i, (_, style) in enumerate(meta) if subset == "all" or style.startswith(subset)]
            if not idx or (subset != "all" and len(idx) == len(meta)):
                continue
            print(f"== {brain}, {subset} queries ({len(idx)})")
            print(f"{'method':30s} {'@1':>6s} {'@5':>6s} {'@10':>6s} {'MRR':>6s}   @1 vs bm25 (only this / only bm25, p)   vs route words(R=3)")
            for m in methods:
                r = [disease_rank[m][i] for i in idx]
                line = f"{m:30s} {sum(x == 1 for x in r) / len(r):6.3f} {sum(x <= 5 for x in r) / len(r):6.3f} " \
                       f"{sum(x <= 10 for x in r) / len(r):6.3f} {sum(1 / x for x in r) / len(r):6.3f}"
                for ref in ("bm25", "route words(R=3)"):
                    if ref in disease_rank and ref != m:
                        rr = [disease_rank[ref][i] for i in idx]
                        b = sum(1 for x, y in zip(r, rr) if x == 1 and y != 1)
                        w = sum(1 for x, y in zip(r, rr) if y == 1 and x != 1)
                        line += f"   {b:3d}/{w:3d} p={sign_p(b, w):.3f}"
                    else:
                        line += " " * 19
                print(line)
            print()


if __name__ == "__main__":
    if sys.argv[1] == "prepare":
        prepare(sys.argv[2], sys.argv[3], sys.argv[4])
    else:
        analyze(sys.argv[2], sys.argv[3:])
