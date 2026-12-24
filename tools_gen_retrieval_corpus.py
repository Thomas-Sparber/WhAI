#!/usr/bin/env python3
"""Synthetic retrieval test with a known vocabulary mismatch.

Every topic has
- core words (used by all articles of the topic),
- two synonym sets A and B for its specific words.
Article 0 of a topic uses core + A, article 1 core + B, article 2 core + A + B (the "bridge" that links A and B).
10% of the content words of a sentence come from a random other topic (noise).

Queries consist of 3 words of set A (or B). The vocabulary-disjoint relevant paragraphs are those of the article
that uses the other set: they contain no query word, so a pure word search cannot find them.

Writes <out>/corpus/<topic>_<n>.txt, <out>/corpus/groundtruth.tsv (word -> topic, for eval_clusters) and
<out>/queries.tsv: id, topic, query, file of the vocabulary-disjoint article.
Deterministic for a given seed."""
import os, random, sys

out = sys.argv[1] if len(sys.argv) > 1 else "retrieval_synth"
paragraphs = int(sys.argv[2]) if len(sys.argv) > 2 else 30
seed = int(sys.argv[3]) if len(sys.argv) > 3 else 5
queries_per_direction = int(sys.argv[4]) if len(sys.argv) > 4 else 10
random.seed(seed)

# topic: (core nouns, A nouns, B nouns, core verbs, A verbs, B verbs, adjectives A, adjectives B)
topics = {
    "space": ("orbit planet moon star".split(), "rocket telescope comet crater galaxy satellite".split(),
              "spacecraft observatory meteor basin nebula spaceship".split(),
              "launched".split(), "orbited photographed".split(), "circled imaged".split(),
              "distant cosmic".split(), "remote stellar".split()),
    "ocean": ("sea water island coast".split(), "whale reef harbor sailor tide lagoon".split(),
              "orca atoll port seaman current bay".split(),
              "sailed".split(), "dived drifted".split(), "plunged floated".split(),
              "deep salty".split(), "abyssal briny".split()),
    "kitchen": ("food meal dish taste".split(), "oven pan recipe sauce dough onion".split(),
                "stove skillet formula gravy batter shallot".split(),
                "cooked".split(), "baked stirred".split(), "roasted whisked".split(),
                "tasty fresh".split(), "delicious crisp".split()),
    "music": ("song sound tone note".split(), "guitar melody drummer concert album singer".split(),
              "lute tune percussionist recital record vocalist".split(),
              "played".split(), "recorded sang".split(), "taped chanted".split(),
              "loud melodic".split(), "noisy tuneful".split()),
    "medicine": ("health body disease patient".split(), "doctor vaccine fever surgeon therapy clinic".split(),
                 "physician immunization pyrexia operator treatment infirmary".split(),
                 "treated".split(), "cured examined".split(), "healed inspected".split(),
                 "chronic acute".split(), "persistent sudden".split()),
    "computer": ("data software code system".split(), "server program kernel compiler cache router".split(),
                 "host application core translator buffer switch".split(),
                 "computed".split(), "compiled executed".split(), "translated ran".split(),
                 "digital virtual".split(), "electronic simulated".split()),
    "electricity": ("power energy charge wire".split(), "voltage circuit battery resistor magnet generator".split(),
                    "potential network accumulator impedance lodestone dynamo".split(),
                    "conducted".split(), "charged switched".split(), "energized toggled".split(),
                    "electric magnetic".split(), "galvanic ferrous".split()),
    "finance": ("money price market value".split(), "loan credit stock investor profit debt".split(),
                "mortgage lending share shareholder gain liability".split(),
                "paid".split(), "invested borrowed".split(), "financed loaned".split(),
                "rich fiscal".split(), "wealthy budgetary".split()),
}
names = list(topics)


def words(topic, variant):
    core_n, a_n, b_n, core_v, a_v, b_v, a_adj, b_adj = topics[topic]
    if variant == "A":
        return core_n + a_n, core_v + a_v, a_adj
    if variant == "B":
        return core_n + b_n, core_v + b_v, b_adj
    return core_n + a_n + b_n, core_v + a_v + b_v, a_adj + b_adj


def pick(kind, topic, variant):
    if random.random() < 0.1:
        topic = random.choice(names)
        variant = random.choice("AB")
    return random.choice(words(topic, variant)[kind])


def sentence(t, v):
    n = lambda: pick(0, t, v)
    vb = lambda: pick(1, t, v)
    a = lambda: pick(2, t, v)
    r = random.randrange(6)
    if r == 0: return f"the {a()} {n()} {vb()} the {n()} ."
    if r == 1: return f"a {n()} and a {n()} are often {a()} ."
    if r == 2: return f"the {n()} {vb()} a {a()} {n()} near the {n()} ."
    if r == 3: return f"every {n()} {vb()} the {a()} {n()} and the {n()} ."
    if r == 4: return f"in the morning the {n()} of the {n()} {vb()} a {n()} ."
    return f"most people think that the {n()} is {a()} because the {n()} {vb()} ."


corpus = os.path.join(out, "corpus")
os.makedirs(corpus, exist_ok=True)
variants = {0: "A", 1: "B", 2: "AB"}
for t in names:
    for article, v in variants.items():
        with open(os.path.join(corpus, f"{t}_{article}.txt"), "w") as f:
            for _ in range(paragraphs):
                f.write(" ".join(sentence(t, v) for _ in range(6)) + "\n\n")

with open(os.path.join(corpus, "groundtruth.tsv"), "w") as f:
    membership = {}
    for t in names:
        for group in topics[t]:
            for w in group:
                membership.setdefault(w, set()).add(t)
    for w in sorted(membership):
        f.write(w + "\t" + ",".join(sorted(membership[w])) + "\n")

with open(os.path.join(out, "queries.tsv"), "w") as f:
    qid = 0
    for t in names:
        core_n, a_n, b_n, core_v, a_v, b_v, a_adj, b_adj = topics[t]
        for variant, own, other_article in (("A", a_n + a_v + a_adj, 1), ("B", b_n + b_v + b_adj, 0)):
            for _ in range(queries_per_direction):
                q = random.sample(own, 3)
                f.write(f"q{qid}\t{t}\t{' '.join(q)}\t{t}_{other_article}.txt\n")
                qid += 1

print(f"written {len(names) * 3} articles to {corpus}, {qid} queries to {out}/queries.tsv")
