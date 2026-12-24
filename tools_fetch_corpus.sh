#!/bin/bash
# Fetches a fixed set of English Wikipedia articles (plain text) into corpus/ for reproducible training/eval.
cd "$(dirname "$0")"
mkdir -p corpus
UA="WhAI-research-corpus/0.1 (https://github.com/; local experiment)"
while read -r title; do
  [ -z "$title" ] && continue
  f="corpus/$(echo "$title" | tr ' /' '__').txt"
  [ -s "$f" ] && continue
  for attempt in 1 2 3 4 5; do
    out=$(curl -s -A "$UA" -G "https://en.wikipedia.org/w/api.php" --data-urlencode "titles=$title" \
      -d action=query -d prop=extracts -d explaintext=1 -d exsectionformat=plain -d format=json -d redirects=1 \
      | python3 -c 'import sys,json;d=json.load(sys.stdin);print(next(iter(d["query"]["pages"].values())).get("extract",""))' 2>/dev/null)
    [ -n "$out" ] && break
    sleep $((attempt * 20))
  done
  echo "$out" > "$f"; [ -n "$out" ] || rm -f "$f"
  echo "$title: $(wc -w < "$f" 2>/dev/null) words"
  sleep 2
done < corpus_titles.txt
