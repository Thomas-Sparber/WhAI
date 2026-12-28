#!/usr/bin/env python3
"""Minimal pairs from a corpus itself, balanced for the frequency of the changed token and for sentence length.

  neg_insert   s2 = a real sentence of the corpus with exactly one negation token (not, no, never, without),
               s1 = the same sentence without that token
  ctrl_insert  s2 = a real sentence with exactly one neutral token (also, often, usually, ...), s1 = without it;
               for every negation pair the control token with the nearest corpus frequency is used (ratio reported),
               and a control sentence of the same length (+-1 token) is chosen
The token lists are used to BUILD THE TEST only; the learning mechanisms never see them.

usage: tools_make_corpus_pairs.py <corpus dir> <out dir> [pairs per kind=150] [--seed N]"""
import math
import os
import random
import re
import sys
from collections import Counter, defaultdict

TOKEN = re.compile(r"#[\w]+|@[\w]+|\d+(?:[.,]\d+)+|\d+|[A-Za-z]+(?:[-_'.][A-Za-z]+)*|[^\w\s]")
NEGATIONS = ["not", "no", "never", "without"]
NEUTRAL = ["also", "often", "usually", "very", "still", "really", "generally", "typically", "commonly", "sometimes",
           "mostly", "frequently", "normally", "especially", "particularly", "already", "now", "then", "always", "further"]


def main():
    src, out = sys.argv[1], sys.argv[2]
    n_pairs = int(sys.argv[3]) if len(sys.argv) > 3 and not sys.argv[3].startswith("--") else 150
    seed = int(sys.argv[sys.argv.index("--seed") + 1]) if "--seed" in sys.argv else 1
    rnd = random.Random(seed)
    freq = Counter()
    sentences = []
    for f in sorted(os.listdir(src)):
        if not f.endswith(".txt"):
            continue
        for line in open(os.path.join(src, f), errors="replace"):
            if len(line) <= 100 or "." not in line:
                continue
            toks_line = TOKEN.findall(line)
            freq.update(toks_line)
            for s in re.split(r"(?<=\.)\s+(?=[A-Z])", line.strip()):
                toks = TOKEN.findall(s)
                if 8 <= len(toks) <= 30 and toks[-1] == ".":
                    sentences.append(toks)
    neutral = [w for w in NEUTRAL if freq[w] >= 5]
    by_token = defaultdict(list)
    for toks in sentences:
        c = Counter(toks)
        negs = [w for w in NEGATIONS if c[w]]
        neus = [w for w in neutral if c[w]]
        if len(negs) == 1 and c[negs[0]] == 1 and not neus:
            by_token[("neg", negs[0])].append(toks)
        elif not negs and len(neus) == 1 and c[neus[0]] == 1:
            by_token[("ctrl", neus[0])].append(toks)
    neg_pool = [(w, t) for (k, w), lst in by_token.items() if k == "neg" for t in lst]
    rnd.shuffle(neg_pool)
    ctrl_by_len = defaultdict(lambda: defaultdict(list))
    for (k, w), lst in by_token.items():
        if k == "ctrl":
            for t in lst:
                ctrl_by_len[w][len(t)].append(t)
    used = set()
    rows, ratios = [], []
    for w, toks in neg_pool:
        if len(rows) >= 2 * n_pairs:
            break
        # control token with the nearest corpus frequency that has a sentence of the same length (+-1)
        options = sorted(neutral, key=lambda c: abs(math.log(freq[c] / freq[w])))
        ctrl = None
        for c in options:
            for L in (len(toks), len(toks) - 1, len(toks) + 1):
                cands = [t for t in ctrl_by_len[c].get(L, []) if id(t) not in used]
                if cands:
                    ctrl = (c, rnd.choice(cands))
                    break
            if ctrl:
                break
        if not ctrl:
            continue
        used.add(id(ctrl[1]))
        ratios.append(freq[ctrl[0]] / freq[w])
        drop = lambda t, tok: " ".join(x for i, x in enumerate(t) if not (x == tok and i == t.index(tok)))
        rows.append(("neg_insert", drop(toks, w), " ".join(toks), w))
        rows.append(("ctrl_insert", drop(ctrl[1], ctrl[0]), " ".join(ctrl[1]), ctrl[0]))
    os.makedirs(out, exist_ok=True)
    with open(f"{out}/pairs.tsv", "w") as fh:
        fh.write("kind\ts1\ts2\thead\theldout\n")
        for kind, a, b, w in rows:
            fh.write(f"{kind}\t{a}\t{b}\t{w}\t0\n")
    negc = Counter(r[3] for r in rows if r[0] == "neg_insert")
    ctlc = Counter(r[3] for r in rows if r[0] == "ctrl_insert")
    gm = math.exp(sum(math.log(r) for r in ratios) / len(ratios)) if ratios else float("nan")
    print(f"{src}: {len(rows) // 2} pairs per kind; negation tokens {dict(negc)}; control tokens {dict(ctlc)}; "
          f"frequency ratio control/negation: geometric mean {gm:.2f}, within 2x: {sum(0.5 <= r <= 2 for r in ratios)}/{len(ratios)}")


if __name__ == "__main__":
    main()
