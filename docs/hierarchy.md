# Do higher brain levels hold more abstract concepts?

## Idea

Every word could be a dimension that describes all other words ("how much 'fruit' is in 'apple'"). That space is
too large to handle as a dense matrix, so concepts are merged into clusters. Dreaming should push the most important,
more abstract concepts to higher levels, until the top levels hold only the most abstract ones.

The first part of this idea exists in the repository as the PPMI vector space (`include/vectorspace.hpp`). Every
dimension is a word, the value is the positive pointwise mutual information. Stored sparsely, it needs about 23 MB for
59 Wikipedia articles, and it was the strongest semantic method in every comparison. This document tests the second
part: abstraction over the levels.

## Setup

`tools_gen_hierarchy_corpus.py`: 2 super topics (science, everyday) with 4 topics each and 3 articles per topic.
Every topic has its own words, and every sentence also contains a word of its super topic
(`research, experiment, laboratory ...` or `family, weekend, holiday ...`). Ground truth on two levels:
`groundtruth_topic.tsv` and `groundtruth_super.tsv`.

`eval_clusters <brain> groundtruth_topic.tsv groundtruth_super.tsv` adds the **abstraction share**. Among the
signature words of a cluster that do *not* belong to its majority topic, it counts the share that belongs to a sibling
topic (same super topic). If higher levels abstract, this share must rise above chance (random words with the same
majority topic).

## Results

**1. With the usual dreaming no hierarchy forms.** Within a level, merging repeats until nothing changes, and then all
merged clusters move up. The repaired dreaming puts almost everything on level 2 (A4m2: 193 clusters on L2, none
above). The original dreaming forms 1-5 clusters per level. Its L5 clusters (59 words) are at chance for the topics
(0.24 vs. 0.19) and the super topics.

**2. With one merge epoch per level (`--one-epoch-per-level`) a hierarchy forms** (super topic words kept, stopword
df > 0.5):

| level | clusters | signature words | sources | topic purity | chance | abstraction share | chance |
|---|---|---|---|---|---|---|---|
| L2 | 17 | 3.0 | 4.4 | 0.833 | 0.556 | 0.333 | 0.400 |
| L3 | 13 | 5.0 | 4.3 | 0.840 | 0.420 | 0.500 | 0.553 |
| L4 | 19 | 8.5 | 6.0 | 0.805 | 0.429 | 0.333 | 0.373 |
| L5 | 67 | 17.5 | 9.6 | 0.828 | 0.293 | 0.349 | 0.444 |

(A4m2 options + `--one-epoch-per-level --max-signature 200`; raw: `benchmark/hierarchy/`.)

![hierarchy](figures/hierarchy.png)

- Size and sources grow with the level (signature x6, sources x2.2), and the topic purity stays at 0.83 while chance
  falls from 0.56 to 0.29. Higher levels are **broader concepts of the same topic**.
- The abstraction share stays at or below chance on every level. A science cluster does not take in words of other
  science topics more often than words of everyday topics. Higher levels are **not more abstract** in the sense of
  super concepts.
- The same holds without the source filter and with the two-stage dreaming (`one_epoch_per_level_stopword_df_0.5.txt`).

**3. A pitfall:** with the stopword threshold df > 0.2 used elsewhere, the super topic words (in 24-31% of the
paragraphs) count as stopwords and are removed from the content. The test would then be biased against abstraction.
The results above use df > 0.5. Only the function words (71-100%) are removed there.

## Why no abstraction? A causal reading

Merging is driven by shared context words (content cosine). Two topics of the same super topic share only the super
topic words. These are a small part of the content, while the topic words dominate it, so sibling clusters are never
the most similar candidates. Abstraction would need a similarity that rewards shared *rare* context more than shared
topic vocabulary, or a separate step that groups the clusters of a level by their own co-occurrence. That is a design
question, not a matter of more data.
