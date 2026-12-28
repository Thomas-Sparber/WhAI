#!/usr/bin/env python3
"""Coupling strength of a corpus, measured on the raw text before any training.

(i) ordered coupling: mutual information (bits) between a token and the tokens 3..12 positions later, minus the same
    mutual information after shuffling the tokens within every document. Shuffling keeps the bag of words of every
    document (topic), so the difference is the coupling that depends on order: "what follows".
(ii) negation coupling: how much the continuation (+3..+12) of a head changes when a negation token stands next to it
    (distance <= 2): Jensen-Shannon divergence with / without the token, minus a permutation null in which the labels
    are only exchanged within the same source (article). The same for control tokens of equal corpus frequency
    (the 5 tokens with the nearest frequency to each negation token). Reported: mean excess over the null, and the
    share of heads where the excess is positive.
    The negation tokens (not, no, never, without) and the frequency matching are used for MEASURING only; the
    learning mechanisms of eval_contrast never see them.

usage: tools_measure_coupling.py <corpus dir with *.txt> [--seed N] [--max-heads N]"""
import math
import os
import random
import re
import sys
from collections import Counter, defaultdict

TOKEN = re.compile(r"#[\w]+|@[\w]+|\d+(?:[.,]\d+)+|\d+|[A-Za-z]+(?:[-_'.][A-Za-z]+)*|[^\w\s]")
NEGATIONS = ["not", "no", "never", "without"]


def load(d):
    docs = []
    for f in sorted(os.listdir(d)):
        if not f.endswith(".txt"):
            continue
        for line in open(os.path.join(d, f), errors="replace"):
            if len(line) > 100 and "." in line:
                docs.append((f, TOKEN.findall(line)))
    return docs


def mutual_information(docs, vocab, lo=3, hi=12):
    joint, left, right = Counter(), Counter(), Counter()
    n = 0
    oov = len(vocab)
    for _, toks in docs:
        ids = [vocab.get(t, oov) for t in toks]
        for i in range(len(ids)):
            for k in range(lo, hi + 1):
                if i + k >= len(ids):
                    break
                a, b = ids[i], ids[i + k]
                joint[(a, b)] += 1
                left[a] += 1
                right[b] += 1
                n += 1
    mi = 0.0
    for (a, b), c in joint.items():
        mi += c / n * math.log2(c * n / (left[a] * right[b]))
    return mi


def js(p, q):
    sp, sq = sum(p.values()), sum(q.values())
    keys = set(p) | set(q)
    v = len(keys) + 1
    a = 0.1
    out = 0.0
    for k in keys:
        x = (p.get(k, 0) + a) / (sp + a * v)
        y = (q.get(k, 0) + a) / (sq + a * v)
        m = (x + y) / 2
        out += 0.5 * x * math.log(x / m) + 0.5 * y * math.log(y / m)
    return out


def operator_coupling(docs, op, heads, rng, perms=20, max_occ=300):
    """excess JS of the continuation with / without op near the head, over a source-stratified permutation null"""
    excess = []
    for h, occs in heads.items():
        if h == op:
            continue
        occ = occs if len(occs) <= max_occ else rng.sample(occs, max_occ)
        labels, conts, sources = [], [], []
        for d, i in occ:
            toks = docs[d][1]
            near = {toks[j] for j in range(max(0, i - 2), min(len(toks), i + 3)) if j != i}
            labels.append(op in near)
            conts.append(Counter(toks[i + 3:i + 13]))
            sources.append(docs[d][0])
        n1 = sum(labels)
        if n1 < 10 or len(labels) - n1 < 10:
            continue

        def div(lab):
            p, q = Counter(), Counter()
            for l, c in zip(lab, conts):
                (p if l else q).update(c)
            return js(p, q)

        obs = div(labels)
        groups = defaultdict(list)
        for idx, s in enumerate(sources):
            groups[s].append(idx)
        nulls = []
        for _ in range(perms):
            lab = list(labels)
            for idxs in groups.values():
                vals = [lab[i] for i in idxs]
                rng.shuffle(vals)
                for i, v in zip(idxs, vals):
                    lab[i] = v
            nulls.append(div(lab))
        nulls.sort()
        excess.append(obs - nulls[int(0.95 * (len(nulls) - 1))])
    return excess


def main():
    d = sys.argv[1]
    seed = int(sys.argv[sys.argv.index("--seed") + 1]) if "--seed" in sys.argv else 1
    max_heads = int(sys.argv[sys.argv.index("--max-heads") + 1]) if "--max-heads" in sys.argv else 300
    rng = random.Random(seed)
    docs = load(d)
    freq = Counter(t for _, toks in docs for t in toks)
    vocab = {t: i for i, (t, _) in enumerate(freq.most_common(3000))}
    mi = mutual_information(docs, vocab)
    shuffled = [(f, rng.sample(t, len(t))) for f, t in docs]
    mi_shuf = mutual_information(shuffled, vocab)
    print(f"{d}: {len(docs)} documents, {sum(freq.values())} tokens")
    print(f"ordered coupling: MI(+3..+12) = {mi:.4f} bits, within-document shuffled = {mi_shuf:.4f} bits, order-dependent = {mi - mi_shuf:.4f} bits")

    # heads: frequent alphabetic tokens with their occurrences
    occ = defaultdict(list)
    for di, (_, toks) in enumerate(docs):
        for i, t in enumerate(toks):
            occ[t].append((di, i))
    negs = [n for n in NEGATIONS if freq[n] >= 20]
    by_freq = sorted((c, t) for t, c in freq.items() if t.isalpha() and t not in NEGATIONS)
    controls = {}
    for n in negs:
        controls[n] = sorted(by_freq, key=lambda ct: abs(math.log(ct[0] / freq[n])))[:5]

    def heads_near(op):
        """heads that occur next to op at least 10 times (the only ones where a split can be tested)"""
        near = Counter()
        for di, i in occ[op]:
            toks = docs[di][1]
            for j in range(max(0, i - 2), min(len(toks), i + 3)):
                if j != i and toks[j].isalpha():
                    near[toks[j]] += 1
        chosen = [t for t, c in near.most_common() if c >= 10 and freq[t] >= 30][:max_heads]
        return {t: occ[t] for t in chosen}

    print(f"negation coupling (excess JS over a source-stratified permutation null; heads with >= 10 co-occurrences):")
    rows = []
    for n in negs:
        ex = operator_coupling(docs, n, heads_near(n), rng)
        cex = []
        for _, c in controls[n]:
            cex += operator_coupling(docs, c, heads_near(c), rng)
        m = sum(ex) / len(ex) if ex else float("nan")
        cm = sum(cex) / len(cex) if cex else float("nan")
        pos = sum(e > 0 for e in ex) / len(ex) if ex else float("nan")
        cpos = sum(e > 0 for e in cex) / len(cex) if cex else float("nan")
        rows.append((n, freq[n], len(ex), m, pos, len(cex), cm, cpos))
        print(f"  {n:8s} (x{freq[n]:6d}): heads {len(ex):4d}, mean excess {m:+.4f}, significant {pos:.2f} | "
              f"controls {', '.join(t for _, t in controls[n])}: heads {len(cex):4d}, mean excess {cm:+.4f}, significant {cpos:.2f}")
    if rows:
        def wmean(i, k):
            w = sum(r[k] for r in rows if r[k] and not math.isnan(r[i]))
            return sum(r[i] * r[k] for r in rows if r[k] and not math.isnan(r[i])) / w if w else float("nan")
        print(f"summary: negation mean excess {wmean(3, 2):+.4f} (significant {wmean(4, 2):.2f}) vs. controls {wmean(6, 5):+.4f} "
              f"(significant {wmean(7, 5):.2f}); negation-specific coupling = {wmean(3, 2) - wmean(6, 5):+.4f}")


if __name__ == "__main__":
    main()
