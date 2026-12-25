#!/usr/bin/env python3
"""Synthetic corpus with a two-level concept hierarchy, to test whether higher brain levels hold more abstract concepts.

- 2 super topics (science, everyday), each with 4 topics; every topic has 3 articles
- topic words (nouns, verbs, adjectives) and super topic words that occur in all topics of the super topic
- every sentence contains topic words and one super topic word; 10% noise words from other topics

Writes <out>/<topic>_<n>.txt and two ground truth files for eval_clusters:
  groundtruth_topic.tsv  topic words -> topic (super topic words are not listed)
  groundtruth_super.tsv  topic and super topic words -> super topic
Deterministic for a given seed."""
import os, random, sys

out = sys.argv[1] if len(sys.argv) > 1 else "corpus_hierarchy"
paragraphs = int(sys.argv[2]) if len(sys.argv) > 2 else 30
seed = int(sys.argv[3]) if len(sys.argv) > 3 else 3
random.seed(seed)

supers = {
    "science": ("research experiment laboratory theory measurement analysis scientist method".split(), {
        "space": ("rocket probe orbit planet moon comet galaxy telescope".split(), "launched orbited observed".split(), "distant cosmic".split()),
        "medicine": ("doctor patient virus vaccine clinic fever surgeon therapy".split(), "treated examined cured".split(), "chronic acute".split()),
        "computer": ("server network program kernel compiler database cache router".split(), "compiled executed parsed".split(), "digital virtual".split()),
        "electricity": ("voltage circuit battery wire resistor magnet generator cable".split(), "conducted charged switched".split(), "electric magnetic".split()),
    }),
    "everyday": ("family weekend holiday friend neighbour evening household children".split(), {
        "ocean": ("whale shark reef harbor wave island ship sailor".split(), "sailed dived drifted".split(), "salty stormy".split()),
        "kitchen": ("pan recipe oven flour sauce onion soup dough".split(), "baked stirred boiled".split(), "tasty fresh".split()),
        "music": ("guitar melody chorus drummer concert violin album singer".split(), "played sang recorded".split(), "loud melodic".split()),
        "finance": ("money loan credit stock investor profit debt budget".split(), "invested borrowed paid".split(), "rich fiscal".split()),
    }),
}
topic_of = {t: s for s, (_, ts) in supers.items() for t in ts}
topics = {t: v for s, (_, ts) in supers.items() for t, v in ts.items()}
names = list(topics)


def pick(kind, topic):
    t = topic if random.random() < 0.9 else random.choice(names)
    return random.choice(topics[t][kind])


def superword(topic):
    s = topic_of[topic] if random.random() < 0.9 else random.choice(list(supers))
    return random.choice(supers[s][0])


def sentence(t):
    n = lambda: pick(0, t)
    v = lambda: pick(1, t)
    a = lambda: pick(2, t)
    s = lambda: superword(t)
    r = random.randrange(5)
    if r == 0: return f"the {a()} {n()} {v()} the {n()} during the {s()} ."
    if r == 1: return f"a {n()} and a {n()} are part of every {s()} ."
    if r == 2: return f"the {s()} shows that the {n()} {v()} a {a()} {n()} ."
    if r == 3: return f"in the {s()} the {n()} of the {n()} {v()} a {n()} ."
    return f"most people think that the {n()} is {a()} because the {s()} {v()} ."


os.makedirs(out, exist_ok=True)
for t in names:
    for article in range(3):
        with open(os.path.join(out, f"{t}_{article}.txt"), "w") as f:
            for _ in range(paragraphs):
                f.write(" ".join(sentence(t) for _ in range(6)) + "\n\n")

with open(os.path.join(out, "groundtruth_topic.tsv"), "w") as ft, open(os.path.join(out, "groundtruth_super.tsv"), "w") as fs:
    for t in names:
        for group in topics[t]:
            for w in group:
                ft.write(f"{w}\t{t}\n")
                fs.write(f"{w}\t{topic_of[t]}\n")
    for s, (words, _) in supers.items():
        for w in words:
            fs.write(f"{w}\t{s}\n")
print(f"written {len(names) * 3} articles to {out}")
