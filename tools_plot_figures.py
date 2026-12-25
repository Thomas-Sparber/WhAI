#!/usr/bin/env python3
"""Creates the figures in docs/figures/ from the raw results in benchmark/.

Values that exist only as tables in the docs (generation experiments, synthetic sweeps) are listed here with the
file they come from. Retrieval results are parsed from the raw evaluation output.
Run from the repository root: python3 tools_plot_figures.py"""
import os
import re

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

OUT = "docs/figures"
os.makedirs(OUT, exist_ok=True)
plt.rcParams.update({"figure.dpi": 120, "font.size": 9, "axes.grid": True, "grid.alpha": 0.3})


def save(fig, name):
    fig.tight_layout()
    fig.savefig(os.path.join(OUT, name))
    plt.close(fig)
    print("written", os.path.join(OUT, name))


def parse_retrieval(path, section="paraphrase"):
    """eval_retrieval output -> {method: (R@1, R@10, MRR)} for one query type"""
    result, active = {}, False
    for line in open(path):
        if line.startswith("==="):
            active = section in line
            continue
        if not active:
            continue
        parts = line.split()
        if len(parts) >= 5 and re.match(r"^[0-9.]+$", parts[-6] if len(parts) >= 8 else "x"):
            name = line[:36].strip()
            nums = re.findall(r"\d+\.\d+", line[36:])
            if len(nums) >= 3:
                result[name] = tuple(float(n) for n in nums[:3])
    return result


def parse_concept(path):
    """eval_concept_retrieval output -> {method: concept@20}"""
    result = {}
    for line in open(path):
        nums = re.findall(r"\d+\.\d+", line[36:])
        if len(nums) >= 4:
            result[line[:36].strip()] = float(nums[1])
    return result


# 1. Next word prediction (docs/vector-generation.md, "Final numbers", test positions)
fig, ax = plt.subplots(figsize=(6, 3))
names = ["unigram", "exact bigram", "trigram WB", "bigram + topic", "trigram + topic", "generator default"]
values = [1106, 394, 372, 338, 336, 342]
bars = ax.bar(names, values, color=["#bbb", "#888", "#4a7", "#47a", "#2a5", "#a64"])
ax.bar_label(bars, fmt="%d")
ax.set_ylabel("perplexity (lower is better)")
ax.set_title("Next word prediction, 59 Wikipedia articles, held-out paragraphs")
plt.setp(ax.get_xticklabels(), rotation=20, ha="right")
save(fig, "generation_perplexity.png")

# 2. Generation trade-off (docs/vector-generation.md, H5 table)
fig, ax = plt.subplots(figsize=(5, 3.5))
points = [("bigram, no topic", 0.62, 0.63), ("bigram + topic", 0.82, 0.57), ("trigram w=0.3", 0.78, 0.71),
          ("trigram w=0.5 (default)", 0.74, 0.78), ("trigram w=1.0", 0.69, 0.90)]
for name, x, y in points:
    ax.scatter(x, y, s=40)
    ax.annotate(name, (x, y), textcoords="offset points", xytext=(5, 3))
ax.set_xlabel("on-topic share of generated content words")
ax.set_ylabel("share of seen trigrams (local grammar)")
ax.set_title("Generation: topic vs. grammar")
ax.set_xlim(0.6, 0.95)
save(fig, "generation_tradeoff.png")

# 3. Sources per cluster (docs/dreaming-retrieval.md, docs/dreaming-experiment.md, brainstats)
fig, ax = plt.subplots(figsize=(6, 3))
levels = ["L2", "L3", "L4", "L5"]
series = {"original dreaming (59 articles)": [1.00, 1.17, 1.24, 1.46],
          "V11 cross-document (20 articles)": [4.80, 8.34, 18.25, 0],
          "A4m2 recurring pairs (20 articles)": [9.05, 9.86, 0, 0]}
width = 0.27
for i, (name, vals) in enumerate(series.items()):
    ax.bar([x + (i - 1) * width for x in range(4)], vals, width, label=name)
ax.set_xticks(range(4), levels)
ax.set_ylabel("sources (articles) per cluster")
ax.set_title("Original clusters are fragments of a single article")
ax.legend(fontsize=7)
save(fig, "sources_per_cluster.png")

# 4. Wikipedia retrieval, paraphrase queries (raw: benchmark/dreaming-experiment/...)
brains = [("original", "benchmark/dreaming-experiment/retrieval_sub20_original.txt"),
          ("V11", "benchmark/dreaming-experiment/retrieval_sub20_v11.txt"),
          ("A4", "benchmark/dreaming-experiment/round2/retrieval_sub20_A4.txt"),
          ("A4m2", "benchmark/dreaming-experiment/round2/retrieval_sub20_A4m2.txt"),
          ("AT4m2", "benchmark/dreaming-experiment/round2/retrieval_sub20_AT4m2.txt"),
          ("AP4m2", "benchmark/dreaming-experiment/round2/retrieval_sub20_AP4m2.txt")]
methods = ["bm25+cluster all(k=3,a=0.3)", "bm25+cluster L2(k=3,a=0.3)", "bm25+vec cluster all(l=0.3)", "route cluster(R=10)"]
data = {b: parse_retrieval(p) for b, p in brains if os.path.exists(p)}
fig, axes = plt.subplots(1, 2, figsize=(9, 3.2), sharey=True)
for ax, idx, label in ((axes[0], 0, "R@1"), (axes[1], 1, "R@10")):
    width = 0.13
    for i, (b, _) in enumerate(brains):
        if b not in data:
            continue
        vals = [data[b].get(m, (0, 0, 0))[idx] for m in methods]
        ax.bar([x + (i - 2.5) * width for x in range(len(methods))], vals, width, label=b)
    ref = data["original"]
    ax.axhline(ref["bm25"][idx], color="k", lw=1, ls="--", label="BM25")
    ax.axhline(ref["bm25+ppmi(k=3,a=0.3)"][idx], color="r", lw=1, ls=":", label="PPMI expansion (no clusters)")
    ax.set_xticks(range(len(methods)), ["expand all", "expand L2", "vector hybrid", "routing R=10"], rotation=15)
    ax.set_title(f"{label}, 40 paraphrase queries")
    ax.set_ylim(0.3, 0.9)
axes[0].set_ylabel("share of queries")
handles, labels = axes[0].get_legend_handles_labels()
fig.legend(handles, labels, loc="lower center", ncol=8, fontsize=7, bbox_to_anchor=(0.5, -0.02))
fig.suptitle("Wikipedia paragraph retrieval (20 articles): no dreaming variant beats BM25", fontsize=9)
fig.tight_layout(rect=(0, 0.08, 1, 1))
fig.savefig(os.path.join(OUT, "retrieval_wikipedia.png"))
plt.close(fig)
print("written", os.path.join(OUT, "retrieval_wikipedia.png"))

# 5. Synthetic cluster purity (docs/dreaming-experiment.md, round 2, level 2, seed 7)
rows = [("original", 0.846, 0.346), ("V11", 0.311, 0.220), ("V11+stopwords", 0.315, 0.225), ("V11+size 20", 0.422, 0.268),
        ("V11+PPMI", 0.296, 0.207), ("V11+two-stage", 0.424, 0.289), ("V11+size+two-stage", 0.530, 0.322),
        ("A0 source rule", 0.466, 0.214), ("A1 +stopwords", 0.450, 0.209), ("A4 +size 20", 0.536, 0.253),
        ("AT4 +two-stage", 0.620, 0.253), ("AP4 +PPMI", 0.558, 0.255),
        ("A4m2 recurring", 0.734, 0.268), ("AT4m2", 0.731, 0.263), ("AP4m2", 0.756, 0.255),
        ("A4 clean index", 0.598, 0.257), ("AT4 clean index", 0.575, 0.251)]
fig, ax = plt.subplots(figsize=(8, 3.3))
x = range(len(rows))
ax.bar(x, [r[1] for r in rows], label="purity", color="#47a")
ax.bar(x, [r[2] for r in rows], label="chance", color="#ccc", width=0.4)
ax.set_xticks(list(x), [r[0] for r in rows], rotation=35, ha="right")
ax.set_ylabel("purity of level 2 clusters")
ax.set_title("Synthetic concept corpus: which change makes clusters concepts? (original: only 5 clusters)")
ax.legend()
save(fig, "synthetic_purity.png")

# 6. Learning curve (seed 7): before the index fix (round 2, dashed) and with a clean candidate index (round 4, solid)
#    raw: benchmark/dreaming-experiment/round2/synthetic_seeds_learning_curve_size.txt, round4/synthetic_learning_curve_clean_index.txt
fig, ax = plt.subplots(figsize=(5.5, 3.2))
sizes = [8, 15, 23, 30]
for name, vals, color, style in (("A4 (index bug)", [0.696, 0.620, 0.559, 0.536], "#888", "--"),
                                 ("AT4 two-stage (index bug)", [0.706, 0.624, 0.587, 0.620], "#2a5", "--"),
                                 ("A4 (clean index)", [0.708, 0.631, 0.591, 0.598], "#888", "-"),
                                 ("AT4 two-stage (clean index)", [0.707, 0.632, 0.586, 0.575], "#2a5", "-"),
                                 ("A4m2 (clean)", [0.933, 0.882, 0.806, 0.734], "#47a", "-"),
                                 ("AT4m2 two-stage (clean)", [0.939, 0.883, 0.809, 0.731], "#a64", "-")):
    ax.plot(sizes, vals, marker="o", color=color, ls=style, label=name)
ax.set_xlabel("paragraphs per article")
ax.set_ylabel("purity (level 2)")
ax.set_title("Learning curve: the two-stage advantage was the index bug")
ax.legend(fontsize=6)
save(fig, "learning_curve_synthetic.png")

# 7. Seeds (round 2): mean and range
fig, axes = plt.subplots(1, 2, figsize=(8, 3))
variants = {"A4": ([0.536, 0.543, 0.546], [0.747, 0.732, 0.774]), "AT4": ([0.620, 0.582, 0.568], [0.737, 0.718, 0.747]),
            "AP4": ([0.558, 0.567, 0.564], [0.798, 0.796, 0.772]), "A4m2": ([0.734, 0.730, 0.749], [0.753, 0.756, 0.763]),
            "AT4m2": ([0.731, 0.737, 0.750], [0.769, 0.758, 0.765]), "AP4m2": ([0.756, 0.761, 0.768], [0.788, 0.805, 0.803])}
for ax, idx, label in ((axes[0], 0, "purity"), (axes[1], 1, "concept F1")):
    names = list(variants)
    means = [sum(variants[n][idx]) / 3 for n in names]
    lows = [m - min(variants[n][idx]) for n, m in zip(names, means)]
    highs = [max(variants[n][idx]) - m for n, m in zip(names, means)]
    ax.bar(names, means, yerr=[lows, highs], capsize=3, color=["#888", "#2a5", "#a64"] * 2)
    ax.set_ylim(0.4, 0.85)
    ax.set_title(f"{label}, 3 seeds (min-max), before the index fix")
save(fig, "synthetic_seeds.png")

# 7b. Epochs and transfer (round 4, raw: benchmark/dreaming-experiment/round4/synthetic_clean_index_epochs_transfer.txt)
fig, axes = plt.subplots(1, 2, figsize=(9, 3))
epochs = list(range(6))
axes[0].plot(epochs, [0.598, 0.565, 0.571, 0.587, 0.585, 0.585], marker="o", label="A4 purity")
axes[0].plot(epochs, [0.734, 0.740, 0.736, 0.733, 0.737, 0.736], marker="o", label="A4m2 purity")
axes[0].plot(epochs, [0.753, 0.770, 0.761, 0.773, 0.764, 0.778], marker="s", ls=":", label="A4m2 concept F1")
axes[0].set_xlabel("epoch (concepts of the previous epoch decide the similarity)")
axes[0].set_title("Epochs on the same data: stable, no gain")
axes[0].set_ylim(0.5, 0.85)
axes[0].legend(fontsize=7)
seeds = ["21", "22", "23"]
alone = [0.962, 0.949, 0.948]
general = [0.968, 0.948, 0.952]
general3 = [0.968, 0.949, 0.958]
x = range(3)
axes[1].bar([i - 0.25 for i in x], alone, 0.25, label="alone")
axes[1].bar(list(x), general, 0.25, label="+ general concepts (epoch 0)")
axes[1].bar([i + 0.25 for i in x], general3, 0.25, label="+ general concepts (epoch 3)")
axes[1].set_xticks(list(x), [f"seed {s}" for s in seeds])
axes[1].set_ylim(0.9, 1.0)
axes[1].set_title("Transfer to small brains (A4m2): no effect")
axes[1].legend(fontsize=7)
save(fig, "epochs_transfer.png")

# 8. Synthetic retrieval with known concepts (raw: benchmark/dreaming-experiment/round3/)
brains = ["orig", "A4", "A4m2", "AT4", "AT4m2", "AP4m2"]
data = {b: parse_concept(f"benchmark/dreaming-experiment/round3/retrieval_{b}.txt") for b in brains
        if os.path.exists(f"benchmark/dreaming-experiment/round3/retrieval_{b}.txt")}
methods = [("vec cluster only", "cluster vectors"), ("bm25+cluster all(k=30,a=0.3)", "expansion k=30"),
           ("route cluster(R=3)", "routing (clusters)"), ("route words(R=3)", "routing (raw words)")]
fig, ax = plt.subplots(figsize=(8, 3.2))
width = 0.13
for i, b in enumerate(brains):
    if b not in data:
        continue
    ax.bar([x + (i - 2.5) * width for x in range(len(methods))], [data[b].get(m, 0) for m, _ in methods], width, label=b)
ref = data.get("orig", {})
ax.axhline(ref.get("ORACLE expansion(a=0.1)", 1.0), color="g", ls="--", lw=1, label="oracle")
ax.axhline(ref.get("vec ppmi only", 1.0), color="r", ls=":", lw=1, label="PPMI control")
ax.axhline(ref.get("bm25", 0.047), color="k", ls="--", lw=1, label="BM25 / chance")
ax.set_xticks(range(len(methods)), [m[1] for m in methods])
ax.set_ylabel("concept@20")
ax.set_ylim(0, 1.1)
ax.set_title("Finding paragraphs without any query word (synthetic, known concepts)")
ax.legend(fontsize=7, ncol=9, loc="upper center", bbox_to_anchor=(0.5, -0.1))
save(fig, "concept_retrieval_synthetic.png")

# 9. Memory (peak RSS of whai train-corpus, /usr/bin/time; docs/dreaming-experiment.md and commit messages)
fig, ax = plt.subplots(figsize=(6.5, 3))
rows = [("original\n(20 art.)", 286), ("V11\n(20 art.)", 2812), ("A4m2 one-pass\n(20 art.)", 1591),
        ("A4m2 two-pass\n(20 art.)", 847), ("A4m2 two-pass,\nno successors (20)", 599), ("AT4 two-stage\n(10 art.)", 4401)]
bars = ax.bar([r[0] for r in rows], [r[1] for r in rows], color=["#888", "#a64", "#47a", "#4a7", "#2a5", "#c33"])
ax.bar_label(bars, fmt="%d MB")
ax.axhline(6144, color="r", ls="--", lw=1)
ax.text(0, 5900, "container limit 6 GB (incl. tmpfs and other processes)", fontsize=7, color="r", va="top")
ax.set_ylabel("peak memory (MB)")
ax.set_title("Memory of dreaming variants")
plt.setp(ax.get_xticklabels(), fontsize=7)
save(fig, "memory.png")

# 10. Learning curve on Wikipedia (raw: benchmark/dreaming-experiment/round4/<size>_<brain>_{paragraph,article}.txt)
R4 = "benchmark/dreaming-experiment/round4"
if os.path.isdir(R4):
    sizes = [10, 20, 40, 59]
    fig, axes = plt.subplots(1, 2, figsize=(9, 3.3))
    curves = [("orig", "bm25", "BM25", "k", "--"),
              ("orig", "bm25+cluster all(k=3,a=0.3)", "expand (original dreaming)", "#888", "-"),
              ("A4m2", "bm25+cluster all(k=3,a=0.3)", "expand (repaired, A4m2)", "#47a", "-"),
              ("AT4m2", "bm25+cluster all(k=3,a=0.3)", "expand (two-stage, AT4m2)", "#2a5", "-"),
              ("A4m2", "bm25+vec cluster L2(l=0.3)", "vector hybrid (A4m2)", "#a64", "-"),
              ("A4m2", "bm25+ppmi(k=3,a=0.3)", "control: PPMI expansion", "r", ":"),
              ("A4m2", "bm25+vec ppmi(l=0.3)", "control: PPMI vector hybrid", "m", ":")]
    for ax, kind, section, label in ((axes[0], "paragraph", "paraphrase", "paragraph R@1 (paraphrase queries)"),
                                     (axes[1], "article", "article", "article A@1 (article queries)")):
        for brain, method, name, color, style in curves:
            xs, ys = [], []
            for n in sizes:
                path = f"{R4}/{n}_{brain}_{kind}.txt"
                if os.path.exists(path):
                    values = parse_retrieval(path, section)
                    if method in values:
                        xs.append(n)
                        ys.append(values[method][0])
            if xs:
                top = (method == "bm25")
                ax.plot(xs, ys, marker="o", color=color, ls=style, label=name, zorder=6 if top else 3, lw=2.2 if top else 1.4)
        ax.set_xlabel("Wikipedia articles in the brain (queries of these articles)")
        ax.set_title(label)
    axes[0].set_ylabel("share of queries")
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="lower center", ncol=4, fontsize=7, bbox_to_anchor=(0.5, -0.02))
    fig.tight_layout(rect=(0, 0.12, 1, 1))
    fig.savefig(os.path.join(OUT, "learning_curve_wikipedia.png"))
    plt.close(fig)
    print("written", os.path.join(OUT, "learning_curve_wikipedia.png"))

# 11. Efficiency at equal quality (raw: benchmark/efficiency/*.txt from eval_efficiency)
def parse_efficiency(path):
    rows = {}
    for line in open(path):
        nums = re.findall(r"\d+\.?\d*", line[28:])
        if len(nums) >= 6 and not line.startswith("method"):
            rows[line[:28].strip()] = [float(n) for n in nums[:6]]
    return rows
if os.path.exists("benchmark/efficiency/wikipedia59_orig.txt"):
    fig, axes = plt.subplots(1, 2, figsize=(9.5, 3.6))
    for ax, path, qi, qlabel, title in ((axes[0], "benchmark/efficiency/wikipedia59_orig.txt", 4, "A@1 (article queries)", "Wikipedia, 59 articles (original dreaming)"),
                                        (axes[1], "benchmark/efficiency/synthetic_A4m2.txt", 4, "concept@20", "Synthetic, other vocabulary (A4m2)")):
        rows = parse_efficiency(path)
        synthetic = "synthetic" in path
        for i, (name, vals) in enumerate(rows.items()):
            color = "#2a5" if "cluster" in name else ("#c33" if "ppmi" in name else "#333")
            ax.scatter(vals[2] / 1000.0, vals[qi], s=20 + vals[1] * (20 if synthetic else 0.5), color=color, alpha=0.8)
            offset = (4, 2) if not synthetic else (4, -12 - 10 * (i % 3))
            ax.annotate(f"{name}, {vals[1]:.1f} MB", (vals[2] / 1000.0, vals[qi]), fontsize=6, textcoords="offset points", xytext=offset)
        if synthetic:
            ax.set_xlim(0, 2.2)
            ax.set_ylim(-0.05, 1.1)
            ax.set_xlabel("query latency, median (ms)")
        else:
            ax.set_xscale("log")
            ax.set_xlabel("query latency, median (ms, log scale)")
        ax.set_ylabel(qlabel)
        ax.set_title(title, fontsize=8)
    fig.suptitle("Quality vs. speed: clusters (green), PPMI (red), plain statistics (black); point size = index size", fontsize=8)
    save(fig, "efficiency.png")

# 12. Hierarchy (benchmark/hierarchy/one_epoch_per_level_stopword_df_0.5.txt, S_E1_m2)
fig, axes = plt.subplots(1, 2, figsize=(9, 3))
lv = ["L2", "L3", "L4", "L5"]
axes[0].plot(lv, [0.833, 0.840, 0.805, 0.828], marker="o", label="topic purity")
axes[0].plot(lv, [0.556, 0.420, 0.429, 0.293], marker="o", ls="--", color="#888", label="chance")
axes[0].plot(lv, [0.333, 0.500, 0.333, 0.349], marker="s", color="#c33", label="abstraction share")
axes[0].plot(lv, [0.400, 0.553, 0.373, 0.444], marker="s", ls="--", color="#e99", label="abstraction chance")
axes[0].set_ylim(0, 1)
axes[0].set_title("One merge epoch per level: pure, but not more abstract")
axes[0].legend(fontsize=7)
axes[1].bar(lv, [3.0, 5.0, 8.5, 17.5], label="signature words")
axes[1].plot(lv, [4.35, 4.31, 5.95, 9.61], marker="o", color="#a64", label="sources per cluster")
axes[1].set_title("Higher levels: larger concepts from more sources")
axes[1].legend(fontsize=7)
save(fig, "hierarchy.png")
