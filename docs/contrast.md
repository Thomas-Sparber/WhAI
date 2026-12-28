# Contrast: can WhAI separate "has fever" from "has no fever" by statistics alone?

## Question and rules

Can WhAI separate opposite statements with overlapping vocabulary using only statistics and context geometry, over
several epochs? Examples: "the patient has fever" vs. "the patient has no fever", "the temperature is high" vs. "low".

Rules of the experiment:
- no lists of negation words,
- no part-of-speech rules,
- no language heuristics (not even sentence boundaries).

Every mechanism works on token positions of the training documents (`src/eval_contrast.cpp`).

## Mechanisms

| epoch | representation of a sentence (idf-weighted sum of word vectors) |
|---|---|
| E0 ppmi | symmetric PPMI (window ±5) |
| E0 clusters | WhAI cluster vectors (original algorithm, all levels) |
| N1, N2 (null control) | symmetric bootstrapping: word vector = mean of the E0 vectors of the documents with the word, twice. No asymmetry, no residual. |
| E1 asym | asymmetric profiles: separate PPMI of the left and of the right neighbours (distance 1-2) |
| E1 frame | slot / frame similarity: PPMI over the frames (left token, right token) a token fills |
| E1 cont | continuation profile: PPMI of the tokens at +3..+12 (what follows) |
| E1 residual | **residual / surprise split** (see below) |
| E1 all | E1 asym + E1 frame + E1 residual |
| E2 student | E1 asym + E1 frame + student continuation (see below) |

**How the residual / surprise split works:**
- For every head token h, every neighbour m (distance ≤ 2) is a split candidate.
- Test: the Jensen-Shannon divergence of the continuation with vs. without m, against a permutation null (50 shuffles,
  95th percentile). There is no hand-set threshold.
- The labels are only exchanged within the same article (source). An unrestricted shuffle counts topic differences
  between articles as an effect (see "pitfalls").
- The best m above the null splits h into two sub-clusters (with m / without m).
- The emergent operator strength of m is the summed surprise over the heads it splits.

**How the student (epoch 2) works:**
- Every operator m learns a shift Δ_m = mean over the heads it split of (continuation with m − without m).
- Δ_m is learned leave-one-head-out, so a head never sees its own data.
- It is weighted with the operator strength and added to every head next to m, also to heads that m never split.

## Data

**Synthetic** (`tools_gen_contrast_corpus.py`): 2,982 cases. Each case is a claim and a consequence, e.g.
"the patient has [∅ | a | some | no] fever today . the doctor recommends paracetamol and fluids …".
- **Consequence:** a present symptom → its treatment, an absent symptom → generic words (home, observation, …). For
  temperature: high/elevated → cooling, low/reduced → warming. All consequences have the same length.
- **Exact balance:** `no`, `a`, `some`, `with` and `without` each occur exactly 426 times, the four temperature words
  exactly 71 times.
- **Held-out:** nausea and swelling never appear negated in training.
- **Null corpus:** identical texts, but the consequence is drawn independently of the claim.
- 3 seeds each.

**Real** (medical corpus, 8,679 paragraphs of Wikipedia and MedlinePlus):
- 160 pairs from an independent session without knowledge of the corpus: 40 base sentences, each with one negation
  insert, one control insert, one antonym and one synonym.
- **Null:** the same paragraphs with the word order shuffled inside each paragraph.

**Measures:**
- **Pair AUC:** P(distance of the contrast pair > distance of the control pair). The pairs differ by exactly one
  token, so "something was added" is no signal.
- **Retrieval:** full ranking over all documents, no gate, no sentinel.
- **Artifact baselines:** `[length]` (difference in token count) and `[token idf]` (rarity of the changed token).

## Results: synthetic (mean of 3 seeds; null corpus in brackets)

| representation | negation insert vs. "some" | held-out heads | antonym vs. synonym | polarity P@10, same head | negated query, held-out head: negated documents in top 10 |
|---|---|---|---|---|---|
| [length] / [token idf] | 0.500 / 0.500 | 0.500 | 0.500 | | |
| E0 ppmi | 0.49 (0.48) | 0.40 | **1.00** (0.55) | 0.50 | 0.00 |
| E0 clusters | 0.42 (0.31) | 0.35 | 0.50 | 0.48 | 0.27 |
| N1 symmetric bootstrapping | 0.81 (0.50) | 0.81 | 1.00 (0.52) | **1.00** (0.56) | 0.00 |
| E1 asym | 0.48 (0.50) | 0.41 | 0.50 | 0.51 | 0.04 |
| E1 frame | 0.50 (0.50) | 0.50 | 0.50 | 0.52 | 0.46 |
| E1 cont (no split) | 0.80 (0.52) | 0.75 | 1.00 | 0.76 | 0.88 |
| E1 residual | **0.98** (0.54) | 0.64 | 1.00 | **1.00** (0.70) | 0.71 |
| E2 student | 0.87 (0.51) | **1.00** (0.50) | 1.00 | 0.88 | 0.92 |
| E2 student, continuation only | **1.00** (0.52) | **1.00** (0.49) | 1.00 | **1.00** (0.66) | **1.00** (0.00) |

(Full tables, also "vs. a", substitution, MRR and coverage@10: `benchmark/contrast/synthetic/summary.txt`.)

- **The negation separation comes from the data.** It appears on the real corpus and is gone on the null corpus
  (0.51-0.54), whose texts differ only in the link between claim and consequence. Length and frequency baselines are
  exactly 0.5.
- **Asymmetry and frames learn roles, not meaning** (0.5). As expected, `no` and `some` fill the same frame.
- **The residual split** finds the negation for the heads it saw (0.98).
- **The student carries the learned shift over to symptoms that were never negated** (held-out 1.00, null 0.50). A
  query "has no nausea" then retrieves negated documents of other symptoms (1.00 vs. null 0.00). This is the clearest
  case of something emerging across epochs.
- **The null control learns negation partly as well** (0.81): symmetric bootstrapping over documents links `no` with
  the generic consequence words. It does not carry over to held-out symptoms in retrieval (0.00).
- **Antonyms are already separated by plain PPMI** (1.00), because the consequence lies within ±5 tokens of
  high/low.
- **Robust to the continuation window,** but not to every one:
  - stable for +3..+12, +3..+25 and +6..+20 (E2 student, continuation only: 1.00; null ≤ 0.56),
  - gone for +2..+6, which barely reaches the consequence.

  The meaning of a negation only shows at a distance, in what follows.

**Not interpretable:** the substitution test (with → without against a → some). The two pairs come from different
frames, and the null corpus gives 0.02-0.13 instead of 0.5. The 1.00 on the real corpus goes against this bias, but its
size says nothing.

## Results: real text (medical corpus)

| negation insert vs. control insert | plain | frequency-matched (144 combinations) | frequency-adjusted |
|---|---|---|---|
| [token idf] (rarity of the inserted token) | 0.661 | | |
| all 11 representations, real corpus | 0.65-0.69 | 0.47-0.56 | 0.60-0.68 |
| the same, shuffled corpus | 0.50-0.67 | 0.46-0.50 | 0.50-0.67 |
| antonym vs. synonym (all) | 0.44-0.48 | 0.43-0.50 | 0.50-0.62 (shuffled the same) |

(`benchmark/contrast/medical/analysis.txt`. Changed tokens: `not` 2510×, `rarely` 111×, `never` 25×, `hardly` 2×,
`seldom` 2×; controls `also` 2126×, `often` 945×, … `really` 2×.)

- **The plain separation (0.66) is pure frequency.** It equals the token-idf baseline, and the shuffled corpus gives
  the same values. The rare negators (`hardly`, `seldom`, `never`) make larger distances.
- **Frequency-matched, nothing remains:**
  - 0.47-0.56, and real ≈ shuffled for every representation, emergent ones included.
  - The highest value (N2, 0.556 vs. 0.458) rests on a few distinct pairs and is not significant.
- **Antonyms are not separated** (≤ 0.5): they occur in the same contexts.
- **The emergent "operators" of real text are punctuation and function words** (`.`, `the`, `of`, `,`, `and`).
  - A negator decides 3 of 1,286 splits, all of them fixed phrases ("does not", "not only").
  - On the shuffled text the test still finds 816 splits. Paragraphs within an article are clustered too, so the split
    test is not clean on real text even with article strata.

## Pitfalls found on the way (each would have produced a false positive)

1. **Frequency of the inserted token.**
   - In the first, unbalanced corpus version, `no` occurred 292 times and `some` 345 times.
   - The baseline [token idf] alone reached AUC 1.00, and E0 PPMI 0.81-1.00.
   - Every idf-weighted distance grows for the rarer token. Only after exact balancing are the baselines at 0.5.
2. **Permutation test without strata.**
   - On the shuffled medical text, the unrestricted shuffle found "operators" for 200+ heads.
   - Cause: neighbours and continuation come from the same article, so topic counts as an effect.
3. **Strata by paragraph instead of article.**
   - In the synthetic corpus a symptom appears once per paragraph, so nothing can be exchanged and the null equals
     the observation.
   - Only 3 splits remained (`result_doc_strata.txt`).
   - Article strata are the right choice: synthetic results 0.98 (before: 0.96 with the unrestricted shuffle).
4. **Position instead of meaning.**
   - The strongest operators of the synthetic corpus (`for`, `recommends`, `doctor`, `the`) are just as strong in the
     null corpus.
   - They mark whether a head stands in the claim or in the consequence of the template, not meaning.
   - `no` and `without` are among the operators only in the real corpus (16 heads each).

## Conclusion

**The separation is real, but only where the data contain it.**

- **Synthetic corpus:**
  - Claim and consequence are linked there. Residual split and student separate negated from affirmed statements, and
    the student carries the learned shift over to symptoms that were never negated.
  - The null corpus with the same texts gives 0.5.
  - The mechanism learns what follows from a statement, without any negation list. It needs a continuation window
    that reaches the consequence.
- **Real medical text:**
  - Every apparent separation is a frequency artifact. Matched for frequency, it is 0.5, and the shuffled text gives
    the same values.
  - A statement and its negation are not followed by systematically different words in encyclopedic text. "The rash is
    itchy" and "The rash is not itchy" are followed by similar sentences.
  - With that, the distribution after a statement does not encode its polarity, and a purely statistical learner has
    nothing to learn.
- **Where it tips:**
  - Towards the frequency of the changed word (pitfall 1: AUC 1.00 from rarity alone).
  - Towards topic clustering of the documents (pitfalls 2 and 3).
  - Towards template position (pitfall 4).

  None of these effects disappears by itself: it takes exact balancing, a null corpus and stratified tests to remove
  them.

## Follow-up

The final reality check in [docs/coupling.md](coupling.md) measures the claim -> consequence coupling of real corpora
(encyclopedia, Q&A, case reports) before training and finds it below the threshold where the synthetic separation
appears.
