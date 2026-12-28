# Reality check: coupling, routing and polarity

## Question

[docs/contrast.md](contrast.md) showed that WhAI separates "has fever" from "has no fever" over epochs, but only in a
synthetic corpus where a claim is always followed by a matching consequence. On encyclopedia text the separation was
a frequency artifact. This check asks three things:

1. How strongly are statement and consequence coupled in real corpora, measured on the raw text **before** any
   training? Does a strongly coupled real corpus show the epoch-2 separation that the encyclopedia text lacks?
2. From which coupling level on does a signal appear, and where is the hard limit?
3. Routing (which source?) and polarity (which statement?) are separate abilities. How reliable is each?

Rules as in contrast.md: no lists of negation words in any learning mechanism, no part-of-speech rules, no blackbox
models. The negation tokens (`not`, `no`, `never`, `without`) are used only to **build the test pairs and to measure**.

## Corpora

| corpus | content | size | why |
|---|---|---|---|
| encyclopedia | Wikipedia + MedlinePlus, 100 diseases (the corpus of [docs/medical.md](medical.md)) | 8,686 paragraphs, 734k tokens | the reference with weak coupling |
| MedQuAD | NIH question-answer pairs (CC BY 4.0, [abachaa/MedQuAD](https://github.com/abachaa/MedQuAD)), the 8 subsets with answers, 900 focus files; questions kept out of the corpus as queries | 3,789 answers, 923k tokens | Q&A / FAQ: question → answer |
| case reports | 300 PubMed Central open-access case reports (official E-utilities API), body paragraphs only; titles kept as queries | 7,731 paragraphs, 894k tokens | finding → course → outcome |

Every corpus has a **null corpus**: the same paragraphs with the word order shuffled within each paragraph. It keeps
the bag of words of every paragraph (topic, frequencies, article membership) and destroys every order effect.

Tools: `tools_fetch_coupled_corpora.py` (download), `tools_measure_coupling.py` (coupling),
`tools_make_corpus_pairs.py` (test pairs), `eval_contrast` (mechanisms), `tools_analyze_contrast_real.py` and
`tools_bootstrap_contrast.py` (AUC with frequency control), `diag_routing` + `tools_analyze_routing_real.py`
(routing). All outputs are in `benchmark/coupling/`.
For the case reports the repository keeps no article text (mixed PMC licenses), only PMC ids, counts and SHA-256
hashes of the test pairs and titles ([benchmark/coupling/real/cases/README.md](../benchmark/coupling/real/cases/README.md)).

## 1 Coupling before training

`tools_measure_coupling.py` measures two quantities on the raw text:

- **Order-dependent coupling:** mutual information (bits) between a token and the tokens 3-12 positions later, minus
  the same value after shuffling within the document. What remains depends on order: "what follows".
- **Negation-specific coupling:** how much the continuation (+3..+12) of a head token changes when a negation token
  stands next to it. The measure is the Jensen-Shannon divergence with vs. without the token, minus a permutation null
  in which labels are only exchanged **within the same article** (stratified by source). The same is computed for
  control tokens of the same corpus frequency. Negation-specific = negation excess − control excess.
- **DiD** (difference in differences): negation-specific coupling of the corpus minus that of its null corpus.
  DiD > 0 means a negation changes what follows more than a token of the same frequency does, and that this depends
  on order.

| corpus | ordered MI | after shuffle | order-dependent | negation excess | control excess | negation-specific | null corpus | **DiD** |
|---|---|---|---|---|---|---|---|---|
| encyclopedia | 0.515 | 0.471 | 0.043 | −0.0062 | −0.0067 | +0.0006 | +0.0030 | **−0.0024** |
| case reports | 0.551 | 0.464 | 0.087 | −0.0002 | −0.0017 | +0.0015 | +0.0012 | **+0.0003** |
| MedQuAD | 0.878 | 0.473 | **0.405** | +0.0251 | +0.0362 | −0.0111 | +0.0011 | **−0.0122** |

All null corpora have order-dependent MI ≈ 0 (−0.0006 to +0.0004), so the measure works.

- **MedQuAD is strongly coupled in order (10x the encyclopedia), but not in polarity.** The order coupling comes from
  templates: 27.9% of its sentences occur more than once ("These resources address the diagnosis or management of
  ..."). A negation changes the continuation less than a control token of the same frequency.
- **Case reports** have twice the order coupling of the encyclopedia. The polarity coupling is zero (+0.0003).
- Polarity coupling in real text is at noise level in all three corpora, before any WhAI mechanism sees the data.

## 2 Dose-response: from which coupling level on is there a signal?

The synthetic contrast corpus of contrast.md gets a coupling parameter: `tools_gen_contrast_corpus.py --coupling p`.
With probability p the consequence follows the claim ("no fever → discharge"). Otherwise it is drawn at random.
Claims and polarities stay exactly balanced (`with` / `without` / `no` / `some` / `a` at fixed counts), so p changes
only the coupling. There are 3,000 cases per corpus and 2 seeds per p (`benchmark/coupling/dose/run.sh`). Values are
the mean of the 2 seeds. DiD is relative to the p = 0 corpus.

| p | DiD | E1 residual, seen heads | E2 student cont, seen heads | E2 student cont, **held-out heads** | held-out negated query: negated documents in top 10 |
|---|---|---|---|---|---|
| 0.0 | 0.0000 | 0.44 | 0.46 | 0.42 | 0.00 |
| 0.2 | +0.0007 | 0.60 | 0.53 | 0.37 | 0.00 |
| 0.4 | +0.0054 | 0.75 | 0.78 | 0.58 | 0.00 |
| 0.6 | +0.0161 | 0.79 | 0.84 | **0.92** | 0.03 |
| 0.8 | +0.0319 | 0.88 | 1.00 | 1.00 | 0.28 |
| 1.0 | +0.0604 | 0.99 | 1.00 | 1.00 | **0.98** |

(Pair AUC: negation insert vs. "some" insert; 0.5 = no separation. Held-out heads are symptoms that were never negated
in training.) Order-dependent MI stays at 0.70 bits for every p. **Order coupling alone does not produce separation**,
which matches the MedQuAD result.

Thresholds:
- **Signal** on seen heads: from DiD ≈ +0.005 (p ≈ 0.4).
- **Generalization** to never-negated heads: from DiD ≈ +0.016 (p ≈ 0.6).
- **Usable polarity retrieval** for unseen heads: only at DiD ≈ +0.06 (p = 1).
- **Real corpora: DiD −0.012 to +0.0003.** That is below the p = 0.2 level, where the student is at chance (0.53).

Caveat: the synthetic corpus has 71 word types. Its DiD is measured against a corpus with random consequences, and
the DiD of the real corpora against a shuffled corpus. Both use the same measure, but the scales are only roughly
comparable. The gap is large enough that the conclusion does not depend on this: the real corpora are more than one
order of magnitude below the signal threshold.

## 3 Polarity on real text

Test pairs come from each corpus itself (`tools_make_corpus_pairs.py`, 150 pairs per kind):
- **negation insert:** a real sentence with exactly one negation token vs. the same sentence without it;
- **control insert:** a real sentence with exactly one neutral token (`also`, `usually`, `commonly`, ...) vs. without
  it. The control token is chosen by nearest corpus frequency, and the control sentence by length (±1 token).

Frequency matching worked for the encyclopedia and MedQuAD (150 of 150 pairs within a factor 2). It did **not** work
for the case reports (26 of 150): case reports have few neutral adverbs, so 148 of 150 controls are `also` (975x)
against `not` (3,313x) and `no` (2,140x). For the case reports, the plain AUC therefore measures frequency, and only
the matched AUC counts.

All mechanisms of contrast.md ran on stats-only brains of the real corpus and of its null corpus
(`eval_contrast --max-heads 800 --max-occ 300 --perm 20`). The residual split uses the article-stratified null.

AUC negation insert vs. control insert; **matched** = only combinations whose changed tokens differ in frequency by at
most a factor 2 (encyclopedia 12,132, MedQuAD 9,414, case reports 3,556 combinations):

| representation | encyclopedia real | null | MedQuAD real | null | case reports real | null |
|---|---|---|---|---|---|---|
| E0 ppmi | 0.496 | 0.497 | 0.629 | 0.632 | 0.447 | 0.446 |
| E0 clusters | 0.500 | 0.500 | 0.500 | 0.500 | 0.500 | 0.500 |
| E1 asym | 0.490 | 0.493 | 0.631 | 0.631 | 0.433 | 0.434 |
| E1 cont | 0.496 | 0.494 | 0.623 | 0.618 | 0.443 | 0.438 |
| E1 residual | 0.572 | 0.500 | 0.612 | 0.617 | 0.487 | 0.439 |
| E1 all | 0.556 | 0.496 | 0.617 | 0.627 | 0.481 | 0.436 |
| E2 student | 0.496 | 0.495 | 0.622 | 0.631 | 0.440 | 0.438 |
| E2 student cont | 0.500 | 0.498 | 0.593 | 0.620 | 0.450 | 0.447 |

Bootstrap of the real − null difference (all pairs, 400 resamples, `contrast_bootstrap.txt`):

| corpus | E1 residual real | null | difference [95% CI] | E2 student cont difference [95% CI] |
|---|---|---|---|---|
| encyclopedia | 0.571 | 0.503 | +0.069 [−0.033, +0.165] | −0.000 [−0.101, +0.093] |
| MedQuAD | 0.567 | 0.578 | −0.011 [−0.101, +0.076] | −0.006 [−0.101, +0.089] |
| case reports | 0.367 | 0.236 | +0.131 [+0.041, +0.223] | +0.021 [−0.060, +0.095] |

- **No representation separates negations on real text beyond its null corpus.** The epoch-2 student, the only
  mechanism that generalized in the synthetic test, is equal to its null in all three corpora.
- MedQuAD reaches 0.59-0.63, but the shuffled text reaches the same values, so this is lexical (which words appear in
  negated sentences), not coupling.
- The **residual split** differs from its null in the case reports (+0.131, CI excludes 0). This difference is a
  frequency effect, not negation: on frequency-matched combinations, the real value is 0.487 (chance). In ordered text,
  frequent tokens such as `not` and `no` become splitters more often than the rarer control `also`. In the
  encyclopedia the same difference (+0.069) is not significant. Per token, the pattern is identical on the null
  corpus (`not` 0.45 / 0.36, `no` 0.76 / 0.74, `without` 0.82 / 0.80).
- No negation token is among the 12 strongest emergent operators in any corpus. The strongest operators are
  punctuation and function words (`.`, `,`, `the`, `of`, `and`), in the real and in the null corpus alike.
- Antonyms (high / low) were tested on the encyclopedia in contrast.md: matched AUC 0.43-0.50, the null the same.
  The corpus-derived pairs have no antonym kind.

## 4 Routing, separately from polarity

Routing asks "which source?". `diag_routing` routes each query through the brain of the original algorithm (clusters,
or the raw words of the same brain), keeps the R best sources (the gate), and ranks with BM25 inside them. There is no
sentinel: a query whose target is outside the gate counts as a miss.
- **coverage@R** is the share of queries whose target is among the R routed sources.
- **A@1** is the share of queries where the final ranking puts the target first, over all queries.
- **A@1|cov** is A@1 on the covered queries only, next to plain BM25 (over all sources) on exactly the same queries.

| corpus | queries | BM25 A@1 / MRR | clusters R=3: coverage, A@1, A@1\|cov (BM25 same) | words R=3: coverage, A@1 | best gate A@1 |
|---|---|---|---|---|---|
| encyclopedia | 300 everyday-language symptom descriptions → disease | 0.380 / 0.515 | 0.417, 0.307, 0.736 (0.520) | 0.387, 0.260 | words R=20: 0.397 |
| MedQuAD | 632 questions (every 6th) → focus file | 0.850 / 0.896 | 0.848, 0.793, 0.935 (0.896) | 0.945, **0.859** | words R=3: 0.859 |
| case reports | 300 titles → article | 0.963 / 0.976 | 0.970, 0.943, 0.973 (0.969) | 0.970, 0.950 | words R=10: 0.963 |

- **Routing depends on how specific the query vocabulary is, not on coupling.** Titles of case reports contain rare
  terms (coverage@3 0.97). MedQuAD questions name the focus (0.85-0.95). Everyday-language descriptions share few
  words with the encyclopedia (0.39-0.42).
- **The gate is the bottleneck.** When the target is inside the gate, gate + BM25 is right more often than BM25 alone
  (encyclopedia 0.736 vs. 0.520). Conditioning on coverage is partly circular, though: at R = 1, A@1|cov is 1.0 by
  definition. On all queries, a fixed gate costs more than it gains on the encyclopedia (0.307 vs. 0.380). On the
  other corpora, raw word routing ties BM25 (MedQuAD +0.009, 6 of 632 queries; case reports ±0).
- **Clusters vs. raw words:** clusters cover slightly more at R ≤ 3 on paraphrase-like queries (encyclopedia 0.417 vs.
  0.387). Raw words cover more on MedQuAD (0.945 vs. 0.848). Neither beats BM25 by more than noise.
- Routing and polarity are independent. MedQuAD is the best routing corpus and has negative polarity coupling.

## 5 Conclusion

| WhAI is reliable for | evidence |
|---|---|
| Search with exact provenance (which paragraph of which source) | BM25 over the stored paragraphs; every result names its document and position |
| Source routing when queries share specific vocabulary with the sources (titles, FAQ questions, technical terms) | coverage@3 0.95-0.97, A@1 0.86-0.96, equal to BM25 |
| Topic and word-sense separation ("which Apple?") | 89-91% with every method ([senses](senses.md)) |
| Polarity when the data couple claim and consequence (DiD ≥ +0.005 for seen, ≥ +0.016 for unseen heads) | dose-response, section 2; null corpus 0.5 |

| WhAI is not reliable for | evidence |
|---|---|
| Negation or polarity in ordinary real text (encyclopedia, Q&A, case reports) | DiD ≤ +0.0003 before training; matched AUC equal to the null corpus |
| Antonyms (high / low, acute / chronic) | matched AUC 0.43-0.50, null the same ([contrast](contrast.md)) |
| Routing everyday-language queries with a fixed gate | coverage@3 0.39-0.42, A@1 below BM25 |
| Anything beyond co-occurrence statistics (abstraction, efficiency, explanations) | README sections 5.5-5.9 |
| Taking a strongly ordered corpus as a sign of meaning | MedQuAD: order MI 0.41 bits from templates, polarity coupling negative |

**The hard limit is the data.** No mechanism tested here creates polarity that the text does not carry. Order
coupling (MedQuAD) is not enough. The measure that predicts the effect, DiD, can be computed on the raw text in minutes,
before any training. The best real corpus (case reports, +0.0003) is about 17 times below the signal threshold
(+0.005); the other two are negative.

## 6 Recommended next engineering step

**A provenance search server (MCP) on BM25 + raw word routing, with an adaptive gate.**

1. **Server:** the components that hold up in every test are BM25, raw word routing and exact provenance
   (`whai_search`, crawler with site profiles). An MCP server makes them usable as a knowledge source for agents.
   Every answer is a list of source paragraphs.
2. **Adaptive gate:** the fixed R loses coverage on everyday-language queries. The vote entropy of the routing is
   already computed (`diag_routing`, column `entropy_norm`). The step: choose R from the entropy (narrow gate when
   the votes agree, no gate when they spread), and test against BM25 with the same pre-registration as in
   [docs/medical.md](medical.md). Success criterion: A@1 ≥ BM25 on all three corpora at a lower search cost.
3. **Polarity only with coupled data and a coupling check first:** if negation matters for a use case, measure DiD
   with `tools_measure_coupling.py` before training. Below +0.005, WhAI should report the statement with its source
   and not claim a polarity.

A spec sketch for this step: [spec-mcp-server.md](spec-mcp-server.md).

## Reproduce

```bash
python3 tools_fetch_coupled_corpora.py medquad <dir>; python3 tools_fetch_coupled_corpora.py cases <dir> 300
python3 tools_measure_coupling.py <corpus>/train                  # and <corpus>/shuffled
python3 tools_make_corpus_pairs.py <corpus>/train <corpus>        # pairs.tsv
whai train-corpus <corpus>/train --stats-only                     # stats_train/brainfile, same for shuffled
PAIR_OUT=pairs_train.tsv eval_contrast stats_train/brainfile <corpus> --max-heads 800 --max-occ 300 --perm 20
python3 tools_analyze_contrast_real.py pairs_train.tsv pairs_shuffled.tsv
python3 tools_bootstrap_contrast.py pairs_train.tsv pairs_shuffled.tsv "E1 residual"
diag_routing brainO/brainfile queries.tsv > routing.tsv; python3 tools_analyze_routing_real.py <name> routing.tsv
bash benchmark/coupling/dose/run.sh <p> <seed>                    # dose-response
```

One eval_contrast run needs up to 2.6 GB of memory and 36-76 minutes (`benchmark/coupling/real/sched.sh` starts at most
two at once). Training the original-algorithm brain on the 300 case reports took 3 h 21 min.
