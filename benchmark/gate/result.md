# Adaptive gate: result of the pre-registered confirmation run

Plan: `plan.md` (commit 075ef9f), new queries: `queries_confirm2.tsv` (commit 81dea56), frozen parameters:
`frozen.md` (τ = 0.5, h_max = 0.8, commit 0d2aaf3), then one confirmation run (`confirm/`).

| corpus | n | A@1 bm25 | fixed3 | adaptive | MRR bm25 | adaptive | candidate share | gated |
|---|---|---|---|---|---|---|---|---|
| encyclopedia | 300 | 0.290 | 0.200 | 0.287 | 0.445 | 0.431 | 0.676 | 35% |
| MedQuAD | 632 | 0.850 | 0.859 | 0.856 | 0.896 | 0.901 | 0.024 | 99% |
| case reports | 150 | 0.967 | 0.960 | 0.967 | 0.977 | 0.977 | 0.194 | 83% |

| | hypothesis | discordant (better / worse) | p | Holm |
|---|---|---|---|---|
| H1a | encyclopedia: adaptive non-inferior to bm25 (margin 0.01) | 7 / 8, d = −0.003 | 0.30 | **not confirmed** |
| H1b | MedQuAD: non-inferior | 6 / 2, d = +0.006 | 0.0001 | holds |
| H1c | case reports: non-inferior | 0 / 0 | 0 | holds |
| H2 | encyclopedia: adaptive > fixed3 | 40 / 14 | 0.0003 | holds |

Pooled median candidate share: 0.028.

**Decision (as pre-registered): the default of `whai_mcp` stays `gate = none` (plain BM25).** H1a fails. On everyday
descriptions the adaptive gate is not shown to be at most 0.01 worse than BM25: the point estimate is −0.003, but
300 queries with 15 discordant ones cannot exclude a loss of 0.01. The adaptive gate stays available
(`gate: "adaptive"` per call, or `whai_mcp --gate adaptive`).

What the run does show:
- The adaptive gate repairs the fixed gate on everyday descriptions (+0.087 A@1, 40 better / 14 worse). It does this
  by not gating there: only 35% of these queries are gated.
- On specific queries (MedQuAD questions, article titles), it is as accurate as BM25 and scores only 2.4% (MedQuAD) or
  19% (case reports) of the paragraphs.
- Exploratory: no grid point beats BM25 by more than 0.009 A@1 on any confirmation set. The gate saves work; it does
  not find more.
- The new encyclopedia queries are harder than those of docs/medical.md (BM25 A@1 0.290 vs. 0.380).
