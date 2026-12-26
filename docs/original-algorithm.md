# The original algorithm, re-tested

## Question

Were the changes to the dreaming in this study an improvement, or did they replace a working design? To find out, every
test was repeated with the algorithm of commit `941db8a`, the state before this study. Only the bug fixes are kept.

## What "original" means

`whai train-corpus <dir>` **without options** runs the original algorithm:
- a level 0 cluster for every word pair inside the attention window of 14 words,
- dreaming after every paragraph,
- stopwords found by the frequency elbow,
- similarity by `Cluster::compare`, with the "natural cut-off" in every epoch,
- merged clusters move up one level, and level 0 is cleared afterwards (`Brain::dream`).

Clearing level 0 and the elbow stopwords are part of the original design (941db8a, `brain.hpp` and
`brainlevel.hpp`). This study did not introduce them. The repaired variants only switch them off with options
(`--dream-at-end`, `--stopword-df`).

Two variants are tested:

| variant | meaning |
|---|---|
| **O** | the original algorithm + the determinism fix (`edce2f4`). Without this fix, every run gives other clusters and no comparison is possible. |
| **Oi** | O + `--clean-candidate-index`. This fixes a bug in the original: the word -> cluster index had one entry with weight 1 for every *occurrence* of a word pair, so the "best X clusters per word" were duplicates and arbitrary ties. |

Other bug fixes that do not change the clusters: `Brain::load` shifted all word indices by one, and the Makefile
dependencies were wrong.

## Proof that O is the original: `tools_original_check.sh`

The script builds the code of 941db8a plus the determinism fix, and the current code, with the same driver
(`tools_original_dump.cpp`, which uses only the API of 941db8a). Both train the same corpus and print every cluster on
every level: signature, content with frequencies and shares, successors, sources. Then it compares the two outputs.

| corpus | clusters per level | result |
|---|---|---|
| synthetic concepts (24 documents) | 0 / 5 / 1 / 4 / 6 | identical |
| synthetic hierarchy (24 documents) | 0 / 1 / 1 / 2 / 4 | identical |
| Wikipedia pilot (10 articles) | 0 / 1070 / 1933 / 1106 / 266 | identical (4380 lines) |

The check found one deviation. A memory optimization of this study (`3c6851f`) freed the content of clusters that
were created and merged again in the same dreaming pass. If a later epoch creates the same signature again, the
original adds the new content to the full old cluster, but with the optimization it went into an emptied one. On the
concept corpus, level 4 then had 5 instead of 6 clusters. This affected the earlier synthetic runs with the original
algorithm (round 3: 3 / 7 instead of 6 / 5 clusters on levels 3 / 4). It did not affect the Wikipedia brains, which
were trained before that commit. The optimization is now an option (`DreamPassOptions::releaseIntermediateClusters`),
and only the deferred mode (`--dream-at-end`) uses it. All earlier results with that mode were measured with it.

On all 59 Wikipedia articles, O gives exactly the same levels as the brain used in rounds 1-4 (6755 / 14445 / 7429 /
1566 clusters).

## Results

All runs use the same code version (`3f9e4bf`). Raw output: `benchmark/original/`. The numbers of the repaired
variant A4m2 and of the controls come from the earlier rounds, which used the same evaluation code.

### Concept quality, synthetic (8 topics, seeds 7 / 11 / 13)

| variant | clusters in total | sources per cluster, levels 1-3 | concept F1 | purity of the top level (chance) |
|---|---|---|---|---|
| O | 16 / 5 / 18 | 1.0 | 0.452 / 0.287 / 0.402 (mean 0.380) | 0.31 / 0.22 / 0.37 (0.19-0.21) |
| Oi | 15 / 11 / 12 | 1.0-1.2 | 0.463 / 0.388 / 0.388 (mean 0.413) | 0.29 / 0.27 / 0.32 (0.20) |
| A4m2 (repaired) | about 200 | 6 | 0.757 (mean) | 0.74 on level 1 (0.26) |
| AP4m2 (PPMI similarity) | about 170 | 6 | 0.799 (mean) | 0.76 on level 1 (0.26) |

The original algorithm keeps 5-18 clusters for 24 documents. On levels 1-3 they are mostly pure (0.50-1.0), but almost every
one of them comes from a single document. The top level collects a few large clusters of 50-80 words from 5-8 documents,
mixed across topics (purity near chance). The index fix makes the levels a bit fuller and the concept F1 slightly
higher, but the picture stays the same.

### Concepts without shared words (synthetic, concept@20, chance 0.048)

| method | O | Oi | A4m2 |
|---|---|---|---|
| cluster vectors + BM25 | 0.272 | 0.369 | 0.997 |
| cluster expansion (k=10) | 0.360 | 0.402 | 0.744 |
| cluster routing | 0.051 | 0.042 | 1.000 |
| control: PPMI (expansion, vectors or routing) | 1.000 | 1.000 | 1.000 |
| control: BM25 | 0.047 | 0.047 | 0.047 |

### Hierarchy (2 super topics with 4 topics each)

| variant | clusters on levels 1-4 | topic purity, top level (chance) | super-topic purity, top level (chance) | abstraction share, levels 3 / 4 (chance) |
|---|---|---|---|---|
| O | 1 / 1 / 2 / 4 | 0.25 (0.23) | 0.65 (0.54) | 0.60 / 0.53 (0.35 / 0.39) |
| Oi | 0 / 1 / 3 / 4 | 0.21 (0.18) | 0.57 (0.55) | 0.63 / 0.43 (0.38 / 0.40) |

This is the only result where the original is ahead of the repaired variant: on the top two levels, the share of words
from sibling topics is above chance (A4m2 with one epoch per level: at or below chance). The four top clusters of O
also lean towards one super topic (0.65 vs. 0.54). The effect rests on 2-4 clusters per level, and with the index fix
it shrinks on the top level. It is a hint, not evidence. At the same time the top clusters are at chance for the
topics: they hold large parts of the vocabulary.

### Wikipedia, 59 articles

| method | paragraph R@1, paraphrase (better/worse than BM25): O | Oi | article A@1: O | Oi |
|---|---|---|---|---|
| BM25 | 0.500 | 0.500 | 0.859 | 0.859 |
| cluster expansion (all levels) | 0.466 (14/24) | 0.466 (12/22) | 0.847 | 0.864 |
| cluster vector hybrid (level 1) | 0.508 (15/12) | 0.500 (12/8) | 0.881 | 0.881 |
| cluster routing (R=3) | | | 0.898 | 0.881 |
| control: PPMI vector hybrid | 0.500 | 0.500 | 0.870 | 0.870 |
| control: word routing (R=3) | | | **0.910** | **0.910** |

O reproduces the numbers of round 4 exactly. The index fix does not change the result on real text: no cluster method
beats its control. Training takes 1:39 h for O and 1:38 h for Oi (2 threads each, run in parallel), with 0.46 GB.

The original clusters stay paragraph fragments on Wikipedia: 1.00 / 1.17 / 1.24 / 1.46 sources per cluster on levels
1-4 (Oi: 1.00 / 1.33 / 1.76 / 3.11). The fix moves knowledge up faster (Oi has 18 instead of 1566 clusters on the top
level), but it stays within single articles.

**Word overlap** (`overlap_analysis_59_O.txt`): with O as well, no method solves the 26 paraphrase queries that share at
most one content word with the target (0 of 26). BM25 success correlates with the overlap at r = 0.74.

### Efficiency (Wikipedia, article queries)

| method | A@1 | latency p50 | build |
|---|---|---|---|
| word routing (raw counts) | 0.881 | 0.6 ms | none |
| cluster routing, O | 0.876 | 3.7 ms | 0.4 s + 1:39 h dreaming |
| cluster routing, Oi | 0.859 | 2.4 ms | 0.3 s + 1:38 h dreaming |
| PPMI routing | 0.864 | 6.1 ms | 71 s |

### Explanations (three new blinded judges, cluster concepts from O)

| explanation | accuracy, O brain | accuracy, A4m2 brain (earlier judges) |
|---|---|---|
| shared words | 0.558 | 0.642 |
| + PPMI word pairs | **0.708** | 0.675 |
| + cluster concept | 0.625 | 0.633 |

The words and PPMI items were identical in both runs (240 items, same text). Still the accuracy changed by up to 0.08
between the two sets of judges. This is the noise of the measure. In the new run, PPMI word pairs are better than
shared words alone (26 vs. 8 cases, p = 0.003). The cluster explanation lies between the two and is not significantly
different from either (vs. words p = 0.23, vs. PPMI p = 0.13). The original concepts mostly come from one article
(`{caudal, fossa, expanding, hemisphere, ...} from 1 articles`).

Limitation: the new judges gave one constant usefulness score (2) and almost constant confidence. They probably
decided by a fixed rule. The relevance decisions vary, so the accuracy can be measured, but usefulness cannot.

### Text generation (next word, 16 articles, 1500 held-out positions)

| predictor | top-1 | perplexity |
|---|---|---|
| cluster bigram, O (`getNextVotes` of the original generator) | 0.086 | 664 |
| cluster bigram, Oi | 0.137 | **457** |
| exact word bigram (control) | 0.165 | 396 |
| best statistical predictor of this run (bigram + topic + 50 candidates) | 0.166 | 359 |

O reproduces the earlier value (663). The candidate index fix improves the original cluster generator considerably
(664 -> 457, top-1 0.086 -> 0.137). It stays behind the exact bigram, which needs no dreaming.

## Conclusion

- The current code without options **is** the original algorithm, verified cluster by cluster against 941db8a.
- Clearing level 0 and the elbow stopwords are original. The changes of this study are options, and they are off by
  default.
- With the original algorithm, every claim keeps the verdict of the README. Concepts across documents hardly form
  (1.0-1.5 sources per cluster), no cluster method beats the controls on real text, and on the synthetic concept test
  the original reaches 0.27-0.40 instead of 1.0.
- The bug fix of the candidate index helps the original most in text generation (perplexity -31%). On retrieval it
  changes nothing.
- One hint in favor of the original: its few top clusters in the hierarchy test contain more words of sibling topics
  than chance. With 2-4 clusters per level, this needs a larger test before it counts.
