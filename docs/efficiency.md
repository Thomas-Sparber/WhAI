# Efficiency at equal quality: clusters vs. statistics

## Hypothesis

Routing through cluster sources reaches the quality of PPMI vector search on tasks with a vocabulary mismatch, at a
much lower query latency and index size. Earlier evaluations had shown cluster routing at 3-20 ms per query and PPMI
vector search at 400-1500 ms. That comparison was not fair: the PPMI index was partly built during the first query,
and a PPMI method of comparable cost (one centroid per article) was missing.

## Setup

`eval_efficiency <brainfile> <queries>` (`src/eval_efficiency.cpp`):
- Every method has its own build phase, timed separately.
- The index size counts the stored entries x 8 bytes, without container overhead.
- The query latency is measured per query, single-threaded, with the build excluded.

| method | idea |
|---|---|
| bm25 | BM25 over paragraphs |
| ppmi expansion (k=10) | BM25 + 10 PPMI neighbors per query word |
| ppmi vectors + bm25 | PPMI paragraph vectors (hybrid) |
| ppmi routing (centroids) | one PPMI centroid per article, cosine with the query vector |
| word routing (raw counts) | the paragraph counts of the query words vote for their articles (no extra index) |
| cluster routing | the clusters of the query words vote for their sources |
| cluster vectors + bm25 | cluster paragraph vectors (hybrid) |

Data: the synthetic retrieval corpus (other vocabulary, concept@20) and all 59 Wikipedia articles with the 177
article queries (A@1, A@3). Raw output: `benchmark/efficiency/`.

## Results

Wikipedia, 59 articles, original dreaming (the cluster variant with the best routing; A4m2 and AT4m2 need 11-12 ms and
reach A@1 0.853):

| method | build | index | latency p50 | A@1 | A@3 |
|---|---|---|---|---|---|
| bm25 | 0.08 s | 4.7 MB | 2.8 ms | 0.859 | 0.983 |
| **word routing (raw counts)** | (part of the statistics) | 7.8 MB | **0.57 ms** | **0.881** | 0.949 |
| cluster routing | 0.27 s + 54 min dreaming | 11.3 MB | 3.4 ms | 0.876 | 0.955 |
| ppmi routing (centroids) | 46 s | 42.4 MB | 7.1 ms | 0.864 | 0.994 |
| ppmi vectors + bm25 | 46 s | 528 MB | 345 ms | 0.870 | 0.989 |
| cluster vectors + bm25 | 89 s | 736 MB | 312 ms | 0.876 | 0.994 |

Synthetic, other vocabulary, A4m2 (concept@20, chance 0.048):

| method | latency p50 | index | concept@20 |
|---|---|---|---|
| bm25 | 0.23 ms | 0.3 MB | 0.047 |
| word routing (raw counts) | 0.45 ms | 0.5 MB | 0.088 |
| **cluster routing** | 0.48 ms | 0.5 MB | **1.000** |
| **ppmi routing (centroids)** | 0.48 ms | 0.5 MB | **1.000** |
| ppmi vectors + bm25 | 0.92 ms | 1.1 MB | 1.000 |
| cluster vectors + bm25 | 1.81 ms | 1.5 MB | 0.997 |

![efficiency](figures/efficiency.png)

## Result

The hypothesis is not confirmed.
- **Wikipedia:** routing by raw word counts is the best method. It has the highest A@1 (0.881), is about 6 times faster
  than cluster routing (0.57 vs. 3.4 ms), and needs no extra build. The large latency gap from earlier evaluations
  (milliseconds vs. hundreds of milliseconds) separates *routing* from *paragraph vector search*, not clusters from
  statistics.
- **Vocabulary mismatch (synthetic):** this is the task where routing by raw words fails (0.088). Cluster routing solves
  it (1.0), and so does a PPMI routing over article centroids, at the same latency and the same index size.
- **Training cost:** the clusters need the dreaming (2.5 s on the synthetic corpus, 54 min for 59 Wikipedia articles
  with the original dreaming, 2.5 min with the repaired A4m2). The PPMI centroids need 31 ms and 46 s.

So routing is efficient, but this is a property of routing at the article level, not of the dreaming. Where concept
knowledge is needed, PPMI centroids provide it just as fast and as small.
