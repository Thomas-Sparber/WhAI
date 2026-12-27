# Ambiguous words: can the clusters tell the senses apart?

## Hypothesis

PPMI has one vector per word. In the brain, a word can sit in several clusters, one per context. So the clusters
should be better at telling the senses of an ambiguous word apart (apple: fruit or company; field: physics, algebra or
football).

Three tests:
1. **Reading order** in the apple example (section 1.5 of the README).
2. **Word sense induction** (`src/eval_senses.cpp`): group the occurrences of an ambiguous word by sense.
3. **Which Apple?** Unseen texts about the fruit or the company: does the system find the right Wikipedia article,
   and does it confuse the two?

Brains: O (original algorithm), Oi (original + candidate index fix), A4m2 (repaired), all on the same data.

## 1. Reading order (apple corpus, 3 seeds)

Cosine of *apple* to the fruit words (pie, juice, tree) and to the technology words (iphone, software, laptop),
`tools_gen_apple_corpus.py <dir> 3 8 <seed> [tech-first]`, `demo_brainlevels`:

| seed | order | original: fruit / technology | repaired: fruit / technology |
|---|---|---|---|
| 1 | fruit first | 0.96 / 0.27 | 0.01-0.29 / 0.32-0.58 |
| 1 | technology first | 0.25-0.63 / 0.75-0.77 | same as fruit first |
| 2 | fruit first | 0.99 / 0.12-0.14 | 0.11-0.82 / 0.20 |
| 2 | technology first | 0.13-0.30 / 0.95 | same |
| 3 | fruit first | 0.99 / 0.10-0.12 | 0.08-0.69 / 0.12-0.25 |
| 3 | technology first | 0.94 / 0.33 | same |

In the original, the sense that is read first usually wins (5 of 6 runs). The large top-level cluster of the first
sense collects the word again with every consolidation. The repaired variant dreams once over everything and does not
depend on the order.

## 2. Word sense induction

`eval_senses <brain> <senses.tsv>`. The truth is the topic of the article an occurrence comes from (e.g. *ring* in
Prime_number = algebra, in Solar_System = planets). Context = ±7 words (the attention window). Methods:

| method | idea |
|---|---|
| one sense | baseline: all occurrences get the same sense |
| bow k-means | idf weighted context words, k-means with the true number of senses |
| ppmi k-means | sum of the PPMI vectors of the context words |
| cluster k-means | sum of the cluster vectors of the context words (the vector database use of WhAI) |
| doc k-means | control: sum of the paragraph vectors of the context words ("in which paragraphs does the word occur") |
| cluster assign | the brain decides alone: every cluster with the word is a sense candidate, the most similar one wins; the number of senses is not given |

Measures: mapped accuracy (SemEval WSI style: every induced sense is mapped to a true sense on one half of the
occurrences and evaluated on the other half), B-cubed F1, adjusted Rand index (ARI).

**Wikipedia, 28 ambiguous words** (`benchmark/senses/wikipedia.tsv`, 2-3 senses, 24-400 occurrences):

| method | mapped accuracy | B-cubed F1 | ARI |
|---|---|---|---|
| one sense | 0.682 | 0.723 | 0.000 |
| bow k-means | 0.767 | 0.626 | 0.183 |
| ppmi k-means | 0.823 | 0.727 | 0.383 |
| cluster k-means: O / Oi / A4m2 | 0.789 / 0.838 / 0.827 | 0.667 / 0.729 / 0.711 | 0.243 / 0.366 / 0.288 |
| **doc k-means (control)** | **0.894** | **0.816** | **0.530** |
| cluster assign (best level): O / Oi / A4m2 | 0.804 / 0.815 / 0.748 | 0.14-0.40 | 0.02-0.11 |

Per word, cluster k-means against PPMI: O 5 better / 14 worse (p = 0.06), Oi 9 / 10 (p = 1.0), A4m2 7 / 10. Against
the paragraph control: 2-3 better / 16-18 worse (p ≤ 0.004).

- With the first 9 words, Oi was ahead of PPMI (0.871 vs. 0.829). With 28 words the lead is gone: it was noise.
- The cluster vectors are as good as PPMI, not better.
- The paragraph control is best. It has an advantage built into the test: the truth is defined by the article, and
  paragraph vectors encode the article directly. Still, the original clusters (mostly paragraph fragments) do not reach
  it.
- When the brain decides alone (cluster assign), it splits every word into 6-58 "senses". They are fairly pure (mapped
  accuracy up to 0.82), but they are fragments, not senses.

**Synthetic (6 ambiguous words) and the apple corpus:** BoW and PPMI already reach 1.0. The original clusters reach
0.54 (k-means) and 0.73 (assign), and the repaired ones 0.998 (k-means).

## 3. Which Apple? Unseen texts

An independent agent session without access to the code or the corpus wrote 80 texts
(`benchmark/apple_texts/texts.tsv`):
- 40 *normal* texts, 20 about the fruit and 20 about the company,
- 40 *hard* texts: they start with "Apple" (so the capital letter does not give the company away) and avoid all
  obvious words (fruit, tree, orchard, pie, juice, iPhone, Mac, computer, Jobs, Cupertino ...).

Every text is a query against all 59 articles. It is run a second time with the other Apple article as the target, to
get its rank as well (`tools_analyze_apple_texts.py`).

| method | which Apple (sense accuracy) | right article first (A@1) | other Apple first |
|---|---|---|---|
| BM25 | 0.887 | 0.750 | 0.037 |
| routing by raw words (R=3) | 0.900 | 0.762 | 0.013 |
| PPMI expansion | 0.887 | 0.713 | 0.062 |
| cluster expansion, O | 0.912 | 0.750 | 0.025 |
| **cluster routing, O** | 0.887 | **0.825** | 0.050 |
| cluster routing, Oi | 0.887 | 0.800 | 0.075 |
| cluster routing, A4m2 | 0.662 | 0.650 | 0.013 |

(80 texts; normal / hard separately in `benchmark/apple_texts/analysis.txt`.)

- **Telling the two Apples apart is easy for every method**, including plain word search: 89-91%, and the other
  Apple ends up first in only 1-6% of the texts. Even in the hard texts, the context words decide (harvest, peel,
  varieties vs. shares, chips, keynote). This needs no clusters.
- **The right article first:** routing through the original clusters is the best method (0.825). Against BM25: 7 texts
  where only it is right, 1 where only BM25 is right (p = 0.07). Against raw word routing: 7 / 2 (p = 0.18). This is a
  trend, not a significant effect. It matches the article queries of the main study, where the original was also the
  best cluster variant (A@1 0.898 vs. 0.864 for A4m2, word routing 0.910).
- The repaired variant routes clearly worse here (0.650; 2 better / 20 worse than BM25 on the sense decision).

## Conclusion

- The hypothesis "clusters separate senses better than PPMI" is **not confirmed**. On 28 real ambiguous words the
  cluster vectors are as good as PPMI, and a simple paragraph space is better than both.
- Telling Apple from Apple in unseen texts works with every method, also with plain word statistics.
- One lead remains for the original algorithm: **article routing through its clusters** is the best method on the
  unseen apple texts and the best cluster variant on the article queries. The effect is small (+5-8 points A@1) and
  not significant with 80 texts. A larger test with many articles and several hundred unseen texts can settle it.
- In the original, the sense that is read first dominates the vector of an ambiguous word.
