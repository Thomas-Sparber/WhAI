# Diagnosis: routing gate, collapse of the repaired brain, and the apple vectors

## Data and tools

- **Benchmark:** the 80 unseen apple texts against the 59 Wikipedia articles (`benchmark/apple_texts/`), with the brains
  `orig2_O_wiki59` (original), `orig2_Oi_wiki59` (original + index fix) and `lc_59_A4m2` (repaired). Also the apple
  corpus of section 1.5 of the README (`benchmark/apple/original.tsv`, `repaired.tsv`).
- **`diag_routing`** computes per query the *ungated* routing rank of the target article (where it stands in the vote
  before the "R best sources" cut), the final rank for R = 1, 3, 5, 10, 20, and features of the vote. It reproduces all
  1,200 stored ranks of `per_query/*.tsv` exactly.
- **`diag_wordvec`** decomposes the cosine of two cluster vectors by cluster, gives the raw co-occurrence weight and
  the PPMI cosine, and measures hubness (N_5).
- **`tools_diag_routing.py`** contains the analyses; raw output is in `benchmark/diagnosis/`.

**The sentinel.** `eval_retrieval` sets rank = 1000 when the target article is not among the returned hits. With
routing this happens exactly when the target is not among the R routed sources. A@1 and MRR therefore mix two things:
the gate (coverage) and the ranking.

## H1: sentinel artifact. Coverage vs. ranking quality

Coverage = share of texts whose target is among the R routed sources. The values marked "|cov" are measured on the
covered texts only. "Misses" counts the texts that are not at rank 1, and "sentinel" counts those of them at rank 1000.

| brain | method | R | coverage | A@1 | A@1 \| cov | MRR \| cov | nDCG \| cov | sentinel / misses |
|---|---|---|---|---|---|---|---|---|
| O | clusters | 1 | 0.738 | 0.738 | 1.000 | 1.000 | 1.000 | 21/21 |
| O | clusters | 3 | 0.950 | **0.825** | 0.868 | 0.925 | 0.945 | 4/14 |
| O | clusters | 10 | 1.000 | 0.787 | 0.787 | 0.856 | 0.891 | 0/17 |
| O | words | 1 | 0.800 | 0.800 | 1.000 | 1.000 | 1.000 | 16/16 |
| O | words | 3 | 0.900 | 0.762 | 0.847 | 0.919 | 0.940 | 8/19 |
| A4m2 | clusters | 1 | 0.487 | 0.487 | 1.000 | 1.000 | 1.000 | 41/41 |
| A4m2 | clusters | 3 | 0.662 | 0.650 | 0.981 | 0.987 | 0.991 | 27/28 |
| A4m2 | clusters | 10 | 0.863 | 0.738 | 0.855 | 0.916 | 0.937 | 11/21 |
| A4m2 | clusters | 20 | 0.950 | 0.762 | 0.803 | 0.872 | 0.903 | 4/19 |
| | BM25 | | 1.000 | 0.750 | | | | 0/20 |

(The rows for Oi and the other values of R are in `benchmark/diagnosis/h1.txt`.)

**Findings:**

- With R = 1, A@1 is exactly the routing accuracy, because inside a single source BM25 always ranks it first.
  - Raw word routing (0.800) beats BM25 (0.750) and the original clusters (0.738). The repaired clusters reach 0.487.
- With A4m2 the gate decides almost everything: at R = 3, 27 of 28 misses are the sentinel.
- The high A@1 | cov (0.981) is selection bias, because the covered texts are the easy ones. On exactly the same
  texts, BM25 reaches 0.830:

| brain, R | covered texts | routed A@1 | BM25 on the same texts | BM25 on the uncovered texts |
|---|---|---|---|---|
| O, R=3 | 76 | 0.868 | 0.776 | 0.250 (4 texts) |
| A4m2, R=3 | 53 | 0.981 | 0.830 | 0.593 (27 texts) |
| A4m2, R=10 | 69 | 0.855 | 0.812 | 0.364 (11 texts) |

  Routing does help the ranking on the covered texts (+4 to +15 points). For A4m2, the gate throws away texts that
  BM25 would get right.

**The sense accuracy is distorted.** `tools_analyze_apple_texts.py` counts "right Apple" when rank(right) < rank(other),
both from the gated ranking. With "other = 1000" this is automatically correct, and with both at 1000 it is
automatically wrong:

| brain | method | reported | both ranked | only right | only other | neither | routing decision (ungated) |
|---|---|---|---|---|---|---|---|
| O | route cluster R=3 | 0.887 | 41 | 35 | 4 | 0 | 0.812 |
| A4m2 | route cluster R=3 | **0.662** | 4 | 49 | 2 | **25** | **0.812** |
| A4m2 | route cluster R=10 | 0.825 | 22 | 47 | 6 | 5 | 0.812 |
| any brain | route words R=3 | 0.900 | 8 | 64 | 4 | 4 | 0.925 |
| | BM25 | 0.887 | 78 | 2 | 0 | 0 | |

- The reported gap between O and A4m2 (0.887 vs. 0.662) is an artifact of the gate: 25 texts with neither Apple in
  the result count as errors.
- The ungated routing decision (is the right Apple routed ahead of the other one?) is **0.812 for both brains**.
- Raw word routing decides better (0.925).
- **Correct reading:** report coverage@R and the ungated decision separately, and compare ranking quality only on
  the same texts.

## H2: the collapse of lc_59_A4m2

**23 of 80 texts** have a final rank of 1-3 with O and 1000 with A4m2 (R = 3). 21 of them are fruit texts. Means over
the 23:

| feature | O | A4m2 |
|---|---|---|
| ungated route rank of the target | 1.65 | 10.5 |
| query words that vote | 54.7 | 54.5 |
| sources per hit cluster | **1.2** | **16.7** |
| entropy of the vote (1 = uniform over all 59 articles) | 0.920 | 0.977 |
| share of the vote on the target (uniform: 0.017) | 0.074 | 0.025 |

**Three tests attribute the collapse** (coverage@3 over all 80 texts; route rank and coverage for the 23):

| variant | coverage@3 | sources per cluster | the 23: route rank | covered |
|---|---|---|---|---|
| O | 0.950 | 1.2 | 1.7 | 23 |
| O without case folding (`--exact-case`) | 0.863 | | 6.5 | 17 |
| O without single-source clusters (`--min-cluster-sources 2`) | 0.925 | 2.1 | 1.5 | 22 |
| A4m2 | 0.662 | 16.8 | 10.5 | 0 |
| A4m2 without case folding | 0.675 | | 13.1 | 5 |
| A4m2 + source IDF (vote × log(N/\|sources\|)) | 0.725 | 16.8 | 8.3 | 6 |
| A4m2, larger gate R = 5 / 10 / 20 | 0.750 / 0.863 / 0.950 | | | 7 / 15 / 20 |

- **Case folding is not the cause.** Both brains fold the same way, the same words vote, and turning folding off
  hurts O and does not repair A4m2.
- **The missing single-document clusters are not the cause either.** O without them stays at 0.925.
- **The cause is granularity: the clusters merged across documents are broad.** An A4m2 cluster that a query word
  hits belongs to 16.8 articles on average, so the vote is nearly uniform (entropy 0.977). Damping broad clusters
  (source IDF) helps only a little: the information about which article a broad cluster belongs to is gone after the
  merge.
- **R does not cause the collapse, it exposes it.** The target sits at route rank ~10, and a gate of R = 10-20 covers
  it again. But then routing barely selects anything (A@1 0.738-0.762, at BM25 level).

## H3: apple ↔ pie 0.013, apple ↔ laptop 0.581 (repaired)

**Decomposition** (`benchmark/diagnosis/h3/decomposition_*.txt`):

| apple ~ | co-occurrence (±5 window) | PPMI | repaired: cosine, main cluster | original: cosine |
|---|---|---|---|---|
| pie | 2.75 | 0.007 | 0.013; pie lies in `needs butter , flour` (41.1), where apple has 0.29 | 0.960 (one giant fruit cluster) |
| laptop | **28.0** | 0.133 | 0.581; 0.464 of it from the single cluster `shows better camera` (apple 25.5) | 0.271 |

- **The asymmetry is in the corpus.** "the apple laptop" is a fixed noun phrase of the generator. Pie mostly stands in
  "The pie needs butter, flour and sugar.", a sentence without apple. Co-occurrence and PPMI show the same order as
  the clusters. The repair amplifies the signal; it does not create it.
- **No hubness.** In the repaired brain *apple* is an anti-hub (N_5 = 0, rank 113 of 113). The hubs are words that
  occur in only one cluster (`needs`, `butter`, `green`).
- **Function-word gravity is real, but it affects merging, not the word cosine.** 87% (repaired) and 100% (original)
  of apple's vector mass lies in clusters whose content is more than half function tokens (1-character tokens and the
  30 most frequent words).

**Test: separate damping of syntactic tokens before the repair.** New option `--syntactic-weight W`: punctuation and
closed-class words (`Brain::syntacticTokenSet`, test `test_syntactic_tokens`) get weight W in the merge similarity. Unlike
`--stopword-df`, the set does not depend on the corpus: *apple* stays a content word. Apple corpus, 3 seeds; fruit = pie,
juice, tree, orchard, blossom, cinnamon, frost; technology = iphone, laptop, software, keynote, chip, computer, device:

| variant | apple~pie | apple~laptop | apple~fruit | apple~tech | balance | separation (within - across) |
|---|---|---|---|---|---|---|
| original | 0.979 | 0.166 | 0.978 | 0.169 | 0.856 | 0.854 [0.76-0.96] |
| V1 A4m2 (df > 0.2 stopwords, stripped) | 0.068 | 0.343 | 0.382 | 0.207 | 0.639 | 0.289 [0.28-0.30] |
| V2 no stopwords | 0.092 | 0.244 | 0.247 | 0.249 | 0.495 | 0.125 [0.11-0.14] |
| V3 syntactic tokens weight 0 | 0.099 | 0.304 | 0.237 | 0.270 | 0.467 | 0.122 [0.11-0.14] |
| V4 syntactic tokens weight 0.3 | 0.092 | 0.286 | 0.237 | 0.255 | 0.482 | 0.122 [0.10-0.15] |
| V5 A4m2 + syntactic weight 0 | 0.068 | 0.343 | 0.382 | 0.207 | 0.639 | 0.289 |
| PPMI (reference) | 0.008 | 0.108 | 0.080 | 0.122 | 0.396 | 0.105 |

(balance = apple~fruit / (apple~fruit + apple~tech); 0.5 = both senses equally present. The cross-sense cosine is ≈ 0
in every variant.)

- **Damping only the syntactic tokens has no measurable effect.** Separation is 0.125 → 0.122, within the spread
  across seeds. With A4m2 it changes nothing at all (V5 = V1 in every value). 15 of the 18 syntactic tokens are df
  stopwords already, and damping the other three (`,`, `are`, `also`) changes no merge.
- **The df stopwords matter (V1 vs. V2), but because of the topic words, not the syntactic tokens.** They remove
  *apple* itself from the merge similarity. That makes the concepts more coherent (separation 0.289 vs. 0.125) and the
  vector of *apple* lean towards fruit (balance 0.639). Without them, *apple* sits evenly between both senses (0.495).
- **apple~pie < apple~laptop in every variant and in PPMI:** no weighting reverses what the co-occurrences say.
- **The original reaches the highest separation** (0.854), but only through one giant cluster per sense, and the sense
  that is read first wins (see [senses.md](senses.md)).

## Which cause explains the gap to BM25?

A@1 of route cluster (R=3) minus BM25, in texts (80):

| brain | net | through the gate (target not routed, BM25 right) | inside the routed sources |
|---|---|---|---|
| O | **+6** | -1 | +7 / -0 |
| Oi | +4 | -0 | +4 / -0 |
| A4m2 | **-8** | **-16** | +8 / -0 |

- **H1/H2 explain the whole negative gap.** The gap of the repaired brain to BM25 comes entirely from the gate. The
  gate lets through too few targets because the broad clusters merged across documents (H2) flatten the vote. Inside
  the routed sources routing is better than BM25 for every brain.
- **H3 explains no part of the retrieval gap.** The apple ↔ laptop asymmetry is in the data, and damping syntactic
  tokens has no measurable effect.

## The limit of purely statistical sense separation

Two of the 80 texts beat every method and every brain (BM25, words, clusters, gated and ungated):

- "Apple bobbing is a Halloween game where players try to grab a floating one with their teeth. …"
- "Apple wood burns slowly with a sweet aroma, which makes it a favourite for smoking cheese and bacon. …"

Here the sense does not come from co-occurring topic words. It comes from composition:
- *apple wood* is a compound in which *apple* modifies *wood*,
- *a floating one* refers back to the apple,
- knowing that one bobs for real apples is world knowledge.

The statistics give *apple* one type vector, whose mixture of senses is set by corpus frequency and, in the original,
by the reading order. A text can only shift it with words that also occur in the training text of that sense, and
*bobbing*, *wood* and *smoking* do not occur in the Wikipedia fruit article. Every method in this study (BM25, PPMI and
clusters alike) treats a text as a bag of words. None of them can tell that *apple* in "apple wood" is the same
subject as in "apple tree".

In numbers:
- Word sense separation on 28 Wikipedia words: PPMI 0.823, cluster vectors 0.79-0.84, paragraph space 0.894.
- The routing decision between the two Apples: 0.81 (clusters) to 0.93 (raw words).

Beyond that, a representation is needed that builds the meaning of a phrase from its parts: at least word order and
modifier-head relations (*apple wood* ≠ *wood apple*), and coreference (*one* = *apple*). Co-occurrence counts over a
window, and any merging of them, do not contain this information.
