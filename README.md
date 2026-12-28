# WhAI (Whitebox AI) 🧠

> **Because you shouldn't need a datacenter to understand how your AI thinks.**

WhAI is an experimental language engine in pure C++, designed as a **vector database for words and concepts**. Text
first lands in a short-term memory of word-pair clusters. A "dreaming" phase then merges similar clusters into
concepts and moves them into a hierarchy of brain levels. Every word gets a vector over these concepts, and the cosine
of two vectors says how similar two words or concepts are. Every result can be traced back to its sources.

This README is also a research report. It asks one question: **does dreaming create knowledge that plain statistics do
not have?** All numbers can be reproduced with the tools in this repository.

**Contents:** [Results at a glance](#results-at-a-glance) · [1 How WhAI works](#1-how-whai-works) ·
[2 Idea and thesis](#2-idea-and-thesis) · [3 What was built](#3-what-was-built) · [4 How it was tested](#4-how-it-was-tested) ·
[5 Experiments](#5-experiments) · [6 Correlation and causation](#6-correlation-and-causation) · [7 Discussion](#7-discussion) ·
[8 Conclusion and next steps](#8-conclusion-and-next-steps) · [Build and usage](#build-and-usage)

---

## Results at a glance

| claim | verdict | key evidence | section |
|---|---|---|---|
| Statistics can generate better text than the original cluster model | **confirmed** | perplexity 663 -> 342, on-topic words 39% -> 69% | [5.1](#51-generation) |
| Dreaming builds concepts across documents | **confirmed after repair** | sources per cluster 1.0 -> 4.8-18; synthetic purity 0.31 -> 0.74 (chance 0.26) | [5.2](#52-diagnosis-the-original-clusters-are-paragraph-fragments)-[5.4](#54-concept-quality-on-synthetic-data) |
| Concepts find documents that share no word with the query | **confirmed (synthetic)** | concept@20 0.94-1.0 (chance 0.05); routing through clusters 1.0 vs. raw words 0.09 | [5.5](#55-are-concepts-usable-the-oracle-test) |
| ...better than plain statistics (PPMI) | **not confirmed** | PPMI reaches 1.0 as well | [5.5](#55-are-concepts-usable-the-oracle-test) |
| Concepts improve retrieval on real text (Wikipedia, 10-59 articles) | **not confirmed** | no cluster method beats BM25 or the controls; cluster expansion 7 better / 30 worse | [5.6](#56-real-text-wikipedia-learning-curve) |
| Higher brain levels hold more abstract concepts | **not confirmed** | levels grow (signature x6) at constant purity, abstraction share at chance | [5.7](#57-do-higher-levels-abstract) |
| Clusters are more efficient at equal quality | **not confirmed** | raw word routing is better (A@1 0.881) and 6x faster than cluster routing | [5.8](#58-efficiency) |
| Concepts make results easier to understand | **not confirmed** | judges' accuracy: words 0.642, PPMI 0.675, clusters 0.633 | [5.9](#59-explanations) |
| The original algorithm (commit 941db8a) was better than the repaired one | **not confirmed** | re-tested with all tests: same verdicts; one weak hint in the hierarchy test (2-4 clusters) | [5.10](#510-the-original-algorithm-re-tested) |
| Clusters separate the senses of ambiguous words better than PPMI | **not confirmed** | 28 Wikipedia words: cluster vectors 0.79-0.84, PPMI 0.82, paragraph control 0.89; "which Apple?" works with every method (89-91%) | [5.11](#511-ambiguous-words-which-apple) |
| Concepts help in a dense domain (symptoms in everyday language -> disease, 100 diseases) | **not confirmed** | exploratory @10 gain of cluster expansion (0.896 vs. 0.865) failed the pre-registered test on 300 new queries (0.797-0.813 vs. 0.797, p ≥ 0.27) | [5.12](#512-the-dense-domain-test-symptoms---disease) |
| Diagnosis: why routing through the repaired clusters falls behind BM25 | **the gate, through broad clusters** | the whole A@1 gap (-8 texts) comes from the R=3 gate (-16) and inside the routed sources routing gains (+8); the gate is fed by clusters merged across ~17 articles (vote entropy 0.977); not case folding; damping syntactic tokens has no effect | [diagnosis](docs/diagnosis.md) · [contrast](docs/contrast.md) |
| Opposite statements ("has fever" / "has no fever") separate by statistics alone over epochs | **only where the data contain it** | synthetic with a claim -> consequence link: residual split 0.98, student 1.00 also for never-negated symptoms, null corpus 0.5; real medical text: frequency-matched 0.47-0.56, the same on shuffled text | [contrast](docs/contrast.md) |
| Real corpora with strong statement → consequence links (Q&A, case reports) carry polarity | **no: the data lack it** | polarity coupling measured before training: DiD −0.012 to +0.0003; the synthetic dose-response needs ≥ +0.005 for a signal, ≥ +0.016 for unseen heads; MedQuAD is order-coupled (0.41 bits, templates) but not polarity-coupled; matched AUC equal to the shuffled null in all three corpora; routing is independent of this and ties BM25 (A@1 0.86-0.96 on specific queries) | [coupling](docs/coupling.md) |
| An adaptive routing gate is as accurate as BM25 at lower cost (pre-registered, MCP server `whai_mcp`) | **partly** | non-inferior on Q&A and titles (A@1 0.856 vs. 0.850, 0.967 vs. 0.967) with 2-19% of the paragraphs scored; not shown on everyday descriptions (0.287 vs. 0.290, 7 / 8, p = 0.30); beats the fixed gate there (40 / 14); default stays plain BM25 | [mcp-server](docs/mcp-server.md) |
| Two-stage dreaming, epochs, transfer from a general brain | **stable, no gain** | the early two-stage advantage was a side effect of an index bug | [5.4](#54-concept-quality-on-synthetic-data) |

The short version: dreaming can be repaired to produce real concepts. They carry the same knowledge as co-occurrence
statistics, but not more. Concepts of either kind only help when the evidence per concept is dense
([section 6](#6-correlation-and-causation)).

---

## 1 How WhAI works

### 1.1 A vector database for words and concepts

WhAI was designed as a **vector database**. Every word gets a vector, and the cosine of two vectors says how similar
two words or two concepts are. The idea behind it: every existing word is a dimension, and every word is described by
all the others ("how much *fruit* is in *apple*", "how much *it* is in *we*"). Written out as a dense matrix, this is
too large even for a small corpus. The 59 Wikipedia articles of this study have 42,127 different words, so the matrix
would have 1.8 billion cells (7 GB as floats).

WhAI compresses it with **clusters**. A cluster is a group of words that appear in the same context, and every cluster
is one dimension of the vector space. The vector of a word has one value per cluster: how strongly the word belongs to
that cluster (`BrainLevel::createVectorForWord`, value = frequency × share of the word in the cluster content). Two
words that occur in the same clusters get similar vectors and a high cosine. The same works for a cluster against a
word, or for one cluster against another.

The name stands for *whitebox*. A cluster is no opaque number vector: its words, their frequencies, its documents and
the word sequences it has seen can all be inspected. Every similarity can be traced back to the text it came from.

### 1.2 What a cluster contains

| part | meaning | example (from the apple example below) |
|---|---|---|
| signature | the words that define the cluster; on level 0 a word pair, after merging the union of both signatures | `Bees visit blossom every` |
| content | every word seen around the signature, with frequency and share | `tree 27, fruit 27, blossom 27, apple 10.7, ...` |
| successors | which word followed which (used by the original text generator) | `blossom -> of` |
| sources | the documents the cluster comes from, with counts | `fruit_0, fruit_1, fruit_2` |

### 1.3 Level 0 is the short-term memory

WhAI reads text paragraph by paragraph. Inside a sliding **attention window** of 14 words, every pair of words becomes a
cluster on **level 0**, and all words of the window become its content. A pair that was already seen is reused, so its
counts grow. Level 0 is the raw short-term memory: it holds everything that was just read, without any judgment of what
matters.

The first paragraph of the apple example (5 sentences, 55 tokens) already gives 247 level 0 clusters.
(The levels are numbered 0-4 as in the code. The evaluation tools and the tables in section 5 print them as L1-L5,
so L1 there is level 0 here.)

![short-term memory and dreaming](docs/figures/brain_short_term.png)

### 1.4 Dreaming consolidates

In the human brain, memories are consolidated in sleep: what was experienced during the day is replayed, connected to
what is already known, and moved into long-term memory, while most details are forgotten. Dreaming in WhAI follows this
picture (`Brain::dream`, `BrainLevel::dream`). After every paragraph:

1. **Stopwords** are found anew for every dreaming pass, by a frequency elbow over the clusters that are in memory
   right now: the words that occur in far more of them than the rest. Clusters with a stopword in their signature do
   not take part. This is intended: stopwords depend on the context. In a paragraph about apples, *apple* adds nothing
   that distinguishes one part of the paragraph from another, so there it is a stopword, together with `the`, `.` and
   `a`. In the first fruit paragraph of the example below the stopwords are `. apple a the autumn The harvests crisp
   for market tree`, in a technology paragraph *apple* is one again. The word still stays in the content of every
   cluster, so it keeps its vector.
2. **Candidates:** for every word, the clusters that contain it most strongly are compared in pairs. The similarity is
   the share of shared content words, weighted by how similar their shares are and by the size ratio of the two
   clusters (`Cluster::compare`).
3. **Merging:** the most similar pairs become a new cluster. Its signature is the union of both signatures, and content,
   successors and sources are added up. Merging stops at a "natural cut-off", a clear drop in the sorted similarity
   scores.
4. **Epochs:** steps 2 and 3 repeat on the result until nothing changes.
5. **Moving up:** everything that was merged moves up one level, into **long-term memory**. If a cluster with the same
   signature already exists there, the new knowledge is added to it. Level 0 is then emptied: what was not consolidated
   is forgotten.
6. **Every higher level dreams the same way** and passes its merged clusters up. The top level (level 4) dreams into
   itself.

The expected result: what recurs in many texts is merged again and again and rises. The higher a level, the more
general its concepts. Whether this holds is the subject of the experiments in section 5.

### 1.5 Example: "apple" as fruit and as company

A small corpus makes this visible (`tools_gen_apple_corpus.py`): three documents about apples as fruit (orchard, pie,
juice, tree) and three about Apple products (iphone, laptop, software, keynote), with 8 paragraphs each. Both senses
use the word *apple* and the same function words. `demo_brainlevels` trains it and records every step
(raw output: `benchmark/apple/`).

**The brain levels after all 48 paragraphs.** On the left the original dreaming, on the right the repaired variant from
this study (section 5.3, dreaming once over all documents instead of after every paragraph). Color = sense of the
signature words:

![brain levels for the apple corpus](docs/figures/brain_levels_apple.png)

- The **original** dreaming fills all four long-term levels with 13 clusters. Low levels hold small clusters of one
  document (`Developers write phone engineer`, 5 words, 1 document). The top level holds large clusters that
  merged several documents: a fruit concept with 63 words from all three fruit documents, and two mixed clusters.
  The two senses are mostly separated already on levels 1-3: 9 of 10 clusters there belong to one sense.
- The **repaired** dreaming gives 10 small, clean concepts on level 1. Every one comes from 2-3 documents and belongs to
  one sense: `needs butter flour`, `Cider pressed harvest` (fruit) and `Microsoft Google build computers`,
  `shows better camera` (technology).

**What the vectors say.** Cosine of the word vectors (one dimension per cluster of all levels):

![cosine of the word vectors](docs/figures/apple_cosine.png)

| | apple ~ fruit words (pie, juice, tree) | apple ~ technology words (iphone, software, laptop) | fruit ~ technology words |
|---|---|---|---|
| original | 0.96 | 0.27-0.28 | 0.00-0.01 |
| repaired | 0.01-0.29 | 0.32-0.58 | 0.00 |

- Both variants separate the two worlds: a fruit word and a technology word have a cosine of about 0.
- In the **original**, *apple* is almost a pure fruit word. The large fruit cluster on the top level adds up its
  content every time a fruit paragraph is consolidated, and *apple* reaches a weight of 3968 there, against 31 in the
  strongest pure technology cluster. The words of one sense become nearly identical (pie ~ juice 1.00), because one large cluster
  dominates their vectors.
- In the **repaired** variant, *apple* has weight in concepts of both senses: up to 10.7 in fruit concepts (`Bees visit
  blossom`), up to 25.5 in technology concepts (`shows better camera`). The two senses of *apple* are visible as two
  groups of dimensions. The price: related words of the same sense often sit in different small concepts, so their
  cosine is low (pie ~ juice 0.08).

In this example the clusters do what they were designed for: the two meanings of *apple* form different concepts, and
the cosine tells them apart. The experiments below test whether this also works on real text, and whether it gives
more than plain co-occurrence statistics.

### 1.6 What the vectors are used for

- **Similarity:** cosine of two word vectors, or of a word and a cluster.
- **Search:** expand a query with the words of its strongest concepts, compare paragraphs by their concept vectors, or
  route a query to the documents of its concepts (`sources`).
- **Explanation:** every answer can name the concept behind it, with its words and documents.
- **Text generation:** the original generator combined the successors of all active clusters (`Brain::generate`).

Alongside the clusters, this study added exact statistics (word counts, n-grams, co-occurrences, a PPMI word space and
BM25). They serve as controls and as the base of the new text generator.

### 1.7 A real brain in numbers

The original algorithm trained on the 59 Wikipedia articles of this study (6187 paragraphs, 545k tokens, 42,127
different words; 1:39 h with 2 threads, 0.46 GB):

| level | role | clusters | signature words (mean) | content words (mean) | sources per cluster | from >= 2 articles |
|---|---|---|---|---|---|---|
| 0 | short-term memory, emptied after every paragraph | 0 | | | | |
| 1 | consolidated once | 6,755 | 9.8 | 20.8 | 1.00 | 0.0% |
| 2 | consolidated twice | 14,445 | 13.2 | 26.3 | 1.17 | 17% |
| 3 | | 7,429 | 17.4 | 32.5 | 1.24 | 22% |
| 4 | top level, dreams into itself | 1,566 | 25.7 | 43.6 | 1.46 | 38% |

These 30,195 clusters are the dimensions of the word vectors. Signatures grow with every level, as the design
intends. The share of clusters that combine several articles grows too, but it stays low: most knowledge is
consolidated within the paragraph it came from. Section 5.2 shows why, and section 5.3 how this was changed.

---

## 2 Idea and thesis

The thesis behind the design of section 1: dreaming, pass after pass, pushes the remaining, more abstract concepts to
a higher level, until the top levels hold only the most abstract ones.

From this follow testable claims: the clusters are concepts across documents (T1); they help to find knowledge,
especially when the query uses other words (T2); higher levels are more abstract (T3); and they are efficient (T4) and
explainable (T5). A claim counts as confirmed only if a cluster method beats BM25 **and** a control without clusters on
held-out queries.

Note: the first part of the idea, every word a dimension, exists in this repository as the **PPMI vector space**
(`include/vectorspace.hpp`). Dimension = word, value = positive pointwise mutual information, stored sparsely. For 59
Wikipedia articles it needs about 23 MB instead of 7 GB as a dense matrix, and it serves as the main control.

## 3 What was built

| part | file |
|---|---|
| exact statistics (counts, bi-/trigrams, co-occurrences, documents) | `include/brain.hpp` |
| PPMI word space ("every word a dimension") | `include/vectorspace.hpp` |
| retrieval topic model and Witten-Bell n-gram generator with explanations | `include/topicmodel.hpp`, `nextwordpredictor.hpp`, `generator.hpp` |
| BM25 retrieval | `include/retrieval.hpp` |
| dreaming options (all off by default, the original behavior is kept) | `include/brainlevel.hpp`, `whai train-corpus` |
| check that the default is the original algorithm of commit 941db8a | `tools_original_check.sh`, `tools_original_dump.cpp` |
| the apple example of section 1 | `tools_gen_apple_corpus.py`, `src/demo_brainlevels.cpp`, `tools_plot_brainlevels.py` |
| ambiguous words, unseen apple texts | `src/eval_senses.cpp`, `tools_analyze_apple_texts.py` |
| crawler: site profiles (content root, excluded parts, stop headings, link rules), a robust HTML parser, bot check detection | `include/siteprofile.hpp`, `include/htmltree.hpp`, `whai crawl-list`, `whai extract` |
| search with provenance (sources and original passages with URL) | `src/whai_search.cpp` |
| medical test (100 diseases, 2 sources each) | `medical_conditions.txt`, `tools_build_medical_list.py`, `tools_analyze_medical.py`, `tools_confirm_medical.py` |
| evaluation tools | `src/eval_*.cpp`, `tools_*.py` |

## 4 How it was tested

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

## 5 Experiments

### 5.1 Generation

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

### 5.2 Diagnosis: the original clusters are paragraph fragments

With the original dreaming, no cluster method beats BM25 on paraphrase queries (test half: BM25 R@1 0.458, best cluster
method 0.458). The clusters explain why: on all levels they come from 1.0-1.5 sources. Example (level 4): signature
`An aerial vehicle can fly gaining support It`, 1 source. Overlapping word windows of the same text share almost all
context words, so they are merged first. The hierarchy rebuilds paragraphs instead of abstracting.

![sources](docs/figures/sources_per_cluster.png)

Details: [docs/dreaming-retrieval.md](docs/dreaming-retrieval.md).

### 5.3 Six mechanisms that keep concepts within one document

Measured against the goal of concepts *across* documents, these mechanisms of the merge procedure stand in the way.
Most of them are deliberate design decisions for the paragraph-wise consolidation of section 1, not bugs. The options
switch them off; the default keeps them. The only real bug is the candidate index (last row).

| mechanism | effect on cross-document concepts | option |
|---|---|---|
| level 0 is cleared after every paragraph (the short-term memory of the original design) | a pair cluster never saw a second document | `--dream-at-end` |
| context stopwords: clusters with a stopword of the current paragraph in the signature are not merged | the pairs that recur across articles mostly contain such words: 98% excluded | `--min-pair-sources 2` keeps only recurring pairs |
| excluded clusters occupied the "best X per word" places | ~1300 compared pairs per epoch for 32600 clusters | `--prefilter-candidates` |
| literal overlap similarity, every word counts the same | cross-document pairs score 0.17 (minimum 0.15) | `--cosine` (idf weighted) |
| "natural cut-off" stopped each epoch after a few merges | e.g. 13 of 107 candidates | `--no-elbow` |
| **bug: candidate index with one weight-1 entry per pair occurrence** | 336 entries for 23 clusters; arbitrary candidates | `--clean-candidate-index` |

Three decisions matter most for concept quality: a source rule (`--avoid-single-source`; the first rule "a merge must
add sources" forced cross-topic merges), a size limit (`--max-signature 20`; without it the vector similarities collapse
into 8 giant clusters), and recurring pairs only. Corpus-wide stopwords instead of the context stopwords (`--stopword-df`) changed nothing. Along the way: dreaming was not
deterministic (fixed), the memory was reduced 2-4x with identical results (two-pass collection, no successor tables,
a vector capacity bug), and `Brain::load` shifted all word indices by one (fixed).

![memory](docs/figures/memory.png)

### 5.4 Concept quality on synthetic data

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

### 5.5 Are concepts usable? The oracle test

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

### 5.6 Real text: Wikipedia learning curve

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

### 5.7 Do higher levels abstract?

Corpus with two super topics (science, everyday) of 4 topics each. The **abstraction share** counts, among the words of
a cluster outside its main topic, the share that comes from a *sibling* topic. If higher levels abstract, it must rise
above chance.

- With the usual dreaming no hierarchy forms. Merging within a level repeats until nothing changes, so the repaired
  dreaming puts almost everything on level 2.
- With one merge epoch per level (`--one-epoch-per-level`) a hierarchy forms: from L2 to L5 the signatures grow from 3
  to 17.5 words and the sources from 4.4 to 9.6, while the topic purity stays at 0.83 (chance 0.56 -> 0.29).
- The abstraction share stays at chance on every level (0.33-0.50 vs. 0.37-0.55).

![hierarchy](docs/figures/hierarchy.png)

Higher levels are **broader concepts of the same topic, not more abstract ones**. A pitfall on the way: with the corpus-wide
stopword threshold of the repaired variant (`--stopword-df 0.2`), the super-topic words were removed as stopwords, which would have biased the test against
abstraction. Details: [docs/hierarchy.md](docs/hierarchy.md).

### 5.8 Efficiency

Build phases timed separately, plus two fair controls: PPMI routing over one centroid per article, and routing by raw
word counts.

![efficiency](docs/figures/efficiency.png)

- **Wikipedia (59 articles):** routing by raw word counts is the best method (A@1 0.881, 0.57 ms, no build). Cluster
  routing (original dreaming) reaches 0.876 at 3.4 ms, plus 54 min of dreaming.
- **Vocabulary mismatch (synthetic):** cluster routing and PPMI routing both reach 1.0 at 0.48 ms and 0.5 MB.
- The large latency gap seen earlier (ms vs. hundreds of ms) separates article routing from paragraph vector search,
  not clusters from statistics.

Details: [docs/efficiency.md](docs/efficiency.md).

### 5.9 Explanations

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

### 5.10 The original algorithm, re-tested

Were the changes of this study an improvement, or did they replace a working design? Every test was repeated with the
algorithm of commit 941db8a (section 1.4), with only the bug fixes kept. Clearing level 0 and the elbow stopwords belong
to that original design. The repaired variants switch them off with options, and all options are off by default.

**The default is the original, verified cluster by cluster.** `tools_original_check.sh` builds 941db8a with the
determinism fix and the current code, trains both on the same corpus and compares every cluster (signature, content,
successors, sources). The result is identical on the synthetic concept and hierarchy corpora and on 10 Wikipedia
articles (4380 lines). The check found one deviation of this study: a memory optimization had changed the original in
a rare case (a released cluster found again by its signature). It is now used only by `--dream-at-end`.

Two variants: **O** = original + determinism fix; **Oi** = O + the fix of the candidate index (`--clean-candidate-index`).

| test | O | Oi | repaired (A4m2) | best control |
|---|---|---|---|---|
| synthetic concept F1 (3 seeds) | 0.380 | 0.413 | 0.757 | PPMI similarity 0.799 |
| synthetic concept@20 (cluster vectors / routing) | 0.272 / 0.051 | 0.369 / 0.042 | 0.997 / 1.000 | PPMI 1.000 |
| Wikipedia paraphrase R@1 (cluster vector hybrid) | 0.508 | 0.500 | 0.500 | BM25 0.500, PPMI 0.500 |
| Wikipedia article A@1 (cluster routing) | 0.898 | 0.881 | 0.864 | word routing **0.910** |
| sources per cluster on Wikipedia, levels 1-4 | 1.00-1.46 | 1.00-3.11 | 4.8-18 | |
| queries with at most 1 shared word solved | 0 of 26 | | 0 of 26 | 0 of 26 |
| explanations, judges' accuracy (cluster) | 0.625 | | 0.633 | PPMI word pairs 0.708 / 0.675 |
| next word perplexity (cluster bigram) | 664 | **457** | | exact bigram 396 |

- With the original algorithm, every verdict of this report stays the same. On Wikipedia, O reproduces the earlier
  numbers exactly, including all 30,195 clusters.
- The fix of the candidate index helps the original generator most (perplexity -31%). On retrieval it changes nothing.
- One hint in favor of the original: in the hierarchy test, its top clusters hold more words of sibling topics than
  chance (abstraction share 0.53-0.60 vs. 0.35-0.39), which the repaired variant never reached. It rests on 2-4 clusters
  per level and shrinks with the index fix, so a larger test is needed before it counts.
- In the explanation test, the words and PPMI items were identical to the first run (240 items), but a new set of
  judges scored them up to 0.08 differently. Differences below this are noise.

Details: [docs/original-algorithm.md](docs/original-algorithm.md).

### 5.11 Ambiguous words: which Apple?

A word can sit in several clusters, PPMI has only one vector per word. So the clusters should separate the senses of
an ambiguous word better. Three tests (details: [docs/senses.md](docs/senses.md)):

- **Reading order.** In the apple example of section 1.5, the sense that the original reads first wins the vector of
  *apple* in 5 of 6 runs (3 seeds x 2 orders). The repaired variant does not depend on the order.
- **Word sense induction on Wikipedia** (`eval_senses`, 28 words with 2-3 senses such as *field*, *ring*, *network*,
  *king*, *capital*; truth = topic of the article). Grouping the occurrences by their context, mapped accuracy: PPMI
  0.823, cluster vectors 0.789 (O), 0.838 (Oi), 0.827 (A4m2), and a paragraph-space control 0.894. Per word, Oi equals
  PPMI (9 better, 10 worse). An early lead with 9 words was noise.
- **Which Apple? 80 unseen texts** (written by an independent session, half of them hard: they start with "Apple" and
  avoid all obvious words). Every method tells the two Apples apart in 89-91% of the texts, plain word search
  included. The other Apple comes first in only 1-6%.

| unseen apple texts (80) | right article first (A@1) |
|---|---|
| BM25 | 0.750 |
| routing by raw words | 0.762 |
| **routing through the original clusters (O)** | **0.825** |
| routing through the repaired clusters (A4m2) | 0.650 |

The one lead for the original algorithm: routing through its clusters finds the right article most often (7 vs. 1
texts against BM25, p = 0.07; 7 vs. 2 against raw words, p = 0.18). It was also the best cluster variant on the
article queries (5.6). The effect is small and not significant; a larger test with many articles and several hundred
unseen texts can settle it.

### 5.12 The dense domain test: symptoms -> disease

Section 6 names one condition under which concepts should help: dense evidence on the same matter in changing words.
Medicine is that case. A patient writes "my chest whistles and I can't catch my breath", the textbook says "wheezing"
and "dyspnea".

**Corpus.** 100 common diseases, each with its Wikipedia article and its MedlinePlus health topic (written by the NLM
for patients). That is 199 pages, 9,830 paragraphs and 645k words, crawled with the extended crawler (section 3). It was
trained as O (2:09 h), Oi (2:16 h) and A4m2 (4.5 min).

**Queries.** An independent session wrote 297 descriptions without naming the disease: 2 by patients in everyday
language and 1 clinical per disease. A disease counts as found at rank r if one of its two pages is at rank r.

| method (297 queries) | disease@1 | @10 | patients @1 | clinical @1 |
|---|---|---|---|---|
| BM25 | 0.505 | 0.865 | 0.364 | 0.788 |
| PPMI expansion | 0.515 | 0.865 | 0.374 | 0.798 |
| cluster expansion L2: O / Oi / A4m2 | 0.481 / 0.498 / 0.485 | 0.882 / **0.896** / **0.896** | 0.33-0.35 | 0.78-0.79 |
| routing through the original clusters (R=3) | 0.498 | (cut) | 0.323 | **0.848** |

At rank 1, nothing beats BM25 or PPMI, and patients' everyday language is the hard part. At @10, the cluster expansion
looked better than BM25 and every PPMI variant (A4m2 on patient queries: 10 better, 0 worse than PPMI, p = 0.002).
This was one of about 24 comparisons.

**Confirmatory test.** Before new queries existed, the plan was committed (`benchmark/medical/confirmatory_plan.md`):
- 4 hypotheses on @10, Bonferroni p < 0.0125,
- no change to brains, corpus or parameters,
- 300 new everyday descriptions from a new independent session.

| hypothesis | @10 | better / worse | p |
|---|---|---|---|
| A4m2 cluster expansion > BM25 | 0.797 vs. 0.797 | 8 / 8 | 1.00 |
| A4m2 cluster expansion > PPMI | 0.797 vs. 0.800 | 8 / 9 | 1.00 |
| Oi cluster expansion > BM25 | 0.813 vs. 0.797 | 9 / 4 | 0.27 |
| Oi cluster expansion > PPMI | 0.813 vs. 0.800 | 8 / 4 | 0.39 |

None is confirmed. The first effect was chance. The dense domain gives the same picture as Wikipedia: the clusters
equal BM25 and PPMI. What does work is the search with provenance:

```
$ ./whai_search med_brain "I woke at 3am with my big toe swollen, bright red, hot and so painful ..." --method bm25 --group
Best matches (grouped):  1. gout  2. crohns  3. bipolar ...
[1] gout__wikipedia.txt, paragraph 1  https://en.wikipedia.org/wiki/Gout
    Gout is a form of joint inflammation characterized by recurrent attacks of a painful, red, tender, hot, and
    swollen joint. ... In about half of cases, the joint at the base of the big toe is affected (podagra). ...
```

The right disease is among the first 10 of 100 for 80-87% of everyday descriptions, with the exact passage and URL.
Plain BM25 does this. Details: [docs/medical.md](docs/medical.md).

---

## 6 Correlation and causation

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
topics, and no concept method improves (5.6). This is consistent with density per concept as the deciding factor, and
not with corpus size as such.

**Not causal, but correlated:** cluster purity and retrieval success. On synthetic data, purer variants find more (A4
0.59 purity -> cluster vectors 0.84; A4m2 0.69 -> 0.997). The fix of the candidate index changed purity and two-stage
advantage together, so purity differences across code versions must not be read as effects of the method. This is why
every comparison in this report uses the same code version for all variants.

**Conclusion of this section:** whether concepts help depends on the density of evidence per concept. Whether they
come from clusters or from PPMI does not matter. This is a hypothesis for a corpus with many documents per topic, e.g. a
legal or medical collection, where the same matter is described in changing words.

## 7 Discussion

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
  - a corpus-wide stopword threshold (repaired variant) that removed the super-topic signal.

## 8 Conclusion and next steps

The thesis is **not confirmed** in its strong form. The clusters are a working compression of the "every word is a
dimension" idea. Stored sparsely, that idea needs no compression at this scale, and it is at least as good.

The decisive test of section 6 is done (5.12): in a dense medical domain with queries in everyday language, the
clusters still equal BM25 and PPMI, and the one exploratory advantage did not survive a pre-registered confirmation.
As a knowledge base, dreaming has no USP in these tests. What WhAI does well is search with exact provenance, and
plain statistics carry it.

Next steps that follow from the data:
1. **Sources in the language of the users** (patient forums, FAQs): the remaining gap in the medical test is
   vocabulary (rank 1: 36-38% for everyday descriptions), a question of data rather than of the method.
2. **An MCP knowledge server** on the components that work (BM25, PPMI, article routing, exact provenance,
   `whai_search`, the crawler with site profiles), with an **adaptive routing gate** (R chosen from the vote entropy
   instead of a fixed R). This is the recommended next step of the final reality check ([docs/coupling.md](docs/coupling.md)):
   polarity needs coupled data, which real corpora lack, so measure the coupling (DiD) before relying on it.
3. **A merge rule that rewards shared rare context**, if abstraction across topics is the goal (see [docs/hierarchy.md](docs/hierarchy.md)).

---

## Build and usage

Prerequisites: a C++17 compiler (GCC, Clang or MSVC), [libcurl](https://curl.se/libcurl/), [OpenMP](https://www.openmp.org/).
Build with `make`. Tests: `make tests` (the crawler tests need network access). MCP server: `make whai_mcp`, no further dependencies.
Evaluation tools: `make eval_nextword eval_generation eval_retrieval eval_clusters eval_concept_retrieval eval_efficiency eval_explain eval_senses demo_brainlevels whai_search`.

```sh
./tools_fetch_corpus.sh                                   # fixed Wikipedia corpus -> corpus/
./whai train-corpus corpus --stats-only                   # statistics only, seconds
./whai train-corpus corpus                                # with the original dreaming (941db8a)
./tools_original_check.sh corpus_dir                      # proves: identical clusters to 941db8a
./whai train-corpus corpus --dream-at-end --avoid-single-source --candidates-per-word 30 --no-elbow \
    --cosine --min-score 0.2 --prefilter-candidates --stopword-df 0.2 --strip-content-stopwords \
    --max-signature 20 --min-pair-sources 2 --no-cluster-successors --clean-candidate-index   # repaired ("A4m2")
./whai generate "Isaac Newton" --seed 3 --length 40 --explain
./whai brain-stats brainfile
./whai crawl 15                                           # crawler (English Wikipedia)
./whai extract https://en.wikipedia.org/wiki/Gout         # check what a site profile extracts
./whai crawl-list urls.tsv corpus_dir                     # one corpus file per URL (label<TAB>url), sources.tsv
./whai_search brainfile "symptoms ..." --group --sources corpus_dir/sources.tsv   # sources + passages with URL
make whai_mcp && ./whai_mcp brainfile --corpus corpus_dir --sources corpus_dir/sources.tsv   # MCP server (stdio), docs/mcp-server.md
python3 tools_plot_figures.py                             # figures in docs/figures/
python3 tools_gen_apple_corpus.py /tmp/apple && ./demo_brainlevels /tmp/apple original   # the apple example
```

Detailed documents: [vector-generation](docs/vector-generation.md) · [dreaming-retrieval](docs/dreaming-retrieval.md) ·
[dreaming-experiment](docs/dreaming-experiment.md) · [hierarchy](docs/hierarchy.md) · [efficiency](docs/efficiency.md) ·
[explanations](docs/explanations.md) · [original-algorithm](docs/original-algorithm.md) · [senses](docs/senses.md) · [crawler](docs/crawler.md) · [medical](docs/medical.md) · [diagnosis](docs/diagnosis.md) ·
[contrast](docs/contrast.md) · [coupling](docs/coupling.md) · [mcp-server](docs/mcp-server.md)

## Contributing

WhAI is an open-source experiment. If you are interested in low-level AI, performance optimization or statistical
linguistics, your help is welcome!

---

*Disclaimer: WhAI is a research project and reflects the subjective opinions and experimental goals of its creator.*
