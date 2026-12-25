#!/usr/bin/env python3
"""Mechanism analysis: does the benefit of concept methods depend on the word overlap between query and target?

Reads the corpus (same paragraph filter as train-corpus), benchmark/sample_paragraphs.jsonl, benchmark/queries.jsonl
and a per-query rank file from eval_retrieval (PER_QUERY_OUT=...). Content words: idf >= 2 over all paragraphs (BM25
idf, the same threshold as eval_explain). Overlap = number of distinct content words of the query that occur in the
target paragraph. Prints R@1 per overlap bucket for every method, the change against BM25, and correlations.
Usage: python3 tools_analyze_overlap.py benchmark/per_query_59_A4m2.tsv"""
import csv
import json
import math
import os
import re
import sys
from collections import Counter, defaultdict

per_query = sys.argv[1] if len(sys.argv) > 1 else "benchmark/per_query_59_A4m2.tsv"
token = re.compile(r"[A-Za-z]+(?:[-_'.][A-Za-z]+)*|\d+")

df, n = Counter(), 0
for name in sorted(os.listdir("corpus")):
    if not name.endswith(".txt"):
        continue
    for p in open("corpus/" + name, encoding="utf-8").read().split("\n"):
        if len(p.encode("utf-8")) > 100 and "." in p:
            n += 1
            df.update(set(t.lower() for t in token.findall(p)))
idf = lambda w: math.log(1 + (n - df[w] + 0.5) / (df[w] + 0.5)) if w in df else 0.0
content = lambda text: set(t.lower() for t in token.findall(text) if idf(t.lower()) >= 2.0)

paragraph = {json.loads(l)["id"]: json.loads(l)["text"] for l in open("benchmark/sample_paragraphs.jsonl")}
queries = [json.loads(l) for l in open("benchmark/queries.jsonl")]
overlap = {}
for q in queries:
    overlap[(q["type"], q["id"])] = len(content(q["query"]) & content(paragraph[q["id"]]))

ranks = defaultdict(dict)
for r in csv.DictReader(open(per_query), delimiter="\t"):
    ranks[r["method"]][(r["type"], r["query"])] = float(r["rank"])

def bucket(o):
    return "0" if o == 0 else ("1" if o == 1 else ("2" if o == 2 else "3+"))

for qtype in ("paraphrase", "keyword"):
    keys = [k for k in overlap if k[0] == qtype]
    counts = Counter(bucket(overlap[k]) for k in keys)
    print(f"\n=== {qtype} queries: shared content words with the target paragraph ===")
    print("distribution: " + ", ".join(f"{b}: {counts[b]}" for b in ("0", "1", "2", "3+")))
    print(f"{'method':34s}" + "".join(f"{'R@1 ov=' + b:>12s}" for b in ("0", "1", "2", "3+")))
    for method in ranks:
        line = f"{method:34s}"
        for b in ("0", "1", "2", "3+"):
            ks = [k for k in keys if bucket(overlap[k]) == b and k in ranks[method]]
            line += f"{(sum(ranks[method][k] <= 1 for k in ks) / len(ks)) if ks else float('nan'):12.3f}"
        print(line)
    # correlation overlap ~ BM25 success, and overlap ~ gain of each method
    ks = [k for k in keys if k in ranks["bm25"]]
    xs = [overlap[k] for k in ks]
    def corr(a, b):
        ma, mb = sum(a) / len(a), sum(b) / len(b)
        cov = sum((x - ma) * (y - mb) for x, y in zip(a, b))
        va, vb = sum((x - ma) ** 2 for x in a), sum((y - mb) ** 2 for y in b)
        return cov / math.sqrt(va * vb) if va > 0 and vb > 0 else float("nan")
    ys = [1.0 if ranks["bm25"][k] <= 1 else 0.0 for k in ks]
    print(f"correlation overlap ~ BM25 R@1 success: r = {corr(xs, ys):.3f} (n={len(ks)})")
    for method in ranks:
        if method == "bm25":
            continue
        gain = [(1.0 / ranks[method][k] if ranks[method][k] <= 100 else 0) - (1.0 / ranks["bm25"][k] if ranks["bm25"][k] <= 100 else 0) for k in ks]
        print(f"correlation overlap ~ reciprocal rank gain of {method}: r = {corr(xs, gain):.3f}")
