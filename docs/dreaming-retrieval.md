# Does dreaming help as a knowledge base? (retrieval benchmark)

## Question

The dreaming phase merges clusters hierarchically into 5 brain levels. Hypothesis: this hierarchy helps to find
relevant paragraphs even when the query uses other words than the text, where a plain word search (BM25) is weak.

## Setup

- Brain: `whai train-corpus corpus` on 59 Wikipedia articles (6187 paragraphs, 42127 words), with dreaming.
  Training took 54 min and used at most 483 MB. Levels: L2=6755, L3=14445, L4=7429, L5=1566 clusters (L1 is cleared).
- Queries: `benchmark/queries.jsonl`, 118 paragraphs (2 per article, `tools_sample_paragraphs.py`) with 2 queries each:
  "keyword" (may reuse the words of the paragraph) and "paraphrase" (avoids the distinctive words).
  A sub-agent wrote the queries in a separate session without access to the code or the methods.
- Split: paragraphs with an even position in the sample are for tuning, odd ones for testing. Parameters were chosen on the
  tuning half, and the test half was evaluated once (`benchmark/results_tune.txt`, `benchmark/results_test.txt`).
- Tool: `eval_retrieval <brainfile> benchmark/queries.jsonl tune|test` (`src/eval_retrieval.cpp`, index in `include/retrieval.hpp`).

## Methods

| method | idea |
|---|---|
| bm25 | plain word search, the reference |
| bm25+cluster L(k,a) | query expansion with the k nearest words in the cluster space of level L |
| bm25+ppmi(k,a) | the same with PPMI co-occurrence vectors (control without dreaming) |
| vec cluster / vec ppmi | pure vector search: paragraph vector = idf weighted sum of word vectors |
| bm25+vec ...(l) | hybrid of BM25 and vector cosine |
| route cluster(R) | the clusters vote for articles (cluster sources), BM25 only inside the R best articles |
| route words(R) | the same vote, from the raw word/paragraph counts (control without dreaming) |

## Results (test half, 59 queries per type)

Keyword queries: BM25 already finds the right paragraph first in 96.6 % of the cases. No method is clearly better.

Paraphrase queries (R@1 = right paragraph first, R@10 = among the first 10, better/worse = queries with a better/worse
rank than BM25, p = two-sided sign test):

| method (chosen on the tuning half) | R@1 | R@10 | better/worse | p | ms/query |
|---|---|---|---|---|---|
| bm25 | 0.458 | 0.678 | - | - | 1.3 |
| bm25+cluster L4(k=3,a=0.3) | 0.424 | 0.695 | 5/15 | 0.041 | 5.0 |
| bm25+cluster L2(k=3,a=0.3) | 0.390 | 0.661 | 8/12 | 0.50 | 2.8 |
| bm25+ppmi(k=3,a=0.3) | 0.441 | 0.661 | 5/9 | 0.42 | 185 |
| bm25+vec cluster all(l=0.3) | 0.458 | 0.678 | 8/3 | 0.23 | 474 |
| bm25+vec cluster L2(l=0.3) | 0.458 | 0.678 | 9/5 | 0.42 | 102 |
| bm25+vec ppmi(l=0.3) | 0.458 | 0.678 | 7/1 | 0.07 | 408 |
| route cluster(R=10) | 0.407 | 0.644 | 14/4 | 0.031 | 12.7 |
| route words(R=10) | 0.407 | 0.610 | 12/5 | 0.14 | 1.4 |

On the tuning half the routing looked like a gain (R@10 0.763 -> 0.797). The control `route words` without clusters
was just as good there, and on the test half both routings lose at R@1 and R@10. (They improve more queries than they
worsen, but mostly at ranks beyond 10.)

## Result

In the current form, dreaming does not measurably improve retrieval:
- query expansion with clusters gets worse the more clusters are used,
- hybrid vector search is at best neutral and costs 100 to 2000 times the BM25 time,
- the only positive effect (article routing) comes from restricting the search to a few articles. Raw word statistics
  achieve the same without clusters.

## Cause

The clusters are not cross-document concepts. They are text fragments of single paragraphs:

| level | clusters | avg. signature words | avg. sources |
|---|---|---|---|
| L2 | 6755 | 9.8 | 1.00 |
| L3 | 14445 | 13.2 | 1.17 |
| L4 | 7429 | 17.4 | 1.24 |
| L5 | 1566 | 25.7 | 1.46 |

Example (L4): signature `An aerial vehicle can fly gaining support It`, content `used that is a or vehicle the intended
be to device flight`, 1 source. Overlapping attention windows of the same text share almost all content words, so they
are the most similar candidates and are merged first. The hierarchy rebuilds the paragraphs instead of abstracting across them.

## Also found and fixed

Dreaming was not deterministic (multi-threaded candidate collection, ties in the sort). Now it is, covered by `test_dream_determinism`.

## Possible next experiment

Hypothesis: if clusters only merge across different sources (or compare the contexts of words instead of overlapping
windows), the clusters become cross-document concepts, and these concepts help paraphrase queries.
Measurable beforehand without the benchmark: the average number of sources per cluster must rise clearly above 1.5.
Stop criterion: if `bm25+cluster` / `route cluster` do not beat their PPMI / word controls on the test half, dreaming
offers no advantage for retrieval.
