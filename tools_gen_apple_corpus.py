#!/usr/bin/env python3
"""Small corpus for the README example "apple": the fruit and the company.

Writes <outdir>/fruit_<n>.txt and <outdir>/tech_<n>.txt, one paragraph per line. Both senses use the word "apple"
and the same function words; everything else comes from the vocabulary of the sense. Deterministic (seed 1).

usage: tools_gen_apple_corpus.py <outdir> [documents per sense=3] [paragraphs per document=8] [seed=1] [tech-first]

tech-first: name the files a_tech_<n> and b_fruit_<n>, so the technology documents are read first."""
import os
import random
import sys

FRUIT = {
    "subject": ["the farmer", "my grandmother", "the orchard", "a child", "the baker", "our neighbour"],
    "verb": ["picks", "eats", "bakes", "harvests", "slices", "presses"],
    "object": ["a red apple", "a sweet apple", "the ripe apple", "a crisp apple", "a green apple"],
    "detail": ["from the old tree", "for a warm pie", "into fresh juice", "for the autumn market",
               "with cinnamon and sugar", "before the first frost"],
    "extra": ["The tree blossoms in spring and the fruit ripens in autumn.",
              "Cider and juice are pressed from the harvest.",
              "Pears and cherries grow in the same orchard.",
              "The pie needs butter, flour and sugar.",
              "Bees visit the blossom of every fruit tree."],
}
TECH = {
    "subject": ["the company", "a developer", "the engineer", "a customer", "the designer", "our team"],
    "verb": ["releases", "buys", "updates", "programs", "designs", "launches"],
    "object": ["a new apple iphone", "the apple laptop", "an apple computer", "the apple software",
               "an apple device"],
    "detail": ["with a faster chip", "in the online store", "for the next keynote", "with a better camera",
               "after the software update", "for millions of users"],
    "extra": ["The keynote shows the new chip and the operating system.",
              "Developers write software for the phone and the laptop.",
              "Microsoft and Google also build computers and software.",
              "The store sells the device with a charger and a cable.",
              "Engineers test every update before the release."],
}


def paragraph(vocab, rnd):
    sentences = []
    for _ in range(4):
        s = f"{rnd.choice(vocab['subject'])} {rnd.choice(vocab['verb'])} {rnd.choice(vocab['object'])} " \
            f"{rnd.choice(vocab['detail'])}."
        sentences.append(s[0].upper() + s[1:])
    sentences.insert(rnd.randrange(len(sentences) + 1), rnd.choice(vocab["extra"]))
    return " ".join(sentences)


def main():
    out = sys.argv[1]
    docs = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    paragraphs = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    tech_first = len(sys.argv) > 5 and sys.argv[5] == "tech-first"
    rnd = random.Random(seed)
    os.makedirs(out, exist_ok=True)
    for name, vocab in (("fruit", FRUIT), ("tech", TECH)):
        for d in range(docs):
            prefix = ("b_" if name == "fruit" else "a_") if tech_first else ""
            with open(os.path.join(out, f"{prefix}{name}_{d}.txt"), "w") as f:
                for _ in range(paragraphs):
                    f.write(paragraph(vocab, rnd) + "\n")
    print(f"written {2 * docs} documents with {paragraphs} paragraphs to {out}")


if __name__ == "__main__":
    main()
