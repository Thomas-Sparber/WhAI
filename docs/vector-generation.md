# Using the vector space for generation

This document describes how `whai generate` uses the vector space and the statistics of the brain,
which hypotheses were tested, and the measured results. All numbers can be reproduced with the tools below.

## Starting point

The old `Brain::generate()` worked like a bigram model:

- vector of a word = one dimension per cluster (`frequency * percentage` of the word in the cluster content)
- next word candidates = `nextWords[(currentWord -> next)]` of every active cluster, weighted with the activation
- context = `0.8 * old activation + new activation`; this only re-weights clusters, it never adds candidates

The candidates always came from the direct successors of the current word. The vector space only
re-weighted them.

## New components

| File | Purpose |
|---|---|
| `include/brain.hpp` | Exact statistics: word counts, bigrams, trigrams, co-occurrences (window +-5, weight 1/distance), documents (one per training call / paragraph) with their token sequences. Brainfile format `BRN7`. |
| `include/vectorspace.hpp` | Word vectors from PPMI of the co-occurrences, dimensions weighted with idf^2, L2 normalized, inverted index for sparse queries. Every dimension is a real word, so every similarity is explainable. |
| `include/topicmodel.hpp` | Retrieval topic model: the context is matched against all training paragraphs (TF-IDF), the best documents define `P_topic(w)`. The prompt is an anchor with a fixed weight. |
| `include/nextwordpredictor.hpp` | Next word distribution: Witten-Bell interpolated trigram -> bigram -> (vector space neighbors, unigram), optionally multiplied with `(P_topic(w) / P_unigram(w))^beta`, optionally mixed with n-grams of the retrieved documents. The legacy cluster vectors/bigrams are available as an option for comparison. |
| `include/generator.hpp` | Sampling (temperature, top-k, top-p, repetition penalty), deterministic random seed, explanation per token (bigram share, topic factor, context word with the highest PMI, source of the contributing document). |
| `src/eval_nextword.cpp` | Next word evaluation on held-out paragraphs: top-1, top-5, MRR, perplexity (calibrated unigram mixture), coverage. |
| `src/eval_generation.cpp` | Evaluation of generated text: on-topic share, seen-trigram share, longest copied span, distinct-2, sentence ends. |
| `tools_fetch_corpus.sh`, `corpus_titles.txt` | Fixed list of 59 English Wikipedia articles (plain text via the API) for reproducible experiments. |
| `tools_gen_synthetic_corpus.py` | Synthetic corpus with known topics (fixed seed). |

## Usage

    ./tools_fetch_corpus.sh                         # once, writes corpus/*.txt
    ./whai train-corpus corpus --stats-only         # ~7 s, only statistics (no clusters)
    ./whai train-corpus corpus                      # with clusters and dreaming (slow)
    ./whai generate "Isaac Newton" --seed 3 --length 40 --explain

    make eval_nextword eval_generation
    NODREAM=1 ./eval_nextword corpus 59 8 3000 dev  # dev split for tuning, "test" for final numbers
    ./eval_generation corpus 59 60 30
    PRESETS="name:wb=1,order=3,docs=1,beta=0.5;..." ./eval_generation   # sweep without recompiling

## Hypotheses and results

The corpus is 59 Wikipedia articles with 545k tokens. Every 8th paragraph is held out. Tuning used the dev positions,
and the final numbers are reported on the test positions.

### H1: the cluster vectors carry useful information for prediction

Not confirmed in the current form. On 16 articles (dev, 1500 positions):

| predictor | top-1 | perplexity |
|---|---|---|
| cluster bigram (old `getNextVotes`) | 0.079 | 663 |
| exact word bigram | 0.165 | 396 |

During dreaming, clusters merge the successor tables of many words. This loses the information about which
word follows which. Training with dreaming also takes about 6 minutes for 16 articles. The statistics alone
take about 7 seconds for 59 articles.

### H2: PPMI co-occurrence vectors give better word similarity than cluster vectors

Confirmed on synthetic data. Neighbor purity (5 nearest content words from the same topic) is 0.96.
The idf weighting of the dimensions was necessary, because without it function words dominated (0.58).

### H3: the context vector improves next word prediction

- Cosine or mean PMI of a ±5 word window: small effect (perplexity 419 -> 396), and the cosine variant is slow.
- Document retrieval (TF-IDF over paragraphs, `P_topic/P_unigram` with beta 0.5): 419 -> 351 (-16 %).
- Combined with the Witten-Bell trigram: 345 (-18 %).
- An evaluation pitfall: with only 8 context words the topic signal is almost invisible. The evaluation uses 64 words.

### H4: the topic steers generation

Partly confirmed, and it needed one fix. Without an anchor the topic drifts with the generated words
(feedback loop): the on-topic share went from 0.62 to 0.58. With the prompt as an anchor in the retrieval
(weight 10) it rose to 0.79 for the bigram.

### H5: a trigram improves local grammar

Confirmed. The seen-trigram share rose from 0.63 to 0.92. The trigram also copies long spans
(longest copied span 21 tokens) and drifts into other articles. The `trigramWeight` setting (scales the
Witten-Bell weight) gives a trade-off curve:

| config (beta 0.5, anchor 10) | on-topic | trigrams | copy | distinct2 |
|---|---|---|---|---|
| bigram, no topic (reference) | 0.62 | 0.63 | 9.4 | 0.96 |
| bigram + topic | 0.82 | 0.57 | 8.0 | 0.95 |
| trigram, weight 0.3 | 0.78 | 0.71 | 10.7 | 0.96 |
| **trigram, weight 0.5 (default)** | **0.74** | **0.78** | **13.0** | **0.96** |
| trigram, weight 1.0 | 0.69 | 0.90 | 18.9 | 0.98 |

### H6: n-grams of the retrieved documents give topical and grammatical text (retrieval LM)

Partly confirmed. The seen-trigram share rose to 0.96, but the copy length rose to 27 of 30 tokens, which means
the text is copied almost verbatim. Perplexity: 387 -> 368 without the topic factor; combined with the topic factor
there is no gain. It is not used by default (`wRetrieved = 0`).

### H7: vector space neighbors smooth unseen transitions

Coverage of the target word rose from 0.67 to 0.77, and perplexity improved slightly (387 -> 383). Each prediction
costs 10 to 20 times more time. It is not used by default (`wNeighbors = 0`).

## Final numbers

Next word prediction, **test** positions (not used for tuning), 59 articles, 3000 positions:

| predictor | top-1 | top-5 | perplexity |
|---|---|---|---|
| unigram | 0.063 | 0.230 | 1106 |
| exact bigram | 0.180 | 0.335 | 394 |
| trigram Witten-Bell | 0.193 | 0.356 | 372 |
| bigram + document topic | 0.176 | 0.335 | 338 |
| trigram + document topic | 0.183 | 0.355 | 336 |
| generator default | 0.182 | 0.348 | 342 |

Generation, compared with the old `Brain::generate()` (16 articles, which were trained with clusters and dreaming; 40 prompts x 3 seeds).
The old generator only accepts one seed word, so it got the last prompt word:

| config | on-topic | trigrams | copy | distinct2 |
|---|---|---|---|---|
| old `generate()` (cluster bigram) | 0.39 | 0.76 | 11.1 | 0.95 |
| bigram, no topic | 0.68 | 0.45 | 6.0 | 0.98 |
| new default | 0.69 | 0.75 | 10.7 | 0.98 |

## Bugs found on the way

- `Brain::load` added the empty word (index 0) a second time, which shifted all word indices by 1 after loading.
  The same bug existed for sources. Both are covered by `test_brain_statistics`.
- `Makefile`: `DEPS` used the undefined `$(TEST_DIR)`, so header changes did not rebuild tests and tools.
- Dreaming was not deterministic: merge candidates are collected by several OpenMP threads, but they were sorted by score
  only, and the pair order (c1, c2) depended on the thread. The same text gave different clusters (1672 vs 1676 on 3 articles).
  Candidates are now normalized (c1 < c2), compared in a fixed direction and totally ordered. `test_dream_determinism`
  fails with the old code and passes with the new code.
- `whai train-corpus` calls `cleanup()` after every file. Replaced clusters otherwise stayed in memory until the end
  (about +0.09 GB per article). The result is bit-identical (checked by a fingerprint of all levels).

## Open points / next steps

- Clusters as word classes: build the clusters over PPMI vectors instead of successor tables, then use a class
  bigram as the lower order of the Witten-Bell model.
- Make the dreaming phase optional or incremental. It accounts for most of the training time.
- A sentence plan or beam search over the topic score, so that sentences end in a sensible way.
- A copy limit: penalize a candidate when the last n tokens plus the candidate occur verbatim in the training data.
