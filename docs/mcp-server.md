# whai_mcp: WhAI as an MCP server

`whai_mcp` makes a WhAI brain usable as a knowledge source for agents over the
[Model Context Protocol](https://modelcontextprotocol.io). It searches the paragraphs of the trained sources and returns
them with exact provenance: source file, paragraph number, original text and SHA-256. It never writes text of its own.

Design and evaluation plan: [spec-mcp-server.md](spec-mcp-server.md), [benchmark/gate/plan.md](../benchmark/gate/plan.md).

## Build and run

Pure C++17, no dependencies beyond the WhAI build (no JSON library, no web server, no Python).

```bash
make whai_mcp
./whai_mcp <brainfile> [--corpus <dir>] [--sources <sources.tsv>] [--coupling-report <file>] [--clusters]
           [--tau T] [--h-max H] [--r-max R]
```

| option | meaning |
|---|---|
| `--corpus dir` | directory with the original source files. Without it, the paths stored in the brain at training time are used. |
| `--sources file` | titles and URLs: `sources.tsv` of `whai crawl-list`, or `file<TAB>url<TAB>title` |
| `--coupling-report file` | output of `tools_measure_coupling.py`; `brain_info` shows it |
| `--clusters` | also offer routing through the WhAI clusters (builds the cluster index at start) |
| `--tau`, `--h-max`, `--r-max` | parameters of the adaptive gate (defaults: see "Gate" below) |

The client starts `whai_mcp` as a subprocess and talks JSON-RPC on stdin / stdout, one message per line (the stdio
transport). Logs go to stderr. The server exits when stdin is closed. Example client configuration (Kiro, Claude
Desktop and others use the same shape):

```json
{
  "mcpServers": {
    "whai": {
      "command": "/path/to/whai/whai_mcp",
      "args": ["/path/to/medquad/brainO/brainfile", "--corpus", "/path/to/medquad/train",
               "--sources", "/path/to/medquad/sources.tsv"]
    }
  }
}
```

First deployment: MedQuAD (CC BY 4.0, 900 NIH focus pages with URLs, `tools_fetch_coupled_corpora.py medquad`, then
`whai train-corpus train` for the original-algorithm brain). Startup takes about 2 s and 240 MB of memory.

## Protocol

The server is dual-era:
- **Modern** clients (protocol 2026-07-28) send `io.modelcontextprotocol/protocolVersion` and `clientCapabilities` in
  the `_meta` of every request. There is no handshake; `server/discover` lists the supported versions. Results carry
  `resultType: "complete"` and the server info in `_meta`.
- **Legacy** clients (2025-11-25, 2025-06-18, 2025-03-26, 2024-11-05) open with `initialize`.

Methods: `server/discover`, `initialize`, `ping`, `tools/list`, `tools/call`. Notifications are accepted and never
answered. Batches are rejected (-32600). An unsupported modern version gives -32022 with the supported list.

## Tools

All tools are read-only (`readOnlyHint`), and every input schema is closed (`additionalProperties: false`). Invalid
arguments come back as tool execution errors (`isError: true`) with a message the model can act on. Results are
`structuredContent` plus the same JSON as text.

| tool | arguments | returns |
|---|---|---|
| `search` | `query` (1-2,000 bytes), `passages` (1-50, default 10), `sources` (1-50, default 10), `gate` (`adaptive` / `none` / `fixed`), `routes` (1-50, only with `fixed`), `routing` (`words`, or `clusters` with `--clusters`) | ranked `sources` (file, title, URL, routing score, inside the gate?), `passages` (rank, file, paragraph, text, verified, sha256, BM25 score, URL), the `gate` decision with its reason, candidate and total paragraphs, a note |
| `get_passage` | `file` (a file name, no path), `paragraph` (1-based), `context` (0-3) | the paragraph and its neighbors, each with text, verified flag and SHA-256 |
| `list_sources` | `offset`, `limit` (1-200) | total and one page of sources with title, URL and paragraph count |
| `brain_info` | none | sources, paragraphs, tokens, levels, clusters, brainfile name and SHA-256, gate parameters, coupling report |

**Provenance.** `paragraph` is the number of the paragraph in its source file under the training filter of
`whai train-corpus` (lines longer than 100 characters that contain a '.'). `verified: true` means the text was read
from the file and is identical in tokens to what the brain trained on. If the file is missing or has changed, the
server returns the trained tokens instead and says `verified: false`. `sha256` is the hash of the returned text.

**What it does not do.** The results are lexical matches. WhAI does not model negation or polarity
([coupling.md](coupling.md)): a passage that matches the query may confirm or contradict it. Every result carries this
note, and the server instructions tell the model to read and cite the passages.

## Gate

`search` first routes the query to sources (by the idf-weighted paragraph counts of the query words), then ranks the
paragraphs of the routed sources with BM25.
- `none`: BM25 over all paragraphs.
- `fixed`: the `routes` best sources.
- `adaptive`: no gate if the normalized entropy of the routing votes is above h_max (the votes disagree); otherwise
  the smallest number of sources that hold a vote share of at least τ, at most r_max.

The decision is part of every result (`gate.reason`). The default parameters are fixed by the pre-registered
evaluation below.

## Evaluation of the gate

See [benchmark/gate/plan.md](../benchmark/gate/plan.md) (pre-registered) and the results section below.

## Code layout

| file | layer |
|---|---|
| `mcp/json.hpp` | JSON value, parser and serializer (no WhAI code) |
| `mcp/server.hpp` | MCP protocol over stdio: JSON-RPC, versions, tool registry (no WhAI code) |
| `mcp/whai_tools.hpp` | the WhAI tools: argument validation and JSON conversion, the only file that uses both layers |
| `mcp/whai_mcp.cpp` | the binary: options, loading, stdio loop |
| `include/searchservice.hpp` | WhAI search service (no MCP code), also used by `eval_gate` |
| `include/sha256.hpp` | SHA-256 |

Tests: `test_mcp_json`, `test_mcp_server` (protocol with a dummy tool), `test_whai_mcp` (the tools in-process and the
binary over a pipe), `test_search_service` (gate, provenance, equivalence with `whai_search`, determinism).
Streamable HTTP is not implemented. If it is needed later, a small HTTP layer (for example
[Crow](https://crowcpp.org)) can call `mcp::Server::handleLine` unchanged.
