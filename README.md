# WhAI (Whitebox AI) 🧠

> **Because you shouldn't need a datacenter to understand how your AI thinks.**

WhAI is an experimental language engine in pure C++. It describes language with transparent statistics and a
hierarchy of word clusters that is built in a "dreaming" phase. Every generated word and every search result can be
traced back to its sources.

This README is also a research report. It asks one question: **does dreaming create knowledge that plain statistics do
not have?** All numbers can be reproduced with the tools in this repository.

**Contents:** [Results at a glance](#results-at-a-glance) · [1 Idea and thesis](#1-idea-and-thesis) ·
[2 What was built](#2-what-was-built) · [3 How it was tested](#3-how-it-was-tested) · [4 Experiments](#4-experiments) ·
[5 Correlation and causation](#5-correlation-and-causation) · [6 Discussion](#6-discussion) ·
[7 Conclusion and next steps](#7-conclusion-and-next-steps) · [Build and usage](#build-and-usage)

---

## Results at a glance

| claim | verdict | key evidence | section |
|---|---|---|---|
| Statistics can generate better text than the original cluster model | **confirmed** | perplexity 663 -> 342, on-topic words 39% -> 69% | [4.1](#41-generation) |
| Dreaming builds concepts across documents | **confirmed after repair** | sources per cluster 1.0 -> 4.8-18; synthetic purity 0.31 -> 0.74 (chance 0.26) | [4.2](#42-diagnosis-the-original-clusters-are-paragraph-fragments)-[4.4](#44-concept-quality-on-synthetic-data) |
| Concepts find documents that share no word with the query | **confirmed (synthetic)** | concept@20 0.94-1.0 (chance 0.05); routing through clusters 1.0 vs. raw words 0.09 | [4.5](#45-are-concepts-usable-the-oracle-test) |
| ...better than plain statistics (PPMI) | **not confirmed** | PPMI reaches 1.0 as well | [4.5](#45-are-concepts-usable-the-oracle-test) |
| Concepts improve retrieval on real text (Wikipedia, 10-59 articles) | **not confirmed** | no cluster method beats BM25 or the controls; cluster expansion 7 better / 30 worse | [4.6](#46-real-text-wikipedia-learning-curve) |
| Higher brain levels hold more abstract concepts | **not confirmed** | levels grow (signature x6) at constant purity, abstraction share at chance | [4.7](#47-do-higher-levels-abstract) |
| Clusters are more efficient at equal quality | **not confirmed** | raw word routing is better (A@1 0.881) and 6x faster than cluster routing | [4.8](#48-efficiency) |
| Concepts make results easier to understand | **not confirmed** | judges' accuracy: words 0.642, PPMI 0.675, clusters 0.633 | [4.9](#49-explanations) |
| Two-stage dreaming, epochs, transfer from a general brain | **stable, no gain** | the early two-stage advantage was a side effect of an index bug | [4.4](#44-concept-quality-on-synthetic-data) |

The short version: dreaming can be repaired to produce real concepts. They carry the same knowledge as co-occurrence
statistics, but not more. Concepts of either kind only help when the evidence per concept is dense
([section 5](#5-correlation-and-causation)).

---

## 1 Idea and thesis

The starting point was this: every existing word is a dimension, and every word is described by all others ("how much
*fruit* is in *apple*", "how much *it* is in *we*"). A dense matrix of that kind would exceed any hardware. So similar
contexts are merged into **clusters** to compress it, and **dreaming** merges them again and again. Each pass is meant
to push the remaining, more abstract concepts to a higher level, until the top levels hold only the most abstract ones.

From this follow testable claims: the clusters are concepts across documents (T1); they help to find knowledge,
especially when the query uses other words (T2); higher levels are more abstract (T3); and they are efficient (T4) and
explainable (T5). A claim counts as confirmed only if a cluster method beats BM25 **and** a control without clusters on
held-out queries.

Note: the first part of the idea, every word a dimension, exists in this repository as the **PPMI vector space**
(`include/vectorspace.hpp`). Dimension = word, value = positive pointwise mutual information, stored sparsely. For 59
Wikipedia articles it needs about 23 MB, and it serves as the main control.

## 2 What was built

| part | file |
|---|---|
| exact statistics (counts, bi-/trigrams, co-occurrences, documents) | `include/brain.hpp` |
| PPMI word space ("every word a dimension") | `include/vectorspace.hpp` |
| retrieval topic model and Witten-Bell n-gram generator with explanations | `include/topicmodel.hpp`, `nextwordpredictor.hpp`, `generator.hpp` |
| BM25 retrieval | `include/retrieval.hpp` |
| dreaming options (all off by default, the original behavior is kept) | `include/brainlevel.hpp`, `whai train-corpus` |
| evaluation tools | `src/eval_*.cpp`, `tools_*.py` |

## 3 How it was tested

- **Corpora:**
  - a fixed list of 59 English Wikipedia articles (6187 paragraphs, 545k tokens), plus nested subsets of 10/20/40
  - four synthetic corpora with known ground truth: topics; synonym sets; a two-level topic hierarchy; small "specialized" corpora
- **Queries:** written by separate agent sessions without access to the code:
  - 236 paragraph queries (keyword and paraphrase)
  - 177 article queries
- **Splits and parameters:** a tuning and a test half for the parameters, and confirmatory runs with fixed parameters.
- **Controls in every comparison:** BM25, PPMI, raw word counts and, where possible, an oracle with the true concepts.
- **Statistics:** sign tests on paired per-query results, 3 seeds for the synthetic data. Raw outputs are in
  `benchmark/`, and the figures are made by `tools_plot_figures.py`.

---

## 4 Experiments

### 4.1 Generation

The original model predicted the next word from cluster bigrams, but clusters merge the successor tables of many words.
Exact statistics do better:

| predictor (held-out Wikipedia paragraphs) | perplexity |
|---|---|
| cluster bigram (original) | 663 |
| exact word bigram | 394 |
| trigram (Witten-Bell) | 372 |
| trigram + retrieval topic model (generator default: 342) | 336 |

![perplexity](docs/figures/generation_perplexity.png) ![trade-off](docs/figures/generation_tradeoff.png)

The topic model retrieves the paragraphs most similar to the prompt, with the prompt as an anchor against drift. Compared
with the original `generate()`, on-topic words rise from 39% to 69% at the same local grammar (seen trigrams 76% vs.
75%). More trigram weight gives better grammar but more copying; the default is a compromise. Details:
[docs/vector-generation.md](docs/vector-generation.md).

### 4.2 Diagnosis: the original clusters are paragraph fragments

With the original dreaming, no cluster method beats BM25 on paraphrase queries (test half: BM25 R@1 0.458, best cluster
method 0.458). The clusters explain why: on all levels they come from 1.0-1.5 sources. Example (level 4): signature
`An aerial vehicle can fly gaining support It`, 1 source. Overlapping word windows of the same text share almost all
context words, so they are merged first. The hierarchy rebuilds paragraphs instead of abstracting.

![sources](docs/figures/sources_per_cluster.png)

Details: [docs/dreaming-retrieval.md](docs/dreaming-retrieval.md).

### 4.3 Six causes in the merge procedure

| cause | effect | fix (option) |
|---|---|---|
| level 1 was cleared after every paragraph | a pair cluster never saw a second document | `--dream-at-end` |
| clusters with a stopword in the signature are never merged | 98% of the pairs seen in several articles excluded | `--min-pair-sources 2` keeps only recurring pairs |
| excluded clusters occupied the "best X per word" places | ~1300 compared pairs per epoch for 32600 clusters | `--prefilter-candidates` |
| literal overlap similarity, every word counts the same | cross-document pairs score 0.17 (minimum 0.15) | `--cosine` (idf weighted) |
| "natural cut-off" stopped each epoch after a few merges | e.g. 13 of 107 candidates | `--no-elbow` |
| **candidate index with one weight-1 entry per pair occurrence** | 336 entries for 23 clusters; arbitrary candidates | `--clean-candidate-index` |

Three decisions matter most for concept quality: a source rule (`--avoid-single-source`; the first rule "a merge must
add sources" forced cross-topic merges), a size limit (`--max-signature 20`; without it the vector similarities collapse
into 8 giant clusters), and recurring pairs only. Stricter stopwords changed nothing. Along the way: dreaming was not
deterministic (fixed), the memory was reduced 2-4x with identical results (two-pass collection, no successor tables,
a vector capacity bug), and `Brain::load` shifted all word indices by one (fixed).

![memory](docs/figures/memory.png)

### 4.4 Concept quality on synthetic data

On a corpus with 8 known topics (3 articles each), cluster purity (share of the majority topic among the signature
words) against chance:

![synthetic purity](docs/figures/synthetic_purity.png)

| variant (3 seeds) | purity | chance |
|---|---|---|
| first cross-document attempt (V11) | 0.31 | 0.22 |
| repaired, clean index (A4) | 0.59 | 0.26 |
| + recurring pairs only (A4m2) | **0.74** | 0.26 |
| + two-stage dreaming (AT4m2) | 0.74 | 0.26 |
| PPMI similarity instead of content (AP4m2) | 0.76 | 0.26 |

**The two-stage idea** (dream, describe every word by the higher clusters it belongs to, dream again with these concept
vectors) first looked like the purest variant, with an advantage that grew with the amount of data. The reason was a
side effect: the second stage rebuilt the faulty candidate index. With a clean index both lines coincide:

![learning curve synthetic](docs/figures/learning_curve_synthetic.png)

**Epochs and transfer.** Epochs on the same data (the concepts of epoch k-1 decide the similarity in epoch k,
`--concepts-from`) are stable over 6 epochs and show no drift, but no gain either (purity 0.733-0.740). Concepts of a
general brain change small specialized brains by at most ±0.01.

![epochs and transfer](docs/figures/epochs_transfer.png)

Details: [docs/dreaming-experiment.md](docs/dreaming-experiment.md), rounds 2 and 4.

### 4.5 Are concepts usable? The oracle test

Synthetic corpus with two synonym sets per topic: one article uses set A, one set B, one both. The queries use A words,
and the measure counts the share of topic paragraphs among the 20 best paragraphs **that contain no query word**
(concept@20). A word search cannot rank them, and an oracle that knows the true topic words gives the upper bound.

![concept retrieval](docs/figures/concept_retrieval_synthetic.png)

| method | original dreaming | repaired (A4m2) |
|---|---|---|
| BM25 (= chance) | 0.047 | 0.047 |
| oracle expansion | 1.000 | 1.000 |
| cluster vectors | 0.372 | 0.997 |
| cluster expansion (30 neighbors) | 0.292 | 0.937 |
| routing through cluster sources | 0.103 | **1.000** |
| control: routing by raw words | 0.088 | 0.088 |
| control: PPMI | 1.000 | 1.000 |

The way of use works (the oracle reaches 1.0), and the repaired clusters reach oracle level. Routing through cluster
sources does what raw word counts cannot: a cluster that merged A and B words knows the sources of both vocabularies.
PPMI does the same.

### 4.6 Real text: Wikipedia learning curve

Nested subsets of 10, 20, 40 and 59 articles, with all queries of the included articles (20 to 118 paraphrase queries,
30 to 177 article queries):

![learning curve wikipedia](docs/figures/learning_curve_wikipedia.png)

| 59 articles | paragraph R@1 (paraphrase) | article A@1 |
|---|---|---|
| BM25 | 0.500 | 0.859 |
| PPMI expansion / vector hybrid | 0.483 / 0.500 | 0.859 / 0.870 |
| routing by raw word counts | 0.483 | **0.910** |
| cluster expansion (original / A4m2 / AT4m2) | 0.466 / 0.466 / 0.449 | 0.847 / 0.831 / 0.831 |
| cluster vector hybrid (original / A4m2 / AT4m2) | 0.508 / 0.500 / 0.500 | 0.881 / 0.876 / 0.864 |

With more data, cluster expansion falls below BM25 (A4m2: 7 queries better, 30 worse, p < 0.001). The vector hybrids
stay at the BM25 level. No cluster method beats its control at any size. Details: [docs/dreaming-experiment.md](docs/dreaming-experiment.md), round 4.

### 4.7 Do higher levels abstract?

Corpus with two super topics (science, everyday) of 4 topics each. The **abstraction share** counts, among the words of
a cluster outside its main topic, the share that comes from a *sibling* topic. If higher levels abstract, it must rise
above chance.

- With the usual dreaming no hierarchy forms. Merging within a level repeats until nothing changes, so the repaired
  dreaming puts almost everything on level 2.
- With one merge epoch per level (`--one-epoch-per-level`) a hierarchy forms: from L2 to L5 the signatures grow from 3
  to 17.5 words and the sources from 4.4 to 9.6, while the topic purity stays at 0.83 (chance 0.56 -> 0.29).
- The abstraction share stays at chance on every level (0.33-0.50 vs. 0.37-0.55).

![hierarchy](docs/figures/hierarchy.png)

Higher levels are **broader concepts of the same topic, not more abstract ones**. A pitfall on the way: with the usual
stopword threshold, the super-topic words were removed as stopwords, which would have biased the test against
abstraction. Details: [docs/hierarchy.md](docs/hierarchy.md).

### 4.8 Efficiency

Build phases timed separately, plus two fair controls: PPMI routing over one centroid per article, and routing by raw
word counts.

![efficiency](docs/figures/efficiency.png)

- **Wikipedia (59 articles):** routing by raw word counts is the best method (A@1 0.881, 0.57 ms, no build). Cluster
  routing (original dreaming) reaches 0.876 at 3.4 ms, plus 54 min of dreaming.
- **Vocabulary mismatch (synthetic):** cluster routing and PPMI routing both reach 1.0 at 0.48 ms and 0.5 MB.
- The large latency gap seen earlier (ms vs. hundreds of ms) separates article routing from paragraph vector search,
  not clusters from statistics.

Details: [docs/efficiency.md](docs/efficiency.md).

### 4.9 Explanations

Setup:
- **Cases:** 60 paraphrase queries, each with the right paragraph and a hard negative.
- **Three explanations per case:** shared words; + PPMI word pairs; + the strongest cluster concept (main words, number
  of articles, linking words).
- **Judges:** three blinded agent sessions in a Latin square. They saw only the query and the explanation, and decided
  relevant yes/no.

| explanation | accuracy | usefulness (1-5) |
|---|---|---|
| shared words | 0.642 | 2.34 |
| + PPMI word pairs | **0.675** | **2.71** |
| + cluster concept | 0.633 | 2.37 |

![explanations](docs/figures/explanations.png)

No difference is significant (cluster vs. words: 17 vs. 18 cases where only one was right). Many Wikipedia concepts are
unspecific, e.g. `{few, only, may, after, power, weeks, take, minutes}`. Details: [docs/explanations.md](docs/explanations.md).

---

## 5 Correlation and causation

The results look contradictory: concepts work perfectly on synthetic data and not at all on Wikipedia. Three analyses
explain this.

**1. Word overlap decides BM25, and no semantic method fills the gap on Wikipedia.** For every paraphrase query, the
number of content words shared with its target paragraph (`tools_analyze_overlap.py`, 59 articles):

| shared content words | queries | BM25 | PPMI expansion | cluster expansion | cluster vectors | PPMI vectors |
|---|---|---|---|---|---|---|
| 0 | 7 | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| 1 | 19 | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| 2 | 18 | 0.056 | 0.111 | 0.056 | 0.056 | 0.056 |
| 3+ | 74 | 0.784 | 0.743 | 0.730 | 0.784 | 0.784 |

BM25 success correlates strongly with the overlap (r = 0.74). The gain of the concept methods correlates only weakly
with low overlap (r = -0.04 to -0.13). With at most one shared word, no method succeeds (0 of 26 queries).

**2. The same methods solve zero overlap when the evidence per concept is dense.** In the synthetic test the overlap is
zero by construction, and the methods reach 1.0. This is the intervention: there every concept occurs in about 90
paragraphs with recurring words. In the Wikipedia corpus a concept occurs in one or a few articles.

**3. More data of other topics does not add evidence for the same concept.** The learning curve adds articles on new
topics, and no concept method improves (4.6). This is consistent with density per concept as the deciding factor, and
not with corpus size as such.

**Not causal, but correlated:** cluster purity and retrieval success. On synthetic data, purer variants find more (A4
0.59 purity -> cluster vectors 0.84; A4m2 0.69 -> 0.997). The fix of the candidate index changed purity and two-stage
advantage together, so purity differences across code versions must not be read as effects of the method. This is why
every comparison in this report uses the same code version for all variants.

**Conclusion of this section:** whether concepts help depends on the density of evidence per concept. Whether they
come from clusters or from PPMI does not matter. This is a hypothesis for a corpus with many documents per topic, e.g. a
legal or medical collection, where the same matter is described in changing words.

## 6 Discussion

**What holds.** Dreaming, repaired, produces real cross-document concepts. They are purer than chance, they are stable
over epochs, and they route queries across vocabularies. **What does not hold.** They carry no knowledge beyond
co-occurrence statistics, they do not abstract across topics, they are not more efficient, and as explanations they
are not more helpful. The things that improved WhAI in this study are exact statistics, which stay fully traceable.

**Threats to validity.**
- Small corpus (59 articles), so differences of 1-3 queries are noise.
- The queries and the judges are agent sessions without access to the methods. They read only parts of the articles,
  and they worked fast.
- The synthetic corpora are simple, and PPMI solves them perfectly, so they cannot show an advantage over PPMI.
- Some apparent effects in this study were artifacts of implementation details, found only through controls and repeated
  measurements:
  - an index bug,
  - a source rule that forced cross-topic merges,
  - unused reserved memory,
  - stopwords that removed the super-topic signal.

## 7 Conclusion and next steps

The thesis is **not confirmed** in its strong form. The clusters are a working compression of the "every word is a
dimension" idea. Stored sparsely, that idea needs no compression at this scale, and it is at least as good.

Next steps that follow from the data:
1. **A dense domain corpus**, the decisive test of section 5. For example, many documents on the same legal or medical
   topics in changing words, with queries in everyday language. There concepts should help. If clusters then still
   equal PPMI, the dreaming has no USP as a knowledge base.
2. **An MCP knowledge server** on the components that work (BM25, PPMI, article routing, exact provenance).
3. **A merge rule that rewards shared rare context**, if abstraction across topics is the goal (see [docs/hierarchy.md](docs/hierarchy.md)).

---

## Build and usage

Prerequisites: a C++17 compiler (GCC, Clang or MSVC), [libcurl](https://curl.se/libcurl/), [OpenMP](https://www.openmp.org/).
Build with `make`. Tests: `make tests` (the crawler tests need network access).
Evaluation tools: `make eval_nextword eval_generation eval_retrieval eval_clusters eval_concept_retrieval eval_efficiency eval_explain`.

```sh
./tools_fetch_corpus.sh                                   # fixed Wikipedia corpus -> corpus/
./whai train-corpus corpus --stats-only                   # statistics only, seconds
./whai train-corpus corpus                                # with the original dreaming
./whai train-corpus corpus --dream-at-end --avoid-single-source --candidates-per-word 30 --no-elbow \
    --cosine --min-score 0.2 --prefilter-candidates --stopword-df 0.2 --strip-content-stopwords \
    --max-signature 20 --min-pair-sources 2 --no-cluster-successors --clean-candidate-index   # repaired ("A4m2")
./whai generate "Isaac Newton" --seed 3 --length 40 --explain
./whai brain-stats brainfile
./whai crawl 15                                           # crawler (English Wikipedia)
python3 tools_plot_figures.py                             # figures in docs/figures/
```

Detailed documents: [vector-generation](docs/vector-generation.md) · [dreaming-retrieval](docs/dreaming-retrieval.md) ·
[dreaming-experiment](docs/dreaming-experiment.md) · [hierarchy](docs/hierarchy.md) · [efficiency](docs/efficiency.md) ·
[explanations](docs/explanations.md)

## Contributing

WhAI is an open-source experiment. If you are interested in low-level AI, performance optimization or statistical
linguistics, your help is welcome!

---

*Disclaimer: WhAI is a research project and reflects the subjective opinions and experimental goals of its creator.*
