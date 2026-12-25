# WhAI (Whitebox AI) 🧠

> **Because you shouldn't need a datacenter to understand how your AI thinks.**

WhAI (=Whitebox AI) is an experimental language engine written in pure C++. Unlike neural networks, it describes
language with transparent statistics and a hierarchy of word clusters ("brain levels") that is built in a
"dreaming" phase. Every generated word and every search result can be traced back to its training sources.

This README is also a short research report. It asks whether the dreaming hierarchy, the central idea of WhAI,
creates knowledge that is useful beyond plain statistics. All numbers can be reproduced with the tools in this
repository. Details and raw data are linked in every section.

**Contents:** [Abstract](#abstract) · [1 Thesis](#1-introduction-and-thesis) · [2 System](#2-the-system) ·
[3 Method](#3-method) · [4 Results](#4-results) ([4.7 Efficiency](#47-efficiency-at-equal-quality)) · [5 Discussion](#5-discussion) · [6 Conclusion](#6-conclusion-and-future-work) ·
[Build and usage](#build-and-usage)

---

## Abstract

We tested whether WhAI's dreaming hierarchy is useful (a) for text generation and (b) as a knowledge base for
retrieval.
- **Generation.** Exact n-gram statistics plus a retrieval-based topic model reduce the perplexity on held-out
  Wikipedia text from 663 (cluster bigrams of the original model) to 342. Generated text stays on topic more often
  (39% -> 69% on-topic words).
- **Retrieval, diagnosis.** The original dreaming produces fragments of single paragraphs (1.0-1.5 sources per
  cluster), and it does not improve on BM25.
- **Repair.** We located six causes in the merge procedure, among them a candidate index that ranked clusters by
  duplicated weight-1 entries. After the repair, dreaming builds cross-document concepts: on a synthetic corpus with
  known topics, cluster purity rises from 0.31 to 0.73-0.75 (chance about 0.26).
- **Use of the concepts.** In a synthetic retrieval test, the repaired clusters find documents without any query word
  at oracle level (concept@20 0.94-1.0, chance 0.05). Routing through cluster sources does this where raw word counts
  fail (1.0 vs. 0.09).
- **Limits.** A distributional baseline (PPMI co-occurrence vectors) is equally good. On Wikipedia, with 10 to 59
  articles, no cluster method beats BM25 or the controls without clusters, neither for paragraphs nor for articles.
- **Two-stage dreaming and epochs.** A second dreaming stage that compares clusters through the concepts of the first,
  repeated epochs, and the transfer of concepts from a general to a specialized brain are stable, but they bring no
  measurable gain once the index bug is fixed.
- **Efficiency.** Cluster routing is not more efficient than comparable statistics: PPMI centroids solve the
  vocabulary-mismatch task at the same latency and size, and on Wikipedia routing by raw word counts is better and 6x faster.

We conclude that, in its current form, dreaming creates real but redundant knowledge. It reproduces what
co-occurrence statistics already contain, at a higher cost.

---

## 1 Introduction and thesis

Modern language models need large hardware, and their knowledge cannot be inspected. WhAI tries the opposite: it
stores language as countable, inspectable structures in C++.
1. **Word pair clusters:** every word pair in a window gets a cluster with its context words.
2. **Dreaming:** similar clusters are merged repeatedly into more abstract clusters on up to five brain levels.
3. **Use:** the hierarchy is used for generation and as a knowledge base.

**Thesis.** The dreaming hierarchy creates *concepts*: groups of words that belong together in meaning, across
documents. These concepts carry knowledge that plain word statistics do not have, so they improve (H1) text
generation and (H2) the retrieval of knowledge, especially when a query uses other words than the text.

**Falsification criteria (fixed in advance).** For H2, a cluster-based method must beat BM25 *and* a control without
clusters (PPMI co-occurrence vectors, raw word counts) on held-out queries, with parameters chosen on a separate
tuning split.

## 2 The system

```mermaid
flowchart LR
    T[text] --> K[tokenizer]
    K --> S[exact statistics<br/>counts, bigrams, trigrams,<br/>co-occurrences, documents]
    K --> L0[level 1: word pair clusters]
    L0 --> D[dreaming: merge similar clusters]
    D --> L2[levels 2-5]
    S --> G[generator<br/>trigram + topic model]
    S --> R[retrieval<br/>BM25, PPMI]
    L2 --> R2[cluster methods<br/>expansion, vectors, routing]
```

The project started with the cluster hierarchy only. During this study the following parts were added
(all in `include/`): exact statistics in `brain.hpp`, a PPMI vector space (`vectorspace.hpp`), a retrieval topic
model (`topicmodel.hpp`), a Witten-Bell n-gram predictor (`nextwordpredictor.hpp`), a generator with explanations
(`generator.hpp`), BM25 retrieval (`retrieval.hpp`), and options for the dreaming (`brainlevel.hpp`, `whai train-corpus --help`).

## 3 Method

**Corpora.**
- *Wikipedia:* a fixed list of 59 English articles (`corpus_titles.txt`, `./tools_fetch_corpus.sh`), 6187 paragraphs,
  545k tokens. Nested subsets of 10, 20 and 40 articles are used for the learning curve.
- *Synthetic concepts* (`tools_gen_concept_corpus.py`): 8 topics x 3 articles, shared function words and sentence
  templates, 10% noise, polysemous words, ground truth.
- *Synthetic retrieval* (`tools_gen_retrieval_corpus.py`): every topic has two synonym sets A and B; one article uses
  A, one B, one both.

**Benchmarks and metrics.**

| benchmark | tool | metric |
|---|---|---|
| next word prediction on held-out paragraphs | `eval_nextword` | perplexity, top-1/top-5 |
| generated text | `eval_generation` | on-topic share, seen trigrams, longest copied span |
| paragraph retrieval: 236 queries (keyword and paraphrase) for 118 sampled paragraphs | `eval_retrieval` | R@1, R@10, MRR, sign test vs. BM25 |
| article retrieval: 177 paraphrase queries | `eval_retrieval` (article mode) | A@1, A@3 |
| cluster quality with ground truth | `eval_clusters` | purity vs. chance, concept F1 |
| retrieval with known concepts | `eval_concept_retrieval` | concept@20 among documents without any query word, oracle upper bound |
| efficiency at equal quality | `eval_efficiency` | build time, index size, query latency, quality |

The retrieval queries were written by a separate agent session that had no access to the code or the methods.
Parameters were chosen on the tuning half of the paragraph queries and evaluated once on the test half.
Raw outputs are in `benchmark/`, and the figures are made by `tools_plot_figures.py`.

## 4 Results

### 4.1 Generation (H1)

The original model predicted the next word from cluster bigrams. The cluster hierarchy merges the successor tables of
many words, and the information "which word follows which" is lost:

| predictor (59 articles, test positions) | perplexity |
|---|---|
| cluster bigram (original, 16 articles, dev) | 663 |
| exact word bigram | 394 |
| trigram (Witten-Bell) | 372 |
| trigram + document topic model | 336 |

![perplexity](docs/figures/generation_perplexity.png)

Generation uses the trigram, a topic model that retrieves the paragraphs most similar to the prompt (with the prompt
as an anchor against topic drift), and sampling. Compared with the original `generate()`, the share of on-topic
content words rises from 39% to 69% at the same local grammar (seen trigrams 76% vs. 75%). Topic and grammar are a
trade-off: more trigram weight gives better grammar and more copying.

![trade-off](docs/figures/generation_tradeoff.png)

H1 holds for the *statistics*, not for the clusters. Details: [docs/vector-generation.md](docs/vector-generation.md).

### 4.2 Dreaming as a knowledge base, round 1: diagnosis

With the original dreaming, no cluster method beats BM25 on paraphrase queries (59 articles, test half: BM25 R@1
0.458, best cluster method 0.458). The reason is visible in the clusters: they are fragments of single paragraphs.
Overlapping word windows of the same text share almost all context words, so they are merged first.

![sources per cluster](docs/figures/sources_per_cluster.png)

Details: [docs/dreaming-retrieval.md](docs/dreaming-retrieval.md).

### 4.3 Round 2: repairing the merge

Five causes were found and turned into options (the defaults keep the original behavior):
1. Level 1 was cleared after every paragraph, so a pair cluster never saw a second document (`--dream-at-end`).
2. 98% of the word pairs that occur in several articles contain a stopword and were never merged.
3. Excluded clusters took the "best X per word" places in the candidate search, so only about 1300 pairs were compared
   per epoch (`--prefilter-candidates`).
4. The literal overlap measure counts every word the same (`--cosine`, idf weighted).
5. The "natural cut-off" stopped every epoch after a few merges (`--no-elbow`).

Three more decisions turned out to matter most on the synthetic concept corpus: a source rule (`--avoid-single-source`
instead of "a merge must add sources", which forced cross-topic merges), a size limit (`--max-signature 20`, without it
everything collapses into 8 giant clusters), and recurring pairs only (`--min-pair-sources 2`). Stricter stopwords
changed nothing.

![synthetic purity](docs/figures/synthetic_purity.png)

The project owner's idea of a **two-stage dreaming** (dream, describe every word by the higher clusters it belongs
to, then dream again with these concept vectors) first looked like the purest variant on noisy input, with an advantage
that grew with the amount of data. Round 4 showed that this came from a side effect: the second stage rebuilt a
faulty candidate index (see [4.6](#46-scaling-to-more-data-epochs-and-transfer)). With a clean index, the two-stage
variant is as good as the one-stage variant (dashed vs. solid lines below). On clean input (recurring pairs) the PPMI
control is slightly better for all 3 corpus seeds.

![learning curve](docs/figures/learning_curve_synthetic.png) ![seeds](docs/figures/synthetic_seeds.png)

On Wikipedia (20 articles), none of the repaired variants improves paragraph retrieval: the best R@1 is 0.575 vs.
0.500 for BM25 (8 queries better, 7 worse), and R@10 does not rise.

![retrieval wikipedia](docs/figures/retrieval_wikipedia.png)

Details: [docs/dreaming-experiment.md](docs/dreaming-experiment.md) (rounds 1-3).

### 4.4 Round 3: is the way of use the problem?

A synthetic retrieval test separates the quality of the concepts from the way they are used. It asks for documents
that contain *none* of the query words, and an oracle with the true topic words gives the upper bound.

![concept retrieval](docs/figures/concept_retrieval_synthetic.png)

- With perfect concepts, query expansion reaches 1.0 (chance 0.048). The way of use works.
- The repaired dreaming reaches 0.94-1.0, the original 0.10-0.39.
- Routing through cluster sources finds the article with the other vocabulary (1.0). Raw word statistics cannot (0.09).
  This is the one capability where clusters beat plain word counts.
- The PPMI control also reaches 1.0.

### 4.5 Memory and speed

The experiments were limited by a 6 GB container. Two changes with identical results (checked by fingerprints of all
clusters) reduced the memory 2.7-fold: level 1 is collected in two passes, so only pairs that pass the source filter
become clusters, and clusters no longer store successor tables that only the old generation needs.

![memory](docs/figures/memory.png)

### 4.6 Scaling to more data, epochs and transfer

**Learning curve on Wikipedia.** Nested subsets of 10, 20, 40 and 59 articles, with all queries of the included
articles. With more data, the cluster query expansion falls below BM25 (59 articles: 7 queries better, 30 worse,
p < 0.001). The vector hybrids stay at the BM25 level. At article level, the best cluster method (0.881) is between
the PPMI hybrid (0.870) and plain routing by word counts (0.910).

![learning curve wikipedia](docs/figures/learning_curve_wikipedia.png)

**A correction found on the way.** Right after collecting, the word -> cluster index that ranks the "best X clusters
per word" contains one entry with weight 1 per *occurrence* of a word pair (336 entries for 23 clusters in a test).
The two-stage dreaming and the source filter happened to rebuild this index. With a clean index
(`--clean-candidate-index`), the earlier two-stage advantage and its growing learning curve disappear (synthetic
purity 0.580 two-stage vs. 0.593 one-stage).

**Epochs and transfer (idea of the project owner).** Every epoch trains on the same data and uses the concepts of the
previous epoch from the start (`--concepts-from`). The epochs are stable and show no drift, but the purity stays flat
(0.733-0.740 over 6 epochs). Concepts of a general brain change the purity of small specialized brains by at most
±0.01, which is close to the ceiling of the synthetic test.

![epochs and transfer](docs/figures/epochs_transfer.png)

Details: [docs/dreaming-experiment.md](docs/dreaming-experiment.md) (round 4).

### 4.7 Efficiency at equal quality

Hypothesis: cluster routing reaches the quality of PPMI vector search at a fraction of the latency and index size.
With separately timed build phases and a PPMI method of comparable cost (one centroid per article), this does not
hold. On Wikipedia (59 articles), routing by raw word counts is better (A@1 0.881) and 6 times faster (0.57 ms) than
cluster routing (0.876, 3.4 ms). On the synthetic vocabulary-mismatch task, where raw word routing fails (0.09),
cluster routing and PPMI centroid routing both reach 1.0 at the same latency (0.48 ms) and index size (0.5 MB).
The efficiency comes from routing at article level, not from the dreaming.

![efficiency](docs/figures/efficiency.png)

Details: [docs/efficiency.md](docs/efficiency.md).

## 5 Discussion

**What was learned.**
- The original dreaming merges *context*, not *meaning*. This was not a matter of stopwords, but of the merge rules
  (sources, candidate search, size, single-document pairs).
- Repaired, the dreaming produces measurable concepts. In controlled settings they are as useful as the best
  distributional statistics, but not better.
- On real Wikipedia text, topic-level concepts do not help where the benchmarks are hard. BM25 already finds the right
  article in 86-100% of the article queries, and the hard part of the paragraph task is telling paragraphs of the same
  article apart.
- Several apparent effects came from implementation details: a candidate index with duplicated entries, a source
  rule that forced cross-topic merges, and memory that was reserved but unused. Controls (PPMI, raw word counts, an
  oracle) and repeated runs with several seeds were necessary to tell real effects from artifacts.

**Threats to validity.**
- Small corpora: 59 articles (545k tokens) at most.
- Few hard queries: 40 paraphrase queries per comparison, so differences of 1-3 queries are noise.
- The queries were written by an LLM agent. It did not know the methods, but it read only parts of the articles, and some
  article queries contain distinctive names.
- The synthetic corpora are simple: the PPMI baseline is perfect on them, so they cannot show an advantage over PPMI.
- One configuration family was explored, so other merge rules may behave differently.

## 6 Conclusion and future work

The thesis is **not confirmed** in its strong form. The dreaming hierarchy can be repaired to produce cross-document
concepts. These concepts are real: they are measurably purer than chance, they find documents without shared words,
and they route queries to articles with another vocabulary. But on every task we measured, the same knowledge is
available from co-occurrence statistics (PPMI) or plain word counts, at the same or lower query cost and a much lower
training cost. On real Wikipedia text
they do not beat BM25. What did help WhAI were exact, transparent statistics: they gave the better generator and the
better retrieval, and both remain fully traceable to their sources.

Directions that follow from the results:
- **A task that needs concepts on real data** and is not solved by word matching. Candidates are multilingual or
  cross-domain retrieval, or much larger corpora where synonyms are frequent.
- **Concepts as a whitebox feature:** navigation and explanation ("which documents belong to this concept, and why").
  Here clusters offer something statistics do not: a named, inspectable group with sources.
- **A merge rule that uses meaning from the start**, e.g. clusters over PPMI word vectors (in the spirit of Brown
  clustering), evaluated against the PPMI baseline itself.
- **Class-based smoothing for rare words:** clusters as word classes in the n-gram model, compared with the PPMI
  neighbor smoothing.
- **A compact memory layout** (32-bit indices, compact content) for corpora of 1000+ articles.

---

## Build and usage

Prerequisites: a C++17 compiler (GCC, Clang or MSVC), [libcurl](https://curl.se/libcurl/), [OpenMP](https://www.openmp.org/).
Build with `make`. Tests: `make tests` (the crawler tests need network access). Evaluation tools:
`make eval_nextword eval_generation eval_retrieval eval_clusters eval_concept_retrieval eval_efficiency`.

```sh
./tools_fetch_corpus.sh                                   # fixed Wikipedia corpus -> corpus/
./whai train-corpus corpus --stats-only                   # statistics only, seconds
./whai train-corpus corpus                                # with the original dreaming
./whai train-corpus corpus --dream-at-end --avoid-single-source --candidates-per-word 30 --no-elbow \
    --cosine --min-score 0.2 --prefilter-candidates --stopword-df 0.2 --strip-content-stopwords \
    --max-signature 20 --min-pair-sources 2 --no-cluster-successors   # repaired dreaming ("A4m2")
./whai generate "Isaac Newton" --seed 3 --length 40 --explain
./whai brain-stats brainfile
./whai crawl 15                                           # crawler (English Wikipedia)
python3 tools_plot_figures.py                             # figures in docs/figures/
```

## Contributing

WhAI is an open-source experiment. If you are interested in "Low-Level AI", performance optimization or statistical
linguistics, your help is welcome!

---

*Disclaimer: WhAI is a research project and reflects the subjective opinions and experimental goals of its creator.*
