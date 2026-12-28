#!/usr/bin/env python3
"""Aggregates eval_contrast results over seeds: real corpus vs. null corpus (consequences independent of the claim).

usage: tools_analyze_contrast.py <dir with real_s<N>/result.txt and null_s<N>/result.txt> [seeds...]

A separation counts as learned from the data only if it appears on the real corpus and disappears (AUC ~ 0.5,
polarity precision ~ base rate) on the null corpus, whose texts are identical except for the link between claim and
consequence."""
import re
import statistics as st
import sys

AUC_COLS = ["neg ins vs some (seen)", "neg ins vs a (seen)", "neg ins vs some (held-out)",
            "neg subst (seen)", "neg subst (held-out)", "antonym vs synonym"]
RET_COLS = ["MRR", "cover@10", "polP@10 same head", "neg polP@10 any (seen)", "neg polP@10 any (held-out)"]


def parse(path):
    text = open(path).read()
    auc, ret, ops, base = {}, {}, [], None
    section = None
    for line in text.splitlines():
        if line.startswith("pair AUC"):
            section = "auc"
            continue
        if line.startswith("retrieval of training"):
            section = "ret"
            continue
        if line.startswith("emergent operators"):
            section = "ops"
            continue
        m = re.search(r"base rate of negated documents: ([0-9.]+)", line)
        if m:
            base = float(m.group(1))
        if section == "ops":
            m = re.match(r"\s+(\S+)\s+g = ([0-9.]+)\s+significant for (\d+) heads, best splitter of (\d+)", line)
            if m:
                ops.append((m.group(1), float(m.group(2)), int(m.group(3)), int(m.group(4))))
            elif line.startswith("splits"):
                section = None
        parts = re.split(r"\s{2,}", line.strip())
        if section in ("auc", "ret") and len(parts) >= 6 and re.match(r"^[0-9.]+$", parts[1] or ""):
            vals = [float(x) for x in parts[1:]]
            (auc if section == "auc" else ret)[parts[0]] = vals
    return auc, ret, ops, base


def main():
    d = sys.argv[1]
    seeds = sys.argv[2:] or ["1", "2", "3"]
    data = {v: [parse(f"{d}/{v}_s{s}/result.txt") for s in seeds] for v in ("real", "null")}
    names = list(data["real"][0][0].keys())
    print(f"pair AUC, mean over seeds {','.join(seeds)} (min-max); 0.5 = no separation\n")
    for i, col in enumerate(AUC_COLS):
        print(f"--- {col}")
        print(f"{'representation':22s} {'real':>20s} {'null':>20s}")
        for n in names:
            row = []
            for v in ("real", "null"):
                xs = [r[0][n][i] for r in data[v] if n in r[0]]
                row.append(f"{st.mean(xs):.3f} ({min(xs):.2f}-{max(xs):.2f})")
            print(f"{n:22s} {row[0]:>20s} {row[1]:>20s}")
        print()
    rnames = list(data["real"][0][1].keys())
    base = {v: st.mean(r[3] for r in data[v]) for v in ("real", "null")}
    print(f"retrieval without gate, mean over seeds (base rate of negated documents: real {base['real']:.3f}, null {base['null']:.3f})\n")
    for i, col in enumerate(RET_COLS):
        print(f"--- {col}")
        for n in rnames:
            row = []
            for v in ("real", "null"):
                xs = [r[1][n][i] for r in data[v] if n in r[1]]
                row.append(f"{st.mean(xs):.3f} ({min(xs):.2f}-{max(xs):.2f})")
            print(f"{n:22s} {row[0]:>20s} {row[1]:>20s}")
        print()
    print("emergent operators (seed 1): token, strength g, significant heads, best splitter of")
    for v in ("real", "null"):
        print(f"  {v}: " + ", ".join(f"{t} {g:.2f}/{h}/{b}" for t, g, h, b in data[v][0][2][:8]))


if __name__ == "__main__":
    main()
