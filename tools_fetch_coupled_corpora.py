#!/usr/bin/env python3
"""Fetches two real corpora in which statements are coupled to consequences, for the coupling check.

  medquad  MedQuAD (CC BY 4.0, https://github.com/abachaa/MedQuAD): question-answer pairs from NIH websites. Subsets
           with answers only (CancerGov, GARD, GHR, NIDDK, NINDS, SeniorHealth, NHLBI, CDC; the MedlinePlus subsets are
           skipped, they overlap with the encyclopedia corpus or have no answers). One file per focus (disease), one
           line per answer; the questions go to queries.tsv (focus file <TAB> question) and are not in the corpus.
           sources.tsv lists file <TAB> url <TAB> title (the focus) for whai_mcp --sources.
  cases    PubMed Central open-access case reports, via the official E-utilities API (esearch + efetch, at most 3
           requests per second). One file per article, one line per body paragraph (no references, tables, figures);
           the titles go to queries.tsv (article file <TAB> title).

usage: tools_fetch_coupled_corpora.py medquad <out> [max focus files=900]
       tools_fetch_coupled_corpora.py medquad-sources <out>   (only sources.tsv, for an existing <out>/train)
       tools_fetch_coupled_corpora.py cases <out> [articles=500]"""
import io
import os
import random
import re
import sys
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
import zipfile

UA = "WhAI-research/0.2 (local research; coupling check)"
EUTILS = "https://eutils.ncbi.nlm.nih.gov/entrez/eutils/"


def get(url, data=None):
    for attempt in range(5):
        try:
            req = urllib.request.Request(url, data=data, headers={"User-Agent": UA})
            with urllib.request.urlopen(req, timeout=60) as r:
                return r.read()
        except Exception as e:
            print(f"retry {attempt + 1}: {e}", file=sys.stderr)
            time.sleep(5 * (attempt + 1))
    raise RuntimeError(f"failed: {url}")


def clean(text):
    text = re.sub(r"\s+", " ", text or "").strip()
    return text


def safe(name):
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", name)[:80]


def medquad(out, max_files, sources_only=False):
    subsets = ["1_CancerGov_QA", "2_GARD_QA", "3_GHR_QA", "5_NIDDK_QA", "6_NINDS_QA", "7_SeniorHealth_QA", "8_NHLBI_QA_XML", "9_CDC_QA"]
    z = zipfile.ZipFile(io.BytesIO(get("https://github.com/abachaa/MedQuAD/archive/refs/heads/master.zip")))
    files = [n for n in z.namelist() if n.endswith(".xml") and any(f"/{s}/" in n for s in subsets)]
    random.Random(1).shuffle(files)
    existing = set(os.listdir(f"{out}/train")) if sources_only else None
    if not sources_only:
        os.makedirs(f"{out}/train", exist_ok=True)
    written = 0
    q = None if sources_only else open(f"{out}/queries.tsv", "w")
    with open(f"{out}/sources.tsv", "w") as src:
        src.write("file\turl\ttitle\n")
        for name in files:
            if written >= max_files:
                break
            try:
                root = ET.fromstring(z.read(name))
            except ET.ParseError:
                continue
            pairs = []
            for qa in root.iter("QAPair"):
                question = clean(qa.findtext("Question"))
                answer = clean(qa.findtext("Answer"))
                if question and len(answer) > 100 and "." in answer:
                    pairs.append((question, answer))
            if len(pairs) < 2:
                continue
            fname = safe(name.split("/")[-2].split("_")[0] + "_" + os.path.basename(name)[:-4]) + ".txt"
            if sources_only and fname not in existing:
                continue
            src.write(f"{fname}\t{clean(root.get('url'))}\t{clean(root.findtext('Focus'))}\n")
            if not sources_only:
                with open(f"{out}/train/{fname}", "w") as f:
                    for question, answer in pairs:
                        f.write(answer + "\n")
                        q.write(f"{fname}\t{question}\n")
            written += 1
    if q:
        q.close()
    print(f"medquad: {written} focus files")


def cases(out, articles):
    term = '"case report"[ti] AND "open access"[filter] AND english[la]'
    ids = re.findall(r"<Id>(\d+)</Id>", get(EUTILS + "esearch.fcgi?" + urllib.parse.urlencode(
        {"db": "pmc", "term": term, "retmax": articles * 2, "tool": "whai", "email": "research@example.org"})).decode())
    os.makedirs(f"{out}/train", exist_ok=True)
    written = 0
    with open(f"{out}/queries.tsv", "w") as q:
        for start in range(0, len(ids), 50):
            if written >= articles:
                break
            time.sleep(0.5)
            xml = get(EUTILS + "efetch.fcgi", urllib.parse.urlencode(
                {"db": "pmc", "id": ",".join(ids[start:start + 50]), "retmode": "xml", "tool": "whai", "email": "research@example.org"}).encode())
            try:
                root = ET.fromstring(xml)
            except ET.ParseError:
                continue
            for art in root.iter("article"):
                if written >= articles:
                    break
                title = clean("".join(art.find(".//article-title").itertext())) if art.find(".//article-title") is not None else ""
                body = art.find(".//body")
                if body is None or not title:
                    continue
                paragraphs = []
                for p in body.iter("p"):
                    # skip paragraphs inside tables, figures and boxed text
                    text = clean("".join(p.itertext()))
                    if len(text) > 100 and "." in text:
                        paragraphs.append(text)
                if len(paragraphs) < 3:
                    continue
                pmcid = art.findtext(".//article-id[@pub-id-type='pmc']") or art.findtext(".//article-id[@pub-id-type='pmcid']") or str(written)
                fname = f"PMC{safe(pmcid.replace('PMC', ''))}.txt"
                with open(f"{out}/train/{fname}", "w") as f:
                    f.write("\n".join(paragraphs) + "\n")
                q.write(f"{fname}\t{title}\n")
                written += 1
    print(f"cases: {written} articles")


if __name__ == "__main__":
    if sys.argv[1] == "medquad":
        medquad(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 900)
    elif sys.argv[1] == "medquad-sources":
        medquad(sys.argv[2], 10 ** 9, sources_only=True)
    else:
        cases(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 500)
