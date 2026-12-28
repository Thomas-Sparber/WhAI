# Spec sketch: WhAI MCP server with an adaptive routing gate

Status: implemented as `whai_mcp` ([mcp-server.md](mcp-server.md)); the gate was evaluated as planned
([benchmark/gate/result.md](../benchmark/gate/result.md)). Follows from the conclusion of [coupling.md](coupling.md).

Decisions after the draft: pure C++ (option B below, with an own JSON parser and the MCP layer in `mcp/`, separate from
the WhAI code), stdio only (no web server needed; Crow is an option if Streamable HTTP is ever needed), the brains of
the original algorithm, MedQuAD as the first deployment, new encyclopedia queries from agent sessions. The server
speaks both the 2026-07-28 protocol (per-request `_meta`, `server/discover`) and the `initialize` handshake of earlier
versions. The draft below is kept as written.

## 1 Goal

Make the parts of WhAI that held up in every test usable as a knowledge source for agents: BM25 over the stored
paragraphs, raw word routing to sources, and exact provenance. Every answer is a list of real source paragraphs with
their origin. The server never writes text of its own.

Second goal: replace the fixed routing gate (R = 3 sources) with an adaptive gate. The fixed gate is the measured
bottleneck: on everyday-language queries, coverage@3 is 0.39-0.42 and A@1 falls below BM25 (0.307 vs. 0.380).

## 2 Non-goals

- No polarity, negation or truth judgments. A hit means lexical match, not "the source confirms the query"
  ([coupling.md](coupling.md): real corpora carry no measurable polarity coupling).
- No text generation, no summaries, no cluster-based explanations.
- No crawling through the server. The crawler stays a separate offline step (`whai crawl-list`, `whai extract`).
- No medical product. The medical corpora are only test data.

## 3 Architecture

```
agent (MCP client)
   │  MCP over stdio (JSON-RPC)
   ▼
whai-mcp  (thin wrapper: protocol, schemas, input validation)
   │  line-delimited JSON over a pipe, one request per line
   ▼
whai_serve  (C++, long-lived: loads the brain once, RetrievalIndex, word routing, gate, passage lookup)
   │
   ▼
brainfile + corpus directory (original paragraphs) + optional sources.tsv (URL, title) + optional coupling report
```

**whai_serve** reuses the code of `whai_search` (query tokenization, word routing, gated BM25, paragraph numbering,
original-text lookup). The difference: the brain and the index are built once at start, then requests are answered
from memory. The words method needs only the word → document counts, so a stats-only brain
(`whai train-corpus --stats-only`) should be enough and no dreaming is needed. To verify: `getWordDocuments()` is
filled in stats-only mode.

**Choice of the wrapper (open question 1):**

| option | for | against |
|---|---|---|
| A: Python wrapper with the official MCP SDK, C++ backend over a pipe (recommended) | the SDK keeps up with protocol changes; the C++ part stays a plain request/response loop that is easy to test | two processes, one Python dependency |
| B: MCP implemented directly in C++ | one binary | needs a JSON library (the repo has none) and protocol maintenance in C++ |

## 4 Tools

All tools are read-only.

### `search`

Input:

| field | type | default | bounds |
|---|---|---|---|
| `query` | string | required | 1-2,000 characters |
| `passages` | int | 10 | 1-50 |
| `gate` | `"adaptive"` \| `"none"` \| int R | `"adaptive"` | R in 1-50 |

Output:
- `sources`: ranked list of `{file, title, url, routing_score}`.
- `passages`: ranked list of `{file, paragraph, text, bm25_score, sha256, url}`.
  - `paragraph` is the number of the paragraph in the source file.
  - `text` is the original paragraph, read from the corpus file.
  - `sha256` is the hash of `text`.
- `gate`: `{mode, R, entropy_norm, top_share, reason}`, for example `reason: "votes spread (H = 0.93 > h_max), no gate"`.
  The decision is traceable like everything else.

### `get_passage`

Input: `{file, paragraph, context = 0..3}`.

Output: the paragraph and its neighbors, each with its hash. An agent can then cite exactly and read the
surroundings.

### `list_sources`

Input: `{offset, limit ≤ 200}`.

Output: files with title, URL and paragraph count.

### `brain_info`

Output:
- corpus size: sources, paragraphs, tokens;
- brainfile hash and build commit;
- the coupling report of `tools_measure_coupling.py`, if present: order-dependent MI and DiD;
- a fixed note: "results are lexical matches; polarity is not modeled".

Errors are MCP errors with a clear message (unknown file, paragraph out of range, query too long). An empty result is
not an error.

## 5 Adaptive gate

**Signal:** word routing already produces a vote distribution over sources. `diag_routing` writes its normalized
entropy (`entropy_norm`).

**Rule family:** two parameters, both fitted on a tune split.
1. Sort the sources by vote. R = the smallest number of sources whose cumulative vote share reaches τ.
2. If `entropy_norm > h_max`, use no gate: plain BM25 over all paragraphs.
3. Clamp R to [1, R_max]. R_max = 20 is fixed in advance.

**Comparison arms:** BM25 (no gate), fixed R = 3 (today), adaptive.

**Feasibility (exploratory).** These numbers come from the existing `benchmark/coupling/routing/*.tsv` files. They
are confirmation data of the earlier tests and must not be used to fit τ or h_max.

| corpus | BM25 A@1 | fixed R=3 words | oracle (best R per query, incl. no gate) | P(entropy of covered < uncovered query), words |
|---|---|---|---|---|
| encyclopedia | 0.380 | 0.260 | 0.557 | 0.61 |
| MedQuAD | 0.850 | 0.859 | 0.926 | 0.75 |
| case reports | 0.963 | 0.950 | 0.980 | 0.82 |

The oracle is an upper bound that no real rule reaches. The entropy predicts coverage well on specific queries
(0.75-0.82). On everyday-language queries it predicts coverage only weakly (0.61). Realistically, the gate can avoid
the loss on the encyclopedia by falling back to BM25 there, and it can save search cost on specific queries. A clear
gain over BM25 is not expected.

## 6 Evaluation plan (to pre-register before the confirmation run)

The format follows `benchmark/medical/confirmatory_plan.md`.

**Data:**
- **Tune:** fit τ and h_max on a grid of at most 5 x 5 values.
  - encyclopedia: the exploratory queries of [medical.md](medical.md);
  - MedQuAD: a second 1-in-6 sample of the questions (offset 3, disjoint from `queries_sample.tsv`);
  - case reports: 150 of the 300 titles.
- **Confirm:** run once, with the parameters frozen.
  - encyclopedia: **new** queries (the 300 confirmation queries have already been seen with the fixed gate);
  - MedQuAD: the existing 632 questions;
  - case reports: the other 150 titles.

**Primary endpoint:** A@1 (target source ranked first), per corpus.

**Hypotheses, one-sided paired tests (McNemar), Holm-corrected over the three corpora, α = 0.05:**
- H1 (non-inferiority): adaptive ≥ BM25 − 0.01 on every corpus.
- H2: adaptive > fixed R = 3 on the encyclopedia.

**Secondary endpoints:**
- MRR;
- search cost: paragraphs scored per query, relative to BM25;
- latency p50 / p95 per query in `whai_serve`.

**Success:** H1 holds on all three corpora, and the median search cost is below BM25. Otherwise the server ships with
`gate = "none"` as the default, and the result is documented as negative.

## 7 Tests (TDD)

- **Gate unit tests:** a distribution with one dominant source gives R = 1. A uniform distribution gives no gate. τ
  and the clamp to R_max behave at their edges.
- **Provenance tests:** for every returned passage, `text` equals the n-th paragraph of the file under the same filter
  as `train-corpus`, and `sha256` matches.
- **Equivalence test:** with `gate = 3` and the words method, `whai_serve` returns the same ranking as
  `whai_search --method words --routes 3` on a fixed corpus (the apple corpus and a small medical sample).
- **Protocol tests:** JSON round-trip of every tool; input bounds (empty query, query too long, R = 0, unknown file).
- **MCP integration test:** the SDK client starts the server over stdio and calls each tool.
- **Determinism:** the same request on the same brain gives a byte-identical response.

## 8 Security and operation

- Local stdio only. No network listener, no network access at query time.
- Read-only on the brain and the corpus directory. Paths come only from the start configuration. Request fields name
  files only by their basename, and the server checks them against the source list (no path traversal).
- Bounds on query length and result size (section 4). Queries are not logged by default.
- Memory: the brain is loaded once. For scale: the original-algorithm brain of the 300 case reports takes 475 MB RSS
  in `diag_routing`. A stats-only brain should be smaller (to measure).

## 9 Milestones

1. `whai_serve` with `search` (words method + fixed / no gate), `get_passage`, `brain_info`, plus the equivalence and
   provenance tests.
2. MCP wrapper with all four tools, plus the integration test.
3. Adaptive gate, the tune run, and the pre-registration committed before the confirmation run.
4. Confirmation run, documented in `docs/` (positive or negative), and the default chosen from it.

## 10 Open questions

1. Wrapper: Python SDK + C++ backend (recommended) or pure C++?
2. Brain for the server: stats-only (smaller, no dreaming) or the original algorithm (clusters also possible as a
   routing method)? The data favor stats-only. Clusters gave no gain over raw words.
3. Which corpus should be the first real deployment, and does it have a `sources.tsv` with URLs?
4. New encyclopedia confirmation queries: written as in medical.md by agent sessions without access to the methods,
   or by you?
