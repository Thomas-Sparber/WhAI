#!/usr/bin/env python3
"""Generates a small synthetic corpus with known ground truth for testing the vector space.

Six topics, each with its own nouns/verbs/adjectives. A paragraph belongs to one topic and draws
90% of its content words from it (10% noise from other topics). Function words and sentence
templates are shared by all topics, so grammar is topic independent and topic is only visible through
the content words. Deterministic (fixed seed)."""
import os, random, sys

random.seed(42)
out = sys.argv[1] if len(sys.argv) > 1 else "corpus_synth"
paragraphs_per_topic = int(sys.argv[2]) if len(sys.argv) > 2 else 40
os.makedirs(out, exist_ok=True)

topics = {
 "space":   ("rocket probe orbit planet moon comet galaxy telescope satellite crater asteroid station".split(),
             "reached left circled photographed approached entered studied launched".split(),
             "distant frozen bright silent massive cold".split()),
 "ocean":   ("whale shark reef harbor wave current island ship sailor tide anchor lagoon".split(),
             "crossed sank drifted dived surfaced charted rescued guarded".split(),
             "deep salty stormy calm vast rough".split()),
 "kitchen": ("pan recipe oven flour sauce onion soup knife spice dough butter plate".split(),
             "baked chopped stirred boiled seasoned roasted served mixed".split(),
             "warm fresh sweet crispy tasty hot".split()),
 "music":   ("guitar melody chorus drummer concert violin rhythm album singer piano band stage".split(),
             "played recorded sang composed rehearsed performed tuned released".split(),
             "loud gentle famous lively soft rhythmic".split()),
 "medicine":("doctor patient virus vaccine clinic fever surgeon therapy diagnosis tissue nurse ward".split(),
             "treated examined cured diagnosed operated prescribed monitored healed".split(),
             "chronic mild severe sterile rare acute".split()),
 "computer":("server network program kernel compiler database keyboard cache processor memory router script".split(),
             "crashed compiled stored routed executed parsed encrypted loaded".split(),
             "digital fast secure virtual binary buggy".split()),
}
names = list(topics)

def pick(kind, topic):
    t = topic if random.random() < 0.9 else random.choice(names)
    return random.choice(topics[t][kind])

def sentence(t):
    n = lambda: pick(0, t); v = lambda: pick(1, t); a = lambda: pick(2, t)
    r = random.randrange(5)
    if r == 0: return f"the {a()} {n()} {v()} the {n()} ."
    if r == 1: return f"a {n()} and a {n()} are {a()} ."
    if r == 2: return f"the {n()} {v()} a {a()} {n()} in the {n()} ."
    if r == 3: return f"every {n()} {v()} the {a()} {n()} and the {n()} ."
    return f"the {n()} of the {n()} {v()} a {n()} ."

for t in names:
    with open(os.path.join(out, f"{t}.txt"), "w") as f:
        for _ in range(paragraphs_per_topic):
            f.write(" ".join(sentence(t) for _ in range(5)) + "\n\n")
print("written", len(names), "files to", out)
