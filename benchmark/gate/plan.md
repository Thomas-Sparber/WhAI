# Adaptive routing gate: pre-registered plan

Written and committed before the tune run and before the new encyclopedia queries exist.
Spec: [docs/spec-mcp-server.md](../../docs/spec-mcp-server.md), implementation: `include/searchservice.hpp`,
evaluation: `src/eval_gate.cpp`, analysis: `tools_analyze_gate.py`.

## Brains and corpora (unchanged, no retraining)

| corpus | brain (original algorithm, commit 941db8a behavior) | target of a query |
|---|---|---|
| encyclopedia | `whai-exp/med/O/brainfile` (Wikipedia + MedlinePlus, 100 diseases) | the disease (either of its 2 pages, `--group`) |
| MedQuAD | `whai-exp/coupling/medquad/brainO/brainfile` (900 focus files) | the focus file of the question |
| case reports | `whai-exp/coupling/cases/brainO/brainfile` (300 PMC articles) | the article of the title |

Routing: raw words of the brain (`Routing::Words`). Passages: BM25 over the allowed paragraphs.

## Arms

- **bm25**: no gate, BM25 over all paragraphs.
- **fixed3**: the 3 best routed sources (today's whai_search default).
- **adaptive(τ, h_max)**: no gate if the normalized vote entropy is above h_max, otherwise the smallest number of
  sources holding a vote share ≥ τ, at most r_max = 20.

## Data split

| corpus | tune | confirm |
|---|---|---|
| encyclopedia | `benchmark/medical/queries.tsv` (297, exploratory set of medical.md) | **new** queries from new agent sessions: 3 per disease, everyday language, disease not named (`queries_confirm2.tsv`) |
| MedQuAD | questions at lines 3, 9, 15, ... of `queries.tsv` (every 6th, offset 3) | `queries_sample.tsv` (every 6th, offset 0; 632) |
| case reports | titles at even lines (0, 2, ...) of `queries.tsv` | titles at odd lines (1, 3, ...) |

The confirm sets of MedQuAD and the case reports were used before with BM25 and the fixed gate (docs/coupling.md),
never with the adaptive gate. They are not used for tuning.

## Tuning (on the tune sets only)

Grid: τ ∈ {0.1, 0.2, 0.3, 0.5, 0.7} × h_max ∈ {0.6, 0.7, 0.8, 0.9, 1.01} (1.01 = never fall back), r_max = 20.

Selection rule: the grid point with the largest **minimum over the three corpora of (A@1 adaptive − A@1 bm25)**.
Ties (within 0.001): the lower mean share of candidate paragraphs (candidates / all paragraphs), then the first point
in grid order. The chosen τ and h_max are committed (`benchmark/gate/frozen.md`) before the confirmation run.

## Endpoints

- **Primary:** A@1 per corpus: the source (encyclopedia: the disease) of the best passage is the target.
- **Secondary:** MRR (rank among the distinct sources of the first 100 passages, 1000 = not found), share of candidate
  paragraphs, share of gated queries.

## Hypotheses (confirm sets, frozen parameters)

| | corpus | claim | test |
|---|---|---|---|
| H1a | encyclopedia | adaptive is non-inferior to bm25, margin 0.01 | one-sided, paired: z = (d + 0.01) / se, d = (b − c) / n, se² = ((b + c) / n − d²) / n |
| H1b | MedQuAD | same | same |
| H1c | case reports | same | same |
| H2 | encyclopedia | adaptive > fixed3 | exact one-sided McNemar (binomial on the discordant queries) |

b, c: queries where only adaptive / only the comparator has the target at rank 1. If b + c = 0, the non-inferiority
p-value is 0 (d = 0 > −0.01). Holm correction over the four hypotheses, family-wise α = 0.05.

## Decision

The adaptive gate becomes the default of `whai_mcp` if H1a, H1b, H1c and H2 all hold **and** the pooled median share
of candidate paragraphs over all confirm queries is below 1 (it narrows the search for at least half of the queries).
Otherwise the default is `gate = none` (plain BM25), and the result is documented as negative. Everything else
(per-kind results, clusters routing, other grid points on the confirm sets) is exploratory and reported as such.
