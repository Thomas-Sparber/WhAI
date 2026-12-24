#!/usr/bin/env python3
"""Synthetic corpus with known concepts, for fast evaluation of dreaming.

- 8 topics, each with its own nouns, verbs and adjectives (the "concepts")
- every topic is written in 3 "articles" (sources), so a concept exists in several sources
- shared function words and sentence templates: grammar carries no topic information
- polysemous words belong to two topics (e.g. "current": electricity and ocean)
- 10% of the content words of a sentence come from a random other topic (noise)

Writes <out>/<topic>_<n>.txt (paragraphs separated by blank lines, like train-corpus expects)
and <out>/groundtruth.tsv: word <TAB> comma separated topics (function words are not listed).
Deterministic for a given seed."""
import os, random, sys

out = sys.argv[1] if len(sys.argv) > 1 else "corpus_concepts"
paragraphs = int(sys.argv[2]) if len(sys.argv) > 2 else 30
seed = int(sys.argv[3]) if len(sys.argv) > 3 else 7
random.seed(seed)

topics = {
    "space":       ("rocket probe orbit planet moon comet galaxy telescope satellite crater asteroid astronaut".split(),
                    "launched orbited photographed approached landed observed".split(),
                    "distant frozen bright massive lunar cosmic".split()),
    "ocean":       ("whale shark reef harbor wave island ship sailor tide anchor lagoon dolphin".split(),
                    "sailed sank drifted dived surfaced charted".split(),
                    "deep salty stormy calm coastal tropical".split()),
    "kitchen":     ("pan recipe oven flour sauce onion soup knife spice dough butter plate".split(),
                    "baked chopped stirred boiled seasoned roasted".split(),
                    "warm fresh sweet crispy tasty spicy".split()),
    "music":       ("guitar melody chorus drummer concert violin rhythm album singer piano band stage".split(),
                    "played recorded sang composed rehearsed performed".split(),
                    "loud gentle famous lively acoustic melodic".split()),
    "medicine":    ("doctor patient virus vaccine clinic fever surgeon therapy diagnosis tissue nurse ward".split(),
                    "treated examined cured diagnosed operated prescribed".split(),
                    "chronic mild severe sterile clinical acute".split()),
    "computer":    ("server network program kernel compiler database keyboard cache processor memory router script".split(),
                    "crashed compiled stored routed executed parsed".split(),
                    "digital fast secure virtual binary buggy".split()),
    "electricity": ("voltage circuit battery wire resistor charge magnet generator transformer cable socket fuse".split(),
                    "conducted switched charged powered grounded insulated".split(),
                    "electric magnetic positive negative static insulated".split()),
    "finance":     ("money loan credit stock market investor price profit debt tax budget coin".split(),
                    "invested borrowed traded saved paid lent".split(),
                    "rich poor monetary fiscal profitable cheap".split()),
}

# polysemous nouns: one word, two topics
polysemous = {
    "current": ("electricity", "ocean"),
    "bank": ("finance", "ocean"),
    "virus": ("medicine", "computer"),
    "pitch": ("music", "finance"),
    "star": ("space", "music"),
    "cell": ("medicine", "electricity"),
}
for word, (t1, t2) in polysemous.items():
    for t in (t1, t2):
        if word not in topics[t][0]:
            topics[t][0].append(word)

names = list(topics)


def pick(kind, topic):
    t = topic if random.random() < 0.9 else random.choice(names)
    return random.choice(topics[t][kind])


def sentence(t):
    n = lambda: pick(0, t)
    v = lambda: pick(1, t)
    a = lambda: pick(2, t)
    r = random.randrange(6)
    if r == 0: return f"the {a()} {n()} {v()} the {n()} ."
    if r == 1: return f"a {n()} and a {n()} are often {a()} ."
    if r == 2: return f"the {n()} {v()} a {a()} {n()} near the {n()} ."
    if r == 3: return f"every {n()} {v()} the {a()} {n()} and the {n()} ."
    if r == 4: return f"in the morning the {n()} of the {n()} {v()} a {n()} ."
    return f"most people think that the {n()} is {a()} because the {n()} {v()} ."


os.makedirs(out, exist_ok=True)
for t in names:
    for article in range(3):
        with open(os.path.join(out, f"{t}_{article}.txt"), "w") as f:
            for _ in range(paragraphs):
                f.write(" ".join(sentence(t) for _ in range(6)) + "\n\n")

with open(os.path.join(out, "groundtruth.tsv"), "w") as f:
    membership = {}
    for t in names:
        for kind in range(3):
            for w in topics[t][kind]:
                membership.setdefault(w, set()).add(t)
    for w in sorted(membership):
        f.write(w + "\t" + ",".join(sorted(membership[w])) + "\n")

print(f"written {len(names) * 3} articles, {len(membership)} concept words to {out}")
