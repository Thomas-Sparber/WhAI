# Experiment: dreaming across documents

Follow-up to [dreaming-retrieval.md](dreaming-retrieval.md). There the clusters turned out to be fragments of
single paragraphs (1.0-1.5 sources per cluster), and dreaming did not help retrieval.

## Hypothesis

If dreaming merges word pair clusters across different sources, the clusters become cross-document concepts, and
these concepts help to find paragraphs for paraphrase queries.

- Pre-criterion 1: the average number of sources per cluster rises clearly above 1.5.
- Pre-criterion 2: the clusters still cover the vocabulary (coverage of the words seen at least 3 times).
- Stop criterion: if the cluster methods do not beat BM25 and the controls without clusters (PPMI expansion,
  routing by raw word counts), dreaming offers no advantage for retrieval.

## Diagnosis: why the original dreaming cannot abstract across documents

1. `Brain::dream()` clears level 0 after every training call, and `train()` dreams after every paragraph.
   A word pair cluster therefore only knows the contexts of the current paragraph. Only clusters with identical
   signatures are combined later (`insertClusters`), which explains the 1.17-1.46 sources at the higher levels.
2. Clusters with a stopword in their signature are excluded from merging. In a 10 article pilot, 98% of the
   word pairs that occur in two or more sources contain a stopword (32020 of 32600).
3. The candidate search compares the best X clusters per word (`max(mean - std, 5)`), but excluded clusters were
   removed only after these places were chosen, so they occupied them: about 1300 compared pairs per epoch for
   32600 clusters.
4. `Cluster::compare` measures literal overlap and penalizes every difference in relative frequency, and every
   word counts the same (`,` as much as `photosynthesis`). Cross-document pairs reach an average score of 0.17,
   the minimum score is 0.15.
5. The "natural cut-off" (elbow) stops every epoch after a few merges (for example after 13 of 107 candidates).

## Options (all available in `whai train-corpus`, defaults keep the original behavior)

| option | effect |
|---|---|
| `--dream-at-end` | collect level 0 over the whole corpus, then dream once |
| `--min-pair-sources N` | only pairs seen in at least N sources take part (with `--dream-at-end`) |
| `--cross-source` | never merge clusters that share a source |
| `--new-sources` | a merge must add sources (neither source set may contain the other) |
| `--prefilter-candidates` | filter excluded clusters before the best X per word are chosen |
| `--candidates-per-word N` | compare the N strongest clusters per word |
| `--cosine` | idf weighted content cosine instead of `Cluster::compare` |
| `--min-score S` | minimum similarity for a merge |
| `--no-elbow` | merge all candidates >= min score in every epoch |

Tests: `test_dream_options` (each option and the experiment configuration), `test_dream_determinism`.

## Pilot (10 articles, `brain-stats`)

| variant | time | MB | L2 | L3 | L4 | L5 | sources/cluster L2..L5 |
|---|---|---|---|---|---|---|---|
| V0 original | 2:59 | 205 | 1070 | 1933 | 1106 | 266 | 1.00 / 1.10 / 1.14 / 1.25 |
| V1 `--dream-at-end` | 1:54 | 879 | 6239 | 2879 | 349 | 2 | 1.03 / 1.17 / 1.38 / 1.5 |
| V2 `--dream-at-end --min-pair-sources 2` | 0:11 | 772 | 47 | 7 | 0 | 0 | 2.68 / 3.86 |
| V3 V2 + `--cross-source` | 0:11 | 767 | no merge at all | | | | |
| V5 V2 + new-sources, 30 per word, no elbow | 0:10 | 768 | 104 | 4 | 0 | 0 | 3.53 / 5.5 |
| V8 V5 + cosine, min 0.3 | 0:11 | 771 | 112 | 0 | 0 | 0 | 3.89 |
| **V11** `--dream-at-end --new-sources --candidates-per-word 30 --no-elbow --cosine --min-score 0.2 --prefilter-candidates` | 30:05 | 1176 | 6473 | 570 | 8 | 0 | **3.56 / 5.99 / 7.75** |

V11 coverage: 99.9% of the words seen at least 3 times occur in a cluster content, and 93.8% in a signature.
Both pre-criteria are met.

V11 runs about 10 times longer than the original training: every epoch takes about 2 s for the candidate search,
but reduces the number of clusters by only about 1% (every cluster can merge once per epoch), so it needs hundreds of epochs.

Example clusters (V11):
- L3: signature `jet typically countries rather transport change constructed fuel`, content `burning a fossil and ) or , . fuels`, 6 sources
- L3: signature `France second thus via current process saw On`, content `of the . a takes wave and thus form this current sine`, 7 sources
- L2: signature `considered machine whether occurs remain run ripeness reflected`, 5 sources (no recognizable concept)

## Retrieval comparison (20 articles)

V11 needs too much time and memory for all 59 articles in this container (6 GB). Both brains are therefore
trained on the same 20 articles (`/tmp/sub20/c`: every 6th article from position 1 and 4), and all 80 queries of
these articles are evaluated. The method parameters were fixed in the first benchmark round
(k=3, a=0.3, l=0.3, R=10). V11 was chosen by the pre-criteria only, without looking at retrieval results,
so this run is confirmatory.

Brains (`benchmark/dreaming-experiment/brainstats_sub20.txt`):

| brain | training | max MB | L2 | L3 | L4 | L5 | sources/cluster L2..L4 | coverage content / signature |
|---|---|---|---|---|---|---|---|---|
| original | 9:10 | 286 | 2017 | 4305 | 2368 | 444 | 1.00 / 1.13 / 1.19 (L5 1.36) | 1.000 / 0.982 |
| V11 | 1:47:12 | 2812 | 13646 | 765 | 4 | 0 | 4.80 / 8.34 / 18.25 | 1.000 / 0.975 |

Both pre-criteria are met clearly by V11.

Keyword queries (40): BM25 R@1 0.975, R@10 1.000. No method changes a single query, in both brains.

Paraphrase queries (40), R@1 / R@10 (queries better/worse than BM25, p of the sign test):

| method | original dreaming | V11 (cross-document) |
|---|---|---|
| bm25 | 0.500 / 0.800 | 0.500 / 0.800 |
| bm25+cluster all(k=3,a=0.3) | 0.550 / 0.775 (10/5, p 0.30) | 0.475 / 0.800 (6/9, p 0.61) |
| bm25+cluster L2(k=3,a=0.3) | 0.500 / 0.675 (3/13, p 0.02) | 0.550 / 0.800 (9/7, p 0.80) |
| bm25+cluster L4(k=3,a=0.3) | 0.500 / 0.825 (8/10, p 0.82) | 0.525 / 0.775 (1/11, p 0.006) |
| bm25+vec cluster L2(l=0.3) | 0.500 / 0.775 (5/5) | 0.500 / 0.800 (7/2, p 0.18) |
| bm25+vec cluster all(l=0.3) | 0.500 / 0.800 (10/1, p 0.01) | 0.500 / 0.750 (5/6, p 1.0) |
| route cluster(R=10) | 0.500 / 0.800 (9/0, p 0.004) | 0.450 / 0.725 (9/3, p 0.15) |
| control: bm25+ppmi(k=3,a=0.3) | 0.525 / 0.775 (8/3, p 0.23) | (same, no clusters) |
| control: bm25+vec ppmi(l=0.3) | 0.500 / 0.800 (6/2, p 0.29) | (same) |
| control: route words(R=10) | 0.500 / 0.800 (11/0, p 0.001) | (same) |

Raw output: `benchmark/dreaming-experiment/retrieval_sub20_original.txt`, `retrieval_sub20_v11.txt`.

## Result

The stop criterion applies. Cross-document dreaming changes the clusters as intended (4.8-18 sources per cluster
instead of 1.0-1.4), but it does not help retrieval:
- No cluster method improves R@1 or R@10 consistently, neither in the original nor in the V11 brain.
- The best V11 variant (`cluster L2`, R@1 0.550) is 2 queries above BM25 (9 better / 7 worse, p = 0.80). It is the
  best of 7 cluster variants, so after correcting for multiple comparisons it is not a finding. The PPMI expansion
  without clusters reaches 0.525.
- Several cluster variants are worse with V11 than with the original dreaming (`cluster all`, `cluster L4`, `route cluster`).
- The small rank improvements of the routing ("9/0") also come from the control without clusters (`route words` 11/0):
  the gain is the restriction to a few articles, not the hierarchy.
- V11 costs 12 times the training time (1:47 h instead of 9 min) and 10 times the memory for 20 articles.

Limits of this experiment: 40 paraphrase queries on 20 articles (small, so differences of 1-3 queries are noise),
one cross-document configuration (V11), and English Wikipedia only. One plausible reason why the merged clusters do
not help: their content is dominated by frequent words (`the , of .`), and their signatures mix unrelated words
(for example `considered machine whether occurs remain run ripeness reflected`). The merge similarity sees
shared context words, not shared meaning.

Conclusion: with the cluster structure in its current form (word pair windows, content overlap, greedy merges),
we found no evidence that dreaming adds value as a knowledge base, in two independent setups. Exact statistics
(BM25, PPMI, word counts) give the same or better results at a fraction of the cost.

# Round 2: what makes clusters concepts?

After round 1 the question was whether the merging is still wrong: it merges by shared context words instead of
shared meaning. Plan: (1) a fast intrinsic measure, (2) stricter stopwords and size control, (3) two-stage dreaming
(compare clusters by the higher clusters their words belong to, the idea from the project owner), with PPMI vectors
as control, (4) only the best variant goes to the retrieval benchmark.

## Fast measure: synthetic concepts

`tools_gen_concept_corpus.py` writes 8 topics x 3 articles x 30 paragraphs (44k tokens) with shared function words
and sentence templates, 10% noise words from other topics, 6 polysemous words (current, bank, virus, pitch, star,
cell) and a ground truth. `eval_clusters <brainfile> <groundtruth.tsv>` reports per level the purity of the
signatures (share of the majority topic) together with its chance level (random ground truth words of the same
number), the coverage, the concept F1 (best cluster per topic) and the senses found for polysemous words.
A training run takes 10 s to 1.5 min instead of hours.

Raw output: `benchmark/dreaming-experiment/round2/`.

## Results (level 2, seed 7)

| variant | purity | chance | concept F1 | clusters |
|---|---|---|---|---|
| original dreaming | 0.846 | 0.346 | 0.452 | 5 (L5: 6 clusters with 69 words, purity 0.31) |
| V11 (round 1) | 0.311 | 0.220 | 0.469 | 245 |
| V11 + stopwords df > 0.2 stripped from content | 0.315 | 0.225 | 0.471 | 252 |
| V11 + max signature 20 | 0.422 | 0.268 | 0.469 | 439 |
| V11 + PPMI similarity | 0.296 | 0.207 | 0.498 | 167 |
| V11 + two-stage | 0.424 | 0.289 | 0.485 | 202 |
| V11 + max signature 20 + two-stage | 0.530 | 0.322 | 0.481 | 259 |
| **A0**: `--new-sources` replaced by `--avoid-single-source` | 0.466 | 0.214 | 0.674 | 114 |
| A1: A0 + stopwords df > 0.2, stripped from content | 0.450 | 0.209 | 0.689 | 104 |
| **A4**: A1 + max signature 20 | 0.536 | 0.253 | 0.747 | 505 |
| **AT4**: A4 + two-stage | **0.620** | 0.253 | 0.737 | 317 |
| **AP4**: A4 + PPMI similarity (control) | 0.558 | 0.255 | **0.798** | 553 |
| AT / AP: two-stage / PPMI without size control | 0.16 | 0.17 | 0.27 | 8 |

Findings:
1. `--new-sources` (round 1) forced wrong merges. With 3 articles per topic, a cluster that has all three sources
   can only add a source by merging with a cluster from another topic. Replacing it by `--avoid-single-source`
   (never merge two clusters from the same single source) almost triples the distance to chance (+0.09 -> +0.25)
   and raises the concept F1 from 0.47 to 0.67.
2. Stricter stopwords, also removed from the content, change nothing here (0.466 -> 0.450). In this corpus the
   function words are few and clearly separated. With the old elbow, Wikipedia already had 294 stopwords. A
   threshold of df > 0.2 gives 29 (`the , of which was ...`), and df > 0.02 already contains `brain`, `DNA`.
3. Size control is necessary. Without a limit, the vector similarities (two-stage and PPMI) collapse into 8 giant
   clusters with ~160 signature words: the expected snowball effect.
4. The two-stage dreaming gives the purest clusters. The PPMI control covers the topics more broadly.

## Robustness (3 corpus seeds) and learning curve

Level 2, seeds 7 / 11 / 13:

| variant | purity | mean | concept F1 | mean |
|---|---|---|---|---|
| A4 | 0.536 / 0.543 / 0.546 | 0.542 | 0.747 / 0.732 / 0.774 | 0.751 |
| AT4 (two-stage) | 0.620 / 0.582 / 0.568 | **0.590** | 0.737 / 0.718 / 0.747 | 0.734 |
| AP4 (PPMI control) | 0.558 / 0.567 / 0.564 | 0.563 | 0.798 / 0.796 / 0.772 | **0.789** |

The ranking is the same for every seed: two-stage is purest, PPMI is broadest.

Learning curve (seed 7, the first 8 / 15 / 23 / 30 paragraphs per article), purity on level 2:

| variant | 8 | 15 | 23 | 30 |
|---|---|---|---|---|
| A4 | 0.696 | 0.620 | 0.559 | 0.536 |
| AT4 | 0.706 | 0.624 | 0.587 | 0.620 |
| AP4 | 0.696 | 0.625 | 0.584 | 0.558 |
| AT4 - A4 | +0.010 | +0.004 | +0.028 | +0.084 |

Purity falls with more data for all variants (more and larger clusters). The advantage of the second stage grows
with the amount of data, which fits the hypothesis "the more it knows, the smarter it gets". This is only one seed.

Signature limit: 10 gives purer but fragmented clusters (AT 0.732, F1 0.53), 40 broader but less pure (AT 0.518, F1 0.74).
20 is the compromise.

The second stage frees the stage 1 clusters before it starts (`cleanup()`). The result is identical (purity 0.620,
F1 0.737, 317 clusters), and the peak memory is lower.

## Only recurring word pairs (`--min-pair-sources 2`)

A word pair that occurs in one article only cannot become a cross-document concept. With the candidate search fixed,
the filter that failed in round 1 works, and it is much cheaper (10 Wikipedia articles: 310220 -> 32600 level 0 clusters).

Synthetic, level 2, seeds 7 / 11 / 13:

| variant | purity | concept F1 |
|---|---|---|
| A4m2 (A4 + `--min-pair-sources 2`) | 0.734 / 0.730 / 0.749 | 0.753 / 0.756 / 0.763 |
| AT4m2 (+ two-stage) | 0.731 / 0.737 / 0.750 | 0.769 / 0.758 / 0.765 |
| AP4m2 (+ PPMI control) | **0.756 / 0.761 / 0.768** | **0.788 / 0.805 / 0.803** |

Chance is about 0.26. The filter raises the purity of all variants by about 0.2. With this cleaner input, the
two-stage advantage disappears (AT4m2 equals A4m2), and the PPMI control is slightly ahead for every seed.
The advantage of the second stage showed up only on noisy input.

## Wikipedia pilot (10 articles): PPMI coherence of the signatures

| variant | time | MB | L2 clusters | sources | coherence (random 0.002) |
|---|---|---|---|---|---|
| original | 6:10 | 205 | 1070 | 1.00 | 0.032 |
| A4 | 7:22 | 1573 | 4986 | 2.84 | 0.021 |
| AT4 | 35:35 | 4401 | 9834 | 2.83 | 0.022 |
| AP4 | 32:19 | 3359 | 9142 | 2.84 | 0.023 |
| A4m2 | 0:15 | 781 | 652 | 6.27 | 0.023 |
| AT4m2 | 0:31 | 803 | 535 | 7.16 | 0.018 |
| AP4m2 | 1:08 | 1195 | 788 | 5.80 | 0.023 |

This measure has a built-in bias: PPMI comes from co-occurrence in short windows, and the original clusters are
fragments of single paragraphs whose words stood next to each other. It favors the original by construction, so it
is no good filter here.

Memory note: `/tmp` in this container is a tmpfs, and its files count as memory. The two-stage variant on 10
articles needs 4.4 GB and was killed several times until the experiment data was moved to disk (`/home/thomas/whai-exp`).

## Retrieval (20 articles, same setup as round 1, 40 paraphrase queries)

R@1 / R@10 (queries better / worse than BM25):

| method | original | V11 | A4 | A4m2 | AT4m2 | AP4m2 |
|---|---|---|---|---|---|---|
| bm25 | 0.500 / 0.800 | same | same | same | same | same |
| bm25+cluster all(k=3,a=0.3) | 0.550 / 0.775 (10/5) | 0.475 / 0.800 (6/9) | **0.575** / 0.775 (8/7) | 0.550 / 0.725 (8/7) | 0.550 / 0.775 (8/7) | 0.550 / 0.775 (8/8) |
| bm25+cluster L2(k=3,a=0.3) | 0.500 / 0.675 (3/13) | 0.550 / 0.800 (9/7) | **0.575** / 0.775 (8/8) | 0.550 / 0.750 (8/7) | 0.525 / 0.775 (9/9) | 0.525 / 0.800 (8/6) |
| bm25+vec cluster all(l=0.3) | 0.500 / 0.800 (10/1) | 0.500 / 0.750 (5/6) | 0.500 / 0.800 (6/2) | 0.500 / 0.800 (4/6) | 0.500 / 0.800 (6/6) | 0.500 / 0.800 (6/2) |
| route cluster(R=10) | 0.500 / 0.800 (9/0) | 0.450 / 0.725 (9/3) | 0.500 / 0.775 (11/1) | 0.475 / 0.775 (11/1) | 0.450 / 0.750 (12/2) | 0.425 / 0.725 (13/3) |
| control: bm25+ppmi(k=3,a=0.3) | 0.525 / 0.775 (8/3) | | | | | |
| control: route words(R=10) | 0.500 / 0.800 (11/0) | | | | | |

Raw output: `benchmark/dreaming-experiment/round2/retrieval_sub20_*.txt`, `brainstats_sub20.txt`.

## Result of round 2

- The merging could be repaired. On the synthetic corpus the cluster purity rose from 0.31 (V11, chance 0.22) to
  0.73-0.77 (chance 0.26), and the concept F1 from 0.47 to 0.75-0.80. These results are stable over 3 seeds. The
  main levers were the source rule, the size limit and the restriction to recurring word pairs. Stricter stopwords
  changed nothing.
- The two-stage idea gives the purest clusters on noisy input, and its advantage grows with the corpus size. On
  clean input (recurring pairs) it is equal to the one-stage variant, and the PPMI control is slightly better.
- Retrieval does not improve. With every variant, R@1 is at most 3 of 40 queries above BM25 (A4: 0.575), the
  better/worse counts are balanced (8/7), and R@10 does not rise. This is the level of the original dreaming and
  of the PPMI control without clusters. The stop criterion applies again.

Open question: cleaner concepts did not translate into better retrieval. Either the Wikipedia clusters are still not
good enough (signature coverage of A4m2 is only 46% of the words), or query expansion is the wrong way to use concepts.
A synthetic retrieval test with known concepts would separate the two: if clean clusters do not help there either,
the way they are used is the problem.

# Round 3: is the way concepts are used the problem?

Round 2 left one question open: cleaner concepts did not improve the Wikipedia retrieval. Either the Wikipedia
clusters are still not good enough, or query expansion is the wrong way to use concepts. A synthetic retrieval test
with known concepts and a perfect-knowledge upper bound separates the two.

## Setup

`tools_gen_retrieval_corpus.py` (seed 5): 8 topics x 3 articles x 30 paragraphs. Every topic has core words and two
synonym sets A and B. Article 0 uses core + A, article 1 core + B, article 2 both (it links A and B). 10% noise words.
160 queries of 3 words from set A (or B) of a topic (`benchmark/dreaming-experiment/round3/queries.tsv`).

`eval_concept_retrieval <brainfile> <queries.tsv> <groundtruth.tsv>`:
- topic@20: share of the 20 best paragraphs from the query topic (BM25 already reaches 1.0)
- **concept@20**: the same, but only among the paragraphs that contain none of the query words. A word search gives
  them score 0, so only concept knowledge can rank them. Unscored paragraphs follow in a fixed pseudo-random order.
  Chance level: 0.048.
- ORACLE: query expansion with all true topic words (perfect concept knowledge, upper bound).

A first version measured the share of the "other vocabulary" article in the overall top 20. That cannot discriminate:
BM25 already fills the top 20 with relevant paragraphs that contain the query words, so even the oracle scored 0.

## Results (concept@20, chance 0.048)

| method | original | A4 | A4m2 | AT4 | AT4m2 | AP4m2 |
|---|---|---|---|---|---|---|
| bm25 | 0.047 | 0.047 | 0.047 | 0.047 | 0.047 | 0.047 |
| ORACLE expansion | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 |
| control: bm25+ppmi(k=10) | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 |
| control: vec ppmi | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 |
| bm25+cluster all(k=3) | 0.355 | 0.551 | 0.492 | 0.427 | 0.373 | 0.231 |
| bm25+cluster all(k=10) | 0.385 | 0.878 | 0.744 | 0.829 | 0.661 | 0.859 |
| bm25+cluster all(k=30) | 0.292 | 0.775 | 0.937 | 0.971 | 0.879 | 0.970 |
| vec cluster | 0.372 | 0.844 | 0.997 | 0.996 | 0.991 | 0.996 |
| route cluster(R=3) | 0.103 | 0.790 | **1.000** | **1.000** | **1.000** | **1.000** |
| control: route words(R=3) | 0.088 | 0.088 | 0.088 | 0.088 | 0.088 | 0.088 |

Cluster purity on this corpus (`eval_clusters`, level 2): A4 0.540, A4m2 0.687, AT4 0.540, AT4m2 0.698, AP4m2 0.701.
The original dreaming forms no level 2 clusters here (6/3/7 clusters on L3-L5).

## Result of round 3

1. The way of use is not the problem. With perfect concepts, query expansion reaches 1.0, which is 20 times the chance level.
2. The repaired dreaming reaches this level: vector search with the clusters 0.99-1.0, expansion with 30 neighbors
   0.94-0.97. The original dreaming reaches 0.10-0.39.
3. Article routing through the cluster sources finds the article with the other vocabulary (1.0). Routing by raw
   word counts cannot (0.088): a cluster that merged A and B words knows sources of both vocabularies. This is the
   first result where clusters can do something the plain word statistics cannot.
4. The PPMI control reaches the same level (1.0). On this task, dreaming is as good as the distributional statistics,
   not better.

Together with round 2: on Wikipedia, even the PPMI control, which is perfect here, does not improve the paragraph
retrieval (R@1 0.525 vs 0.500). The Wikipedia benchmark asks for one specific paragraph. BM25 already finds the right
article in 80% of the cases, and the hard part is to tell paragraphs of the same article apart. Topic-level concepts
cannot do that. So the missing gain on Wikipedia is mainly a property of the task (and of the small data: 20 articles,
about 200k tokens), not proof that the clusters are useless.

# Round 4: memory, the candidate index bug, epochs and transfer

## Memory

| change | effect (20 Wikipedia articles) | result |
|---|---|---|
| two-pass level 0 collection (`--min-pair-sources`): count pair sources first, create only kept pairs | A4m2 1591 -> 847 MB | identical (fingerprint) |
| `--no-cluster-successors` | 847 -> 599 MB | identical |
| `clusterVector()` kept the capacity of all dimensions after truncating to 64 | two-stage 1349 -> 653 MB | identical |
| candidate search: sorted pair keys instead of a hash set of all compared pairs | small | identical candidates |

With these changes the repaired dreaming runs on all 59 articles (A4m2: 2:35 min, 2.1 GB).

## The candidate index bug

`createClusters()` adds one entry `(cluster, weight 1)` to the word -> cluster index (`wordClusterWeight`) for every
*occurrence* of a word pair. The candidate search takes the "best X clusters per word" from this index. Until the
index is rebuilt, these are duplicates and arbitrary ties: for the word `cat` in a small test, the index has 336
entries with weight 1, but only 23 clusters contain the word (`test_dream_options`, part 13). This affects the first
dreaming pass on level 1 in all modes, including the original dreaming after every paragraph.

The two-stage dreaming and `--min-pair-sources` happened to rebuild the index (`setClusters()`) before dreaming. So
part of their advantage in round 2 was this side effect. `--clean-candidate-index` rebuilds it for every pass.

## Re-measured with a clean index (synthetic, level 2, seeds 7 / 11 / 13)

| variant | purity | mean | before the fix (mean) |
|---|---|---|---|
| A4 | 0.598 / 0.608 / 0.574 | **0.593** | 0.542 |
| AT4 (two-stage) | 0.575 / 0.596 / 0.568 | 0.580 | 0.590 |
| A4m2 | 0.734 / 0.730 / 0.749 | 0.738 | 0.738 (unchanged) |
| AT4m2 (two-stage) | 0.731 / 0.740 / 0.750 | 0.740 | 0.739 |

**Correction of round 2:** with a clean index the two-stage dreaming is not purer than the one-stage variant (0.580 vs.
0.593 on noisy input, 0.740 vs. 0.738 on recurring pairs). The earlier advantage and the growing learning curve came
mainly from the index rebuild. The restriction to recurring pairs still adds +0.14 purity.

## Epochs (idea of the project owner)

Every epoch trains on the same data and uses the concepts of the previous epoch for the similarity from the start
(`--concepts-from <previous brainfile>`, words mapped by text).

| epoch | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| A4 (clean index), purity | 0.598 | 0.565 | 0.571 | 0.587 | 0.585 | 0.585 |
| A4 (clean index), F1 | 0.730 | 0.717 | 0.725 | 0.698 | 0.710 | 0.715 |
| A4m2, purity | 0.734 | 0.740 | 0.736 | 0.733 | 0.737 | 0.736 |
| A4m2, F1 | 0.753 | 0.770 | 0.761 | 0.773 | 0.764 | 0.778 |

The epochs are stable: there is no drift or collapse through feedback. They also do not improve the purity, and the
concept F1 of A4m2 rises slightly (+0.025, one seed).

## Transfer: a general brain helps a small specialized brain?

Three small corpora with other seeds (21, 22, 23; 5 paragraphs per article instead of 30), trained alone or with the
concepts of the general brain (epoch 0 or 3):

| seed | A4 alone | + general e0 | + general e3 | A4m2 alone | + general e0 | + general e3 |
|---|---|---|---|---|---|---|
| 21 | 0.764 | 0.768 | 0.771 | 0.962 | 0.968 | 0.968 |
| 22 | 0.767 | 0.770 | 0.765 | 0.949 | 0.948 | 0.949 |
| 23 | 0.759 | 0.750 | 0.752 | 0.948 | 0.952 | 0.958 |

The general concepts change the purity by at most ±0.01. The small corpora form few, already clean clusters (A4m2
0.95), so the synthetic test is near its ceiling here and cannot show a transfer effect.

Raw output: `benchmark/dreaming-experiment/round4/`.

## Learning curve on Wikipedia (10 / 20 / 40 / 59 articles)

Nested subsets (`round4/articles_40.txt`; 10 = the pilot, 20 = round 1/2). At each size, all queries of the
included articles are used: 20 / 40 / 80 / 118 paraphrase queries for paragraphs, 30 / 60 / 120 / 177 article
queries. Brains: the original dreaming, A4m2 (repaired, recurring pairs) and AT4m2 (two-stage). Both use a clean
index, because the source filter rebuilds it. Method parameters are the same as in round 1.

Paragraph retrieval, paraphrase queries, R@1 (better/worse than BM25):

| articles | BM25 | PPMI expansion | PPMI vector hybrid | cluster expansion: original / A4m2 / AT4m2 | cluster vector hybrid L2: original / A4m2 / AT4m2 |
|---|---|---|---|---|---|
| 10 | 0.550 | 0.550 (1/3) | 0.550 (3/1) | 0.600 (3/4) / 0.500 (0/7) / 0.500 (0/7) | 0.550 / 0.550 / 0.550 |
| 20 | 0.500 | 0.525 (8/3) | 0.500 (6/2) | 0.550 (10/5) / 0.550 (8/7) / 0.550 (8/7) | 0.500 / 0.500 / 0.500 |
| 40 | 0.500 | 0.500 (7/10) | 0.500 (8/3) | 0.463 (8/16) / 0.438 (7/20) / 0.463 (7/16) | 0.500 / 0.500 / 0.500 |
| 59 | 0.500 | 0.483 (9/17) | 0.500 (10/5) | 0.466 (14/24) / 0.466 (7/30) / 0.449 (12/27) | 0.508 (15/12) / 0.500 / 0.500 |

Article retrieval, article queries, A@1:

| articles | BM25 | PPMI vector hybrid | route words R=3 | cluster vector hybrid L2: original / A4m2 / AT4m2 | route clusters R=3: original / A4m2 / AT4m2 |
|---|---|---|---|---|---|
| 10 | 1.000 | 0.967 | 1.000 | 1.000 / 0.967 / 0.967 | 1.000 / 0.967 / 0.967 |
| 20 | 0.933 | 0.933 | 0.967 | 0.950 / 0.933 / 0.933 | 0.950 / 0.933 / 0.933 |
| 40 | 0.892 | 0.908 | 0.942 | 0.908 / - / 0.900 | 0.917 / 0.933 / 0.925 |
| 59 | 0.859 | 0.870 | **0.910** | **0.881** / 0.876 / 0.864 | 0.898 / 0.864 / 0.881 |

(- : this method was not part of that run.)

Findings:
- With more data, the cluster query expansion falls clearly below BM25 (59 articles: 7 better / 30 worse for A4m2,
  p < 0.001). The vector hybrids stay at the BM25 level.
- At article level, the best cluster method (vector hybrid of the original dreaming, 0.881) is between the PPMI hybrid
  (0.870) and the routing by raw word counts (0.910). The repaired and two-stage variants are not better than the
  original here.
- The two-stage dreaming (AT4m2) is not better than the one-stage variant on Wikipedia either.
- A4 with a clean index on 20 articles (`20_A4c_*`) gives the same picture (paraphrase R@1 0.500 / 0.475 for the cluster
  expansions, article A@1 0.950).

The stop criterion of the dreaming experiment applies at every corpus size.
