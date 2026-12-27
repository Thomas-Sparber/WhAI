# Crawler: site profiles and parsing

## What went wrong before

On the Wikipedia page "Apple", the old crawler returned 286 chunks, and 187 of them were not article text:

- the main menu, the table of contents and "Toggle … subsection" buttons,
- 208 language names, literature references, the list of apple varieties, Wikidata ids and the page footer,
- HTML entities stayed encoded (`Avañe&#039;ẽ`), and one chunk had 27,708 characters.

The filter of the trainer (more than 100 characters and a '.') let references and the footer through.

There were two causes:

1. **No notion of "content".** The crawler took the text of every element of a list of tags (`div`, `span`, `li`,
   ...), so menus and footers counted as well.
2. **The HTML parser (TinyHTML++)** ends a tag at the next `>`, also inside quoted attribute values. Wikipedia stores JSON
   with markup in `data-mw='…'` attributes, so the tree was cut in the middle. On the Apple page the content area was
   closed after the section "Cultivars", and all later sections ended up outside of it. A `<p>` was also not closed by
   the next block, and the parser copies substrings recursively (quadratic time on large pages).

## What the crawler does now

- **The HTML parser (TinyHTML++, repaired)** builds the tree with the HTML rules that matter in practice:
  - quoted attributes may contain `>`,
  - void elements (`br`, `img`, …) have no children,
  - `script`, `style` and `title` hold raw text,
  - `</p>`, `</li>`, `</td>` and similar end tags are implied,
  - an end tag closes the nearest open element with that name, and a stray end tag is ignored.

  It runs in linear time. These rules now live in TinyHTML++ itself (submodule commit `1876223`, branch
  `robust-parser`, with its own tests: `cd libs/tinyhtmlpp && make test`); `include/htmltree.hpp` only calls it.
- **`include/siteprofile.hpp`**: a *site profile* says where the article is and how it becomes paragraphs:

| key | meaning | Wikipedia | MedlinePlus |
|---|---|---|---|
| `url_prefix` | pages the profile applies to | `https://en.wikipedia.org/wiki/` | `https://medlineplus.gov/` |
| `content` | selector(s) of the content root; nothing outside counts | `div#mw-content-text div.mw-parser-output` | `div#topic-summary` |
| `exclude` | subtrees inside the content that are never text | infoboxes, tables, references, navboxes, figures, edit links, … | page actions |
| `stop_headings` | a heading with this text ends the article | See also, References, Notes, Further reading, External links, … | |
| `follow`, `skip_link` | links the crawler may follow | `/wiki/` without Special:, File:, Category:, … | not /ency/, /spanish/ |
| `title_suffix` | removed from the page title | ` - Wikipedia` | ` \| MedlinePlus` |
| `list_item_max` | lists with short items become one paragraph, joined to a paragraph ending in ':' | 150 | 150 |
| `delay_ms` | pause between two downloads from the site | 1000 | 2000 |

  Selectors: `tag`, `.class`, `#id`, combinations (`div.a#b`) and descendant chains (`div#x div.y`). There is also a
  `generic` profile (`article`, `main`, `div#content`, else `body`, without `nav`, `header`, `footer`, forms, tables).
- **Paragraphs**: every block element (`p`, `blockquote`, `dd`, a list) is one paragraph. Inline markup is joined
  without losing spaces, entities are decoded, whitespace is normalized, and spaces before punctuation that come from
  markup boundaries are removed. Headings are structure, not paragraphs.
- **Bot checks and access walls** ("Checking your browser", reCAPTCHA, "Just a moment…", Cloudflare challenge
  elements) yield no text, are not cached, and are reported as HTTP 403. NCBI Bookshelf answers this crawler with such
  a page, so StatPearls could not be used.
- **Politeness**: descriptive user agent, one request per `delay_ms` and site. Only HTTP 200 is cached (before, error
  pages were cached as well).

## Usage

```sh
./whai extract https://en.wikipedia.org/wiki/Appendicitis          # shows the paragraphs a profile extracts
./whai extract page.html --profile myprofile.txt                    # a saved page with an own profile
./whai crawl-list urls.tsv corpus/ --cache cache/                   # one corpus file per URL, corpus/sources.tsv
./whai crawl 15                                                     # breadth-first crawl (profiles + link rules)
```

`urls.tsv`: one `label<TAB>url` per line. `crawl-list` writes `<label>.txt` with one paragraph per line and records URL,
profile, HTTP status, whether a content root was found and the number of paragraphs in `sources.tsv`. Pages without
content are skipped and listed.

**A new site** needs a profile file:

```
name = mysite
url_prefix = https://www.example.org/articles/
content = main article.post
exclude = .share .related figure table
stop_headings = References|Comments
follow = https://www.example.org/articles/
delay_ms = 2000
```

Check it with `whai extract <url> --profile mysite.txt` before crawling: the first paragraph must be the start of the
article, and no menu, cookie text or footer may appear. "content root found: NO" means that the selector does not
match, or that the site shows a bot check.

## Tests

`test_site_profile` (offline) tests the parser and the extraction on small snippets and on saved real pages in
`testdata/crawler/`:

- **Wikipedia "Apple":** 84 paragraphs, 79 of them prose. The first paragraph is "An apple is the round, edible fruit
  …", the last section before "See also" is included, and none of the old junk strings appear.
- **MedlinePlus "Asthma":** only the NLM summary, lists joined to their introduction.
- **A CAPTCHA page:** no text.

On the 199 pages of the medical corpus, the crawler wrote 9,830 paragraphs. A check for reference markers,
`[edit]`, entities, navigation, cookie and license texts found nothing.
