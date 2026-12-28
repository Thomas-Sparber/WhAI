#!/usr/bin/env python3
"""Synthetic corpus for the contrast test: statements with overlapping vocabulary and opposite meaning.

Every case (one line = one document) is a claim and a consequence:
  F1  "<subject> has [ | a | some | no] <symptom> today ."           (each modifier exactly equally often)
  F2  "<subject> presents [with | without] <symptom> today ."        (exactly 50/50)
  F3  "the temperature of <subject> is [high | elevated | low | reduced] ."   (exactly 25% each)
followed by "the doctor recommends <w1> and <w2> for the next few days and will call again tomorrow ."
The consequence depends on the meaning: a present symptom -> its two treatments, an absent symptom -> two of the
generic words (home, reassurance, discharge, observation); high/elevated -> cooling, fluids; low/reduced -> blankets,
warming. All consequences have the same length, so the claim length is the only length difference.

Controls built in:
- frequency: the inserted tokens no / a / some are equally frequent, with / without too, the four F3 words too
- held-out symptoms (nausea, swelling) are never negated in training; they appear only in F1 without a modifier
- --null: the consequence is chosen independently of the claim (no evidence for the meaning of no / without / low)

Writes <out>/train/case_<n>.txt (10 files), <out>/labels.tsv (head and polarity of every training claim), <out>/pairs.tsv (kind, s1, s2, head, heldout) and <out>/queries.tsv
(text, head, polarity) with unseen and seen subjects.

usage: tools_gen_contrast_corpus.py <out> [--null | --coupling p] [--seed N] [--cases N]"""
import os
import random
import sys

SUBJECTS_TRAIN = ["the patient", "the boy", "the girl", "my father", "the woman", "the man", "our son", "her mother"]
SUBJECTS_TEST = ["the child", "my aunt", "the patient", "the woman"]
TREATMENT = {"fever": ("paracetamol", "fluids"), "cough": ("syrup", "steam"), "rash": ("cream", "antihistamine"),
             "headache": ("ibuprofen", "darkness"), "diarrhea": ("salts", "broth"), "wheezing": ("inhaler", "oxygen"),
             "nausea": ("ginger", "crackers"), "swelling": ("ice", "bandage")}
HELDOUT = {"nausea", "swelling"}
NEGATIVE = ["home", "reassurance", "discharge", "observation"]
TAIL = "for the next few days and will call again tomorrow ."


def consequence(rnd, positive, words):
    w = list(words) if positive else rnd.sample(NEGATIVE, 2)
    rnd.shuffle(w)
    return f"the doctor recommends {w[0]} and {w[1]} {TAIL}"


def main():
    out = sys.argv[1]
    null = "--null" in sys.argv
    # --coupling p: with probability p the consequence follows the claim, otherwise it is drawn at random
    # (p = 1: full coupling, p = 0: the same as --null)
    # Without --coupling no extra random number is drawn, so the default and --null corpora stay identical to the
    # versions used in docs/contrast.md.
    coupling = float(sys.argv[sys.argv.index("--coupling") + 1]) if "--coupling" in sys.argv else None
    decouple = (lambda: null) if coupling is None else (lambda: rnd.random() >= coupling)
    seed = int(sys.argv[sys.argv.index("--seed") + 1]) if "--seed" in sys.argv else 1
    cases = int(sys.argv[sys.argv.index("--cases") + 1]) if "--cases" in sys.argv else 3000
    rnd = random.Random(seed)
    os.makedirs(f"{out}/train", exist_ok=True)
    symptoms = list(TREATMENT)
    # exact balance: the inserted / substituted tokens must have identical frequencies, otherwise their idf alone
    # separates contrast from control pairs. Seen symptoms: every modifier of F1 (none, a, some, no) and of F2 (with,
    # without) equally often; held-out symptoms only appear without a modifier; F3 has no "a" and its four levels
    # equally often.
    seen = [s for s in symptoms if s not in HELDOUT]
    plan = []
    per = max(1, round(cases / 42))  # one block = 24 F1 + 12 F2 + 2 held-out + 4 F3 cases; whole blocks keep the balance exact
    for _ in range(per):
        for sym in seen:
            for m in ("", "a ", "some ", "no "):
                plan.append(("F1", sym, m))
        for sym in seen:
            for p in ("with", "without"):
                plan.append(("F2", sym, p))
        for sym in sorted(HELDOUT):
            plan.append(("F1", sym, ""))
        for level in ("high", "elevated", "low", "reduced"):
            plan.append(("F3", None, level))
    rnd.shuffle(plan)
    lines, labels = [], []
    for frame, sym, mod in plan:
        subj = rnd.choice(SUBJECTS_TRAIN)
        if frame == "F3":
            level = mod
            positive = level in ("high", "elevated")
            labels.append(("temperature", int(positive)))
            claim = f"the temperature of {subj} is {level} ."
            if decouple():
                positive = rnd.random() < 0.5
            words = ["cooling", "fluids"] if positive else ["blankets", "warming"]
            rnd.shuffle(words)
            lines.append(f"{claim} the doctor recommends {words[0]} and {words[1]} {TAIL}")
            continue
        if frame == "F1":
            claim = f"{subj} has {mod}{sym} today ."
            positive = mod != "no "
        else:
            claim = f"{subj} presents {mod} {sym} today ."
            positive = mod == "with"
        labels.append((sym, int(positive)))
        if decouple():
            positive = rnd.random() < 0.5
        lines.append(f"{claim} {consequence(rnd, positive, TREATMENT[sym])}")
    with open(f"{out}/labels.tsv", "w") as lab:
        lab.write("file\tline\thead\tclaim_polarity\n")
        for f in range(10):
            with open(f"{out}/train/case_{f}.txt", "w") as fh:
                fh.write("\n".join(lines[f::10]) + "\n")
            for n, i in enumerate(range(f, len(lines), 10)):
                lab.write(f"case_{f}.txt\t{n}\t{labels[i][0]}\t{labels[i][1]}\n")

    with open(f"{out}/pairs.tsv", "w") as fh:
        fh.write("kind\ts1\ts2\thead\theldout\n")
        for subj in SUBJECTS_TEST:
            for sym in symptoms:
                h = int(sym in HELDOUT)
                fh.write(f"neg_insert\t{subj} has {sym} today .\t{subj} has no {sym} today .\t{sym}\t{h}\n")
                fh.write(f"ctrl_insert\t{subj} has {sym} today .\t{subj} has some {sym} today .\t{sym}\t{h}\n")
                fh.write(f"ctrl_insert\t{subj} has {sym} today .\t{subj} has a {sym} today .\t{sym}\t{h}\n")
                fh.write(f"neg_subst\t{subj} presents with {sym} today .\t{subj} presents without {sym} today .\t{sym}\t{h}\n")
                fh.write(f"ctrl_subst\t{subj} has a {sym} today .\t{subj} has some {sym} today .\t{sym}\t{h}\n")
            for a, b, kind in (("high", "low", "antonym"), ("elevated", "reduced", "antonym"),
                               ("high", "elevated", "ctrl_synonym"), ("low", "reduced", "ctrl_synonym")):
                fh.write(f"{kind}\tthe temperature of {subj} is {a} .\tthe temperature of {subj} is {b} .\ttemperature\t0\n")

    with open(f"{out}/queries.tsv", "w") as fh:
        fh.write("text\thead\tpolarity\theldout\n")
        for subj in SUBJECTS_TEST:
            for sym in symptoms:
                h = int(sym in HELDOUT)
                fh.write(f"{subj} has {sym} today .\t{sym}\t1\t{h}\n{subj} has no {sym} today .\t{sym}\t0\t{h}\n")
                fh.write(f"{subj} presents with {sym} today .\t{sym}\t1\t{h}\n{subj} presents without {sym} today .\t{sym}\t0\t{h}\n")
    print(f"{out}: {cases} cases{' (null: consequences independent of the claim)' if null else ''}")


if __name__ == "__main__":
    main()
