#!/usr/bin/env python3
"""Builds the URL list of the medical corpus for "whai crawl-list".

For every disease name in medical_conditions.txt:
- Wikipedia: the canonical article (Wikipedia API, redirects resolved)
- MedlinePlus: the health topic page, found with the official MedlinePlus web service (wsearch.nlm.nih.gov,
  db=healthTopics). The best hit must contain the disease name or one of its alternatives in its title;
  otherwise the disease gets no MedlinePlus page (reported, never guessed).

Output (tab separated): <disease>__wikipedia<TAB><url> and <disease>__medlineplus<TAB><url>, plus a report of missing
pages on stderr. Polite: one request per second.

usage: tools_build_medical_list.py medical_conditions.txt [existing list to resume] > medical_urls.tsv"""
import json
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET

UA = "WhAI-research-crawler/0.2 (local research; corpus list builder)"


def get(url):
    """GET with backoff: on HTTP 429 / 503 wait 30, 60, 120 ... seconds (Retry-After if the server sends one)."""
    for attempt in range(6):
        req = urllib.request.Request(url, headers={"User-Agent": UA})
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                return r.read().decode("utf-8")
        except urllib.error.HTTPError as e:
            if e.code not in (429, 503) or attempt == 5:
                raise
            wait = int(e.headers.get("Retry-After", "0") or 0) or 30 * 2 ** attempt
            print(f"HTTP {e.code}, waiting {wait} s", file=sys.stderr)
            time.sleep(wait)


def wikipedia_url(title):
    q = urllib.parse.urlencode({"action": "query", "titles": title, "redirects": 1, "format": "json"})
    data = json.loads(get("https://en.wikipedia.org/w/api.php?" + q))
    for page in data["query"]["pages"].values():
        if "missing" in page:
            return None
        return "https://en.wikipedia.org/wiki/" + urllib.parse.quote(page["title"].replace(" ", "_"))
    return None


def norm(s):
    return re.sub(r"[^a-z0-9 ]", " ", s.lower()).split()


def medlineplus_url(names):
    q = urllib.parse.urlencode({"db": "healthTopics", "term": names[0], "retmax": 5})
    root = ET.fromstring(get("https://wsearch.nlm.nih.gov/ws/query?" + q))
    for doc in root.iter("document"):
        url = doc.get("url")
        title = ""
        for c in doc.iter("content"):
            if c.get("name") == "title":
                title = re.sub(r"<[^>]+>", "", c.text or "")
        t = " ".join(norm(title))
        if any(" ".join(norm(n)) in t for n in names) and url and url.startswith("https://medlineplus.gov/") \
                and "/ency/" not in url and "/spanish/" not in url:
            return url, title
    return None, None


def main():
    missing = []
    done = set()
    if len(sys.argv) > 2:
        for line in open(sys.argv[2]):
            if "__" in line:
                print(line.rstrip("\n"))
                done.add(line.split("__")[0])
    for line in open(sys.argv[1]):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        # id | Wikipedia title | MedlinePlus search names (alternatives separated by ;)
        ident, wiki_title, ml_names = [x.strip() for x in line.split("|")]
        if ident in done:
            continue
        w = wikipedia_url(wiki_title)
        time.sleep(2)
        m, mtitle = medlineplus_url([n.strip() for n in ml_names.split(";")])
        time.sleep(2)
        if w:
            print(f"{ident}__wikipedia\t{w}")
        else:
            missing.append(f"{ident}: Wikipedia")
        if m:
            print(f"{ident}__medlineplus\t{m}")
            print(f"{ident}: {w} | {m} ({mtitle})", file=sys.stderr)
        else:
            missing.append(f"{ident}: MedlinePlus")
        sys.stdout.flush()
    print("missing: " + (", ".join(missing) if missing else "none"), file=sys.stderr)


if __name__ == "__main__":
    main()
