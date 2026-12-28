# Case reports: no article text in this repository

The PubMed Central open-access articles have mixed licenses (some CC BY-NC, some without derivative rights), so the
repository keeps no text of them, only identifiers, counts and hashes:

- `queries.sha256.tsv`: article file (PMC id), title length in tokens, SHA-256 of the title.
- `pairs.sha256.tsv`: kind, changed token, sentence lengths, SHA-256 of both sentences of every test pair.
- `SHA256SUMS`: SHA-256 of the original `pairs.tsv` and `queries.tsv`.
- `pairs_*.tsv`, `contrast_*.txt`, `coupling_*.txt`: results; they contain single tokens, no sentences.

To rebuild the texts, fetch the 300 articles listed in `queries.sha256.tsv` from PMC
(`tools_fetch_coupled_corpora.py cases`), run `tools_make_corpus_pairs.py <corpus>/train <corpus>` and compare
with `sha256sum -c SHA256SUMS`. A new search may return newer articles; only the listed PMC ids reproduce the run.
