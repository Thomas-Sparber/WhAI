# Confirmatory test (fixed before the new queries exist)

Exploratory finding on `queries.tsv` (297 queries, 2026-12-27): cluster expansion on level 2
(`bm25+cluster L2(k=3,a=0.3)`) puts the right disease into the top 10 more often than BM25 and than every PPMI
expansion, mainly for queries in everyday language. Brains A4m2 (10 better / 0 worse than PPMI on patient queries,
p = 0.002) and Oi (11 / 2, p = 0.022). This was found among about 24 comparisons, so it can be chance.

## Data

`queries_confirm.tsv`: new queries written by a new independent session without access to the code, the corpus or the
first query set. Only patient-style descriptions in everyday language, 3 per disease, all 100 diseases. The brains,
the corpus and all parameters stay exactly as they are (no retraining, no tuning).

## Hypotheses (all on disease@10, paired sign test, two-sided)

| | brain | method | against |
|---|---|---|---|
| H1 | A4m2 | bm25+cluster L2(k=3,a=0.3) | bm25 |
| H2 | A4m2 | bm25+cluster L2(k=3,a=0.3) | bm25+ppmi(k=3,a=0.3) |
| H3 | Oi | bm25+cluster L2(k=3,a=0.3) | bm25 |
| H4 | Oi | bm25+cluster L2(k=3,a=0.3) | bm25+ppmi(k=3,a=0.3) |

Significance level with Bonferroni correction for 4 tests: p < 0.0125. A hypothesis is confirmed only if the
difference has the predicted sign (cluster better) and p < 0.0125.

Everything else (brain O, @1, @5, MRR, other methods) is exploratory and reported as such.
