# Do cluster concepts make search results easier to understand?

## Hypothesis

A cluster is a named, inspectable group of words with sources. As an explanation of a search result ("this paragraph
belongs to the concept {voltage, circuit, current ...} from 8 articles"), it should help a person to judge whether the
result is relevant. Word overlap or PPMI word pairs cannot offer this.

## Setup

`eval_explain <brain> benchmark/queries.jsonl benchmark/explanations 60` (brain: A4m2, 59 Wikipedia articles):
- **Cases:** 60 paraphrase queries, and for each query two paragraphs: the right one and a hard negative (the best
  BM25 hit from another article). That gives 120 cases.
- **Three explanations per case, all with the same base** (shared content words, idf >= 2):
  - `words`: only the shared words
  - `ppmi`: + up to 4 related word pairs (query word ~ paragraph word, PPMI cosine >= 0.15)
  - `cluster`: + the strongest concept that contains a query word and a paragraph word: its 8 main words, the
    number of articles, and the linking words
- **Judges:** three independent agent sessions. Each judge sees every case once (Latin square, the methods rotate),
  shuffled, without the method and without the paragraph. They decide relevant yes/no, confidence 1-5 and usefulness
  of the evidence 1-5. Accuracy is measured against the truth.

The cluster explanation was improved once after looking at examples: concept choice and main words are weighted with
idf, because the plain content weights showed only frequent words. The other two kinds were not changed. This can only
favor the clusters.

## Results (`benchmark/explanations/analysis.txt`)

| explanation | accuracy | recall (relevant) | specificity | confidence | usefulness |
|---|---|---|---|---|---|
| words | 0.642 | 0.583 | 0.700 | 2.87 | 2.34 |
| ppmi | **0.675** | 0.683 | 0.667 | 3.14 | **2.71** |
| cluster | 0.633 | 0.600 | 0.667 | 2.91 | 2.37 |

![explanations](figures/explanations.png)

- **Paired per case:** cluster vs. words 17 / 18 cases (only one of them correct, p = 1.0), cluster vs. ppmi 15 / 20
  (p = 0.5), ppmi vs. words 18 / 14 (p = 0.6).
- **Per judge** the order changes (judge 0: cluster best, judges 1 and 2: cluster worst), so no method effect is stable.
- **A mechanical baseline** ("relevant if at least 4 shared words") reaches 0.600.
- **Usefulness and correctness** correlate weakly (r = 0.14).
- The PPMI part is empty in 64 of 120 items, and the cluster part is never empty. Still, the cluster concepts do not
  help. On Wikipedia many of them are unspecific, e.g. `{few, only, may, after, power, weeks, take, minutes}`. Good
  ones like `{law, rights, natural, inalienable, equality, ...}` are rarer.

**Limitations.** The judges worked fast (20-37 s for 120 items). Two of them noticed that every query appears twice and
compared both paragraphs, which turns the task partly into a pairwise choice. 120 cases per method can only show large
effects: a difference of 0.04 in accuracy is noise here.

## Result

The hypothesis is not confirmed. Cluster concepts as explanations do not help the judges (0.633 vs. 0.642 for shared
words alone). PPMI word pairs are slightly ahead (0.675), but not significantly.

## Mechanism: when can concepts help at all? (`benchmark/overlap_analysis_59_A4m2.txt`)

`tools_analyze_overlap.py` counts the content words shared by a paraphrase query and its target paragraph, and relates
this to the per-query ranks (`PER_QUERY_OUT` of `eval_retrieval`, 59 articles, A4m2):

| shared content words | queries | BM25 R@1 | PPMI expansion | cluster expansion | cluster vectors | PPMI vectors |
|---|---|---|---|---|---|---|
| 0 | 7 | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| 1 | 19 | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| 2 | 18 | 0.056 | 0.111 | 0.056 | 0.056 | 0.056 |
| 3+ | 74 | 0.784 | 0.743 | 0.730 | 0.784 | 0.784 |

- BM25 success depends strongly on the overlap (point-biserial r = 0.74).
- The concept methods do not rescue the queries with little overlap (0 of 26 with at most one shared word, for every
  method). Their gain correlates only weakly with low overlap (r = -0.04 to -0.13).
- In the synthetic test (round 3), the same methods find documents with zero overlap at 1.0. There every concept
  appears in about 90 paragraphs with recurring words. In this Wikipedia corpus a concept appears in one or a few
  articles. More articles about *other* topics do not add evidence for the *same* concept, which explains why the
  learning curve over 10-59 articles does not help either.

**Causal reading.** The controlled synthetic corpus is the intervention: it varies the overlap (zero by construction)
at a high density of evidence per concept, and there the concepts solve the task. On Wikipedia the overlap varies
naturally, but the density per concept is low, and no semantic method helps. The data supports **density of evidence
per concept** as the factor that decides whether concepts (clusters or PPMI) add anything, not the corpus size and
not the method. This is a hypothesis for a corpus with many documents per topic (e.g. a legal or medical collection),
not a proven fact.
