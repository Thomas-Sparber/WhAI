#!/usr/bin/env python3
"""Figures for the README section "How WhAI works", from the output of demo_brainlevels on the apple corpus.

    python3 tools_gen_apple_corpus.py /tmp/apple
    ./demo_brainlevels /tmp/apple original > benchmark/apple/original.tsv
    ./demo_brainlevels /tmp/apple repaired > benchmark/apple/repaired.tsv
    python3 tools_plot_brainlevels.py

Writes docs/figures/brain_short_term.png, brain_levels_apple.png and apple_cosine.png.
A cluster is colored by the sense of its signature words: words that occur only in the fruit vocabulary or only in
the technology vocabulary of tools_gen_apple_corpus.py. Shared words (the, a, apple, ...) do not count."""
import os
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tools_gen_apple_corpus as gen  # noqa: E402

D = "benchmark/apple"
OUT = "docs/figures"
FRUIT_COLOR, TECH_COLOR, MIXED_COLOR = "#4caf50", "#2196f3", "#9e9e9e"


def vocabulary(v):
    words = set()
    for values in v.values():
        for text in values:
            words.update(w.lower() for w in re.findall(r"[A-Za-z]+", text))
    return words


fruit_all, tech_all = vocabulary(gen.FRUIT), vocabulary(gen.TECH)
FRUIT, TECH = fruit_all - tech_all, tech_all - fruit_all


def read(path):
    clusters, sizes, cosine = [], [], {}
    for line in open(path):
        f = line.rstrip("\n").split("\t")
        if f[0] == "cluster":
            content = [(w.rsplit(":", 1)[0], float(w.rsplit(":", 1)[1])) for w in f[4].split(",") if ":" in w] if f[4] else []
            clusters.append({"snapshot": f[1], "level": int(f[2]), "signature": f[3].split(" "), "content": content,
                             "sources": f[5].split(",") if len(f) > 5 and f[5] else []})
        elif f[0] == "sizes":
            sizes.append([int(x) for x in f[1:]])
        elif f[0] == "cosine":
            cosine[(f[1], f[2])] = float(f[3])
    return clusters, sizes, cosine


def sense(signature):
    fr = sum(w.lower() in FRUIT for w in signature)
    te = sum(w.lower() in TECH for w in signature)
    if fr + te == 0:
        return MIXED_COLOR, 0.5
    share = fr / (fr + te)
    if share >= 0.8:
        return FRUIT_COLOR, share
    if share <= 0.2:
        return TECH_COLOR, share
    return MIXED_COLOR, share


def label(c, n=4):
    """the signature words that carry a sense first, then the rest"""
    words = [w for w in c["signature"] if w.lower() in FRUIT or w.lower() in TECH]
    words += [w for w in c["signature"] if w not in words and w.isalpha() and len(w) > 2]
    text = " ".join(words[:n])
    if len(c["signature"]) > n:
        text += f" ... ({len(c['signature'])})"
    docs = len(c["sources"])
    return f"{text}\n{docs} doc{'s' if docs != 1 else ''}"


def box(ax, x, y, w, h, text, color, fontsize=7, alpha=0.85):
    ax.add_patch(FancyBboxPatch((x - w / 2, y - h / 2), w, h, boxstyle="round,pad=0.02", fc=color, ec="black",
                                lw=0.6, alpha=alpha))
    ax.text(x, y, text, ha="center", va="center", fontsize=fontsize, color="white" if color != "#ffffff" else "black",
            wrap=True)


def short_term_figure(clusters):
    before = [c for c in clusters if c["snapshot"] == "first_paragraph_before_dreaming"]
    after = [c for c in clusters if c["snapshot"] == "first_paragraph_after_dreaming"]
    fig, ax = plt.subplots(figsize=(12, 4.6))
    ax.set_xlim(0, 12)
    ax.set_ylim(0, 5)
    ax.axis("off")
    ax.text(1.2, 4.7, "1. read a paragraph", ha="center", fontsize=10, weight="bold")
    ax.text(1.2, 3.0, "My grandmother slices\na red apple into\nfresh juice. The farmer\nharvests a crisp apple\n"
            "for the autumn market.\n...", ha="center", va="center", fontsize=8, family="monospace",
            bbox=dict(fc="#fff8e1", ec="black", lw=0.6))
    ax.annotate("", xy=(2.6, 3), xytext=(2.2, 3), arrowprops=dict(arrowstyle="->", lw=1.5))

    ax.text(4.3, 4.7, f"2. level 0 = short-term memory\n{len(before)} word-pair clusters", ha="center", fontsize=10,
            weight="bold", va="center")
    sample = before[:4] + before[60:62] + before[140:142]
    for i, c in enumerate(sample):
        y = 3.85 - i * 0.42
        top = ", ".join(w for w, _ in c["content"][:4])
        box(ax, 4.3, y, 3.0, 0.34, f"[{' + '.join(c['signature'])}]  {top} ...", "#8d6e63", fontsize=6.5)
    ax.text(4.3, 0.35, "every pair of words inside the attention window (14 words)\nis a cluster; its content = the words around it",
            ha="center", fontsize=7, style="italic")
    ax.annotate("", xy=(6.3, 3), xytext=(5.9, 3), arrowprops=dict(arrowstyle="->", lw=1.5))
    ax.text(6.1, 3.25, "dream", ha="center", fontsize=8, style="italic")

    ax.text(9.4, 4.7, "3. dreaming: similar clusters merge,\nmerged ones move up, level 0 is emptied",
            ha="center", fontsize=10, weight="bold", va="center")
    for lv in range(4, -1, -1):
        y = 0.65 + lv * 0.75
        ax.text(6.55, y, f"level {lv}", fontsize=8, va="center")
        here = [c for c in after if c["level"] == lv]
        for j, c in enumerate(here):
            color, _ = sense(c["signature"])
            box(ax, 7.95 + j * 1.5, y, 1.42, 0.62, label(c, 3), color, fontsize=6)
        if lv == 0:
            box(ax, 7.95, y, 1.38, 0.5, "(empty)", "#ffffff", fontsize=7, alpha=1)
    save(fig, "brain_short_term.png")


def wrapped_label(c, n=4):
    words = [w for w in c["signature"] if w.lower() in FRUIT or w.lower() in TECH]
    words += [w for w in c["signature"] if w not in words and w.isalpha() and len(w) > 2]
    words = words[:n]
    lines = [" ".join(words[i:i + 2]) for i in range(0, len(words), 2)]
    docs = len(c["sources"])
    lines.append(f"{len(c['signature'])} words, {docs} doc{'s' if docs != 1 else ''}")
    return "\n".join(lines)


def levels_figure(original, repaired, columns=5):
    panels = [("original dreaming (after every paragraph)", original),
              ("repaired dreaming (A4m2, once over all documents)", repaired)]
    rows_needed = []
    for _, clusters in panels:
        final = [c for c in clusters if c["snapshot"] == "final"]
        rows_needed.append(sum(max(1, -(-sum(c["level"] == lv for c in final) // columns)) for lv in range(5)))
    height = max(rows_needed)
    fig, axes = plt.subplots(1, 2, figsize=(13, 1.05 * height + 1.2))
    for ax, (title, clusters) in zip(axes, panels):
        final = [c for c in clusters if c["snapshot"] == "final"]
        ax.set_xlim(-1.2, columns)
        ax.set_ylim(-0.6, height - 0.4)
        ax.axis("off")
        ax.set_title(title, fontsize=10)
        y = height - 1
        for lv in range(4, -1, -1):
            row = sorted([c for c in final if c["level"] == lv], key=lambda c: sense(c["signature"])[1])
            sub_rows = max(1, -(-len(row) // columns))
            ax.text(-1.15, y - (sub_rows - 1) / 2, f"level {lv}" + ("\n(short-term)" if lv == 0 else ""),
                    fontsize=8, va="center", weight="bold")
            if lv < 4:
                ax.axhline(y + 0.5, color="lightgray", lw=0.6)
            if not row:
                ax.text(0.5, y, "(empty)", fontsize=7, va="center", color="gray")
            for j, c in enumerate(row):
                color, _ = sense(c["signature"])
                box(ax, 0.5 + j % columns, y - j // columns, 0.94, 0.86, wrapped_label(c), color, fontsize=6.3)
            y -= sub_rows
    handles = [plt.Rectangle((0, 0), 1, 1, fc=c) for c in (FRUIT_COLOR, TECH_COLOR, MIXED_COLOR)]
    fig.legend(handles, ["fruit concept", "technology concept", "mixed"], loc="lower center", ncol=3, fontsize=9)
    fig.subplots_adjust(bottom=0.1, top=0.93, left=0.02, right=0.98, wspace=0.08)
    save(fig, "brain_levels_apple.png", tight=False)


def cosine_figure(original, repaired):
    words = ["apple", "pie", "juice", "tree", "iphone", "software", "laptop"]
    fig, axes = plt.subplots(1, 2, figsize=(11, 4.4))
    fig.subplots_adjust(wspace=0.35, left=0.08, right=0.86, bottom=0.2)
    for ax, (title, cos) in zip(axes, [("original dreaming", original), ("repaired dreaming (A4m2)", repaired)]):
        m = [[cos[(a, b)] for b in words] for a in words]
        im = ax.imshow(m, vmin=0, vmax=1, cmap="viridis")
        ax.set_xticks(range(len(words)))
        ax.set_xticklabels(words, rotation=45, ha="right")
        ax.set_yticks(range(len(words)))
        ax.set_yticklabels(words)
        ax.grid(False)
        ax.set_title(title, fontsize=10)
        for i in range(len(words)):
            for j in range(len(words)):
                ax.text(j, i, f"{m[i][j]:.2f}", ha="center", va="center", fontsize=7,
                        color="white" if m[i][j] < 0.6 else "black")
    fig.colorbar(im, ax=axes, shrink=0.8, label="cosine of the word vectors")
    save(fig, "apple_cosine.png", tight=False)


def save(fig, name, tight=True):
    if tight:
        fig.tight_layout()
    os.makedirs(OUT, exist_ok=True)
    fig.savefig(os.path.join(OUT, name), dpi=130)
    plt.close(fig)
    print("written", os.path.join(OUT, name))


def main():
    original, sizes, cos_o = read(f"{D}/original.tsv")
    repaired, _, cos_r = read(f"{D}/repaired.tsv")
    short_term_figure(original)
    levels_figure(original, repaired)
    cosine_figure(cos_o, cos_r)
    final = [c for c in original if c["snapshot"] == "final"]
    print("original final clusters per level:", [sum(c["level"] == lv for c in final) for lv in range(5)])
    print("level 0 after every paragraph (max):", max(s[1] for s in sizes))


if __name__ == "__main__":
    main()
