# Symptoms -> disease: the dense domain test

## Question

Section 6 of the README ends with a hypothesis: concepts (clusters or PPMI) help when the evidence per concept is
dense, e.g. many documents on the same matter in changing words. Medicine is such a case: a patient writes "I can't
catch my breath and my chest whistles", the textbook says "dyspnea" and "wheezing". Can WhAI find the right disease
and the exact passages, and do the clusters help here?

## Corpus

- **100 common diseases** (`medical_conditions.txt`). For each disease there are 2 sources:
  - the Wikipedia article, found with the Wikipedia API,
  - the MedlinePlus health topic, an NLM summary written for patients, found with the official MedlinePlus search
    service.

  This gives 199 pages (strep throat has no MedlinePlus topic). `tools_build_medical_list.py` refuses hits whose title
  does not match. Two wrong hits were corrected by hand: hypertension and Alzheimer's had matched "How to Prevent High
  Blood Pressure" and "Alzheimer's Caregivers".
- Crawled with the new crawler (`whai crawl-list`, profiles `wikipedia` and `medlineplus`, see
  [crawler.md](crawler.md)): 9,830 paragraphs, 645,000 words. The corpus is not in the repository (licenses: Wikipedia
  CC BY-SA, MedlinePlus public domain); `benchmark/medical/urls.tsv` rebuilds it.
- **Brains:**

| brain | training time | memory |
|---|---|---|
| O (original algorithm) | 2:09 h | 0.42 GB |
| Oi (original + index fix) | 2:16 h | 0.40 GB |
| A4m2 (repaired) | 4.5 min | 2.7 GB |

## Queries

An independent agent session without access to the code or the corpus wrote **297 queries**: for 99 diseases, 2
descriptions by patients in everyday language and 1 short clinical vignette (`benchmark/medical/queries.tsv`). The
disease must not be named. One clinical text contains "epileptiform", a near-name.

A query counts as found at rank r if the better of the two pages of its disease is at rank r among all 199 pages
(`tools_analyze_medical.py`).

## Results, exploratory (`benchmark/medical/analysis_exploratory.txt`)

| method | @1 | @5 | @10 | patient @1 | patient @10 | clinical @1 |
|---|---|---|---|---|---|---|
| BM25 | 0.505 | 0.754 | 0.865 | 0.364 | 0.803 | 0.788 |
| + PPMI expansion (k=3) | 0.515 | 0.754 | 0.865 | 0.374 | 0.798 | 0.798 |
| + PPMI vector hybrid | 0.508 | 0.758 | 0.872 | 0.364 | 0.808 | 0.798 |
| routing by raw words (R=3) | 0.468 | 0.569 | (0.569) | 0.288 | (0.389) | 0.828 |
| + cluster expansion L2: O / Oi / A4m2 | 0.481 / 0.498 / 0.485 | 0.77-0.79 | 0.882 / **0.896** / **0.896** | 0.33-0.35 | 0.823 / 0.843 / 0.848 | 0.78-0.79 |
| + cluster expansion, all levels: O / Oi / A4m2 | 0.488 / 0.515 / 0.498 | 0.77-0.78 | 0.886 / 0.889 / 0.882 | 0.34-0.37 | 0.83 | 0.78-0.80 |
| routing through clusters (R=3): O / Oi / A4m2 | 0.498 / 0.468 / 0.428 | | (cut at 3 sources) | | | **0.848** / 0.798 / 0.747 |

(Routing with R=3 searches only inside the 3 best pages, so @5 and @10 are cut.)

- Patients' everyday language is the hard part: 36% at rank 1 against 79% for clinical texts.
- PPMI does not close this gap.
- At rank 1 no cluster method beats BM25. The routing lead of the original algorithm on the apple texts
  ([senses.md](senses.md)) does not carry over (O: 0.498 vs. 0.505).
- At @10, cluster expansion on level 2 brought the right disease into the top 10 more often than BM25 and every PPMI
  variant:
  - A4m2: 10 queries better, 1 worse than PPMI (p = 0.012); on patient queries 10 better, 0 worse (p = 0.002).
  - Oi: 11 better, 2 worse (p = 0.022).

  These were about 24 comparisons, so a confirmatory test was needed.

## Confirmatory test (`benchmark/medical/confirmatory_plan.md`, committed before the queries existed)

- **Queries:** 300 new queries in everyday language, 3 per disease, from a new independent session with different
  instructions: different people, short to long texts, different aspects of a disease (`queries_confirm.tsv`). One
  text contains "whooping gasp" (whooping cough).
- **Fixed in advance:** brains, corpus and parameters stayed unchanged; four hypotheses on @10; Bonferroni
  p < 0.0125.

| | test | @10 | better / worse | p | verdict |
|---|---|---|---|---|---|
| H1 | A4m2 cluster L2 vs. BM25 | 0.797 vs. 0.797 | 8 / 8 | 1.00 | not confirmed |
| H2 | A4m2 cluster L2 vs. PPMI | 0.797 vs. 0.800 | 8 / 9 | 1.00 | not confirmed |
| H3 | Oi cluster L2 vs. BM25 | 0.813 vs. 0.797 | 9 / 4 | 0.27 | not confirmed |
| H4 | Oi cluster L2 vs. PPMI | 0.813 vs. 0.800 | 8 / 4 | 0.39 | not confirmed |

Exploratory on the new queries (@1 / @10):

| method | @1 | @10 |
|---|---|---|
| BM25 | 0.380 | 0.797 |
| PPMI expansion | 0.383 | 0.800 |
| cluster expansion, all levels: O / Oi / A4m2 | 0.397 / 0.393 / 0.370 | 0.813 / 0.810 / 0.807 |
| cluster expansion L2: O / Oi / A4m2 | 0.363 / 0.373 / 0.370 | 0.793 / 0.813 / 0.797 |

## Conclusion

- **The @10 advantage of the cluster expansion does not replicate.** On new queries, A4m2 equals BM25 exactly, and Oi
  is 1.6 points ahead, far from significant. The first result was chance or specific to that query set.
- **The dense domain test is done, and it gives the same picture as Wikipedia.** The clusters of the original and the
  repaired algorithm match BM25 and PPMI. They add at most 1-2 points that do not hold up.
- **What works:** WhAI finds the right disease among 100 in the top 10 for 80-87% of everyday descriptions, with the
  exact passages and URLs (`whai_search`). This works with plain BM25.
- The gap that remains is the vocabulary of patients (rank 1: 36-38%). Neither co-occurrence statistics nor clusters
  bridge it with 2 sources per disease. A source written in patient language (forums, FAQs) would be the next lever.
  That is a question of data, not of the method.

## Reproduce

```sh
python3 tools_build_medical_list.py medical_conditions.txt > urls.tsv      # or use benchmark/medical/urls.tsv
./whai crawl-list urls.tsv med_corpus --cache med_cache
./whai train-corpus med_corpus                                             # O; Oi: --clean-candidate-index
python3 tools_analyze_medical.py prepare benchmark/medical/queries_confirm.tsv med_corpus out
PER_QUERY_OUT=out/O_wikipedia.tsv METHODS="cluster L2(k=3,ppmi(k=3" ./eval_retrieval brainfile out/queries_wikipedia.tsv
# ... the same for medlineplus and every brain, then:
python3 tools_confirm_medical.py out
./whai_search brainfile "my big toe is red, hot and swollen since last night" --method bm25 --group --sources med_corpus/sources.tsv
```
