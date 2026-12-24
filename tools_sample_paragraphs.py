#!/usr/bin/env python3
"""Deterministic sample of paragraphs for the retrieval benchmark.

Uses exactly the paragraph filter of `whai train-corpus` (line length > 100, contains '.').
Paragraph ids are "<file name>#<index of the paragraph in the file after filtering>".
Picks 2 paragraphs per article at 1/3 and 2/3 of the article."""
import os, sys, json

corpus = sys.argv[1] if len(sys.argv) > 1 else "corpus"
out = sys.argv[2] if len(sys.argv) > 2 else "benchmark/sample_paragraphs.jsonl"

with open(out, "w") as f:
    for name in sorted(n for n in os.listdir(corpus) if n.endswith(".txt")):
        lines = open(os.path.join(corpus, name), encoding="utf-8").read().split("\n")
        paragraphs = [p for p in lines if len(p.encode("utf-8")) > 100 and "." in p]
        if len(paragraphs) < 3:
            continue
        for frac in (1 / 3, 2 / 3):
            i = int(len(paragraphs) * frac)
            f.write(json.dumps({"id": f"{name}#{i}", "article": name[:-4].replace("_", " "), "text": paragraphs[i]}, ensure_ascii=False) + "\n")
print("written", out)
