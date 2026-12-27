// Hypothesis: with a site profile the crawler extracts exactly the article text, as clean paragraphs.
// Offline: small HTML snippets and real pages saved in testdata/crawler/ (see the README there).
#include <htmltree.hpp>
#include <siteprofile.hpp>

#include <fstream>
#include <iostream>
#include <sstream>

static int failures = 0;
#define CHECK(cond) do { if(!(cond)) { std::cout<<"FAIL line "<<__LINE__<<": " #cond<<std::endl; ++failures; } } while(0)

static HTMLelement parse(const std::string &html)
{
	return site::parseHtml(html);
}

// first element with this tag (depth first)
static const HTMLelement* findTag(const HTMLelement &e, const std::string &tag)
{
	if(e.type == HTMLelement::tag && e.name == tag)return &e;
	for(const HTMLelement &c : e.children)if(const HTMLelement *f = findTag(c, tag))return f;
	return nullptr;
}

static std::size_t countTag(const HTMLelement &e, const std::string &tag)
{
	std::size_t n = (e.type == HTMLelement::tag && e.name == tag) ? 1 : 0;
	for(const HTMLelement &c : e.children)n += countTag(c, tag);
	return n;
}

static std::string readFile(const std::string &path)
{
	std::ifstream in(path, std::ios::binary);
	return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static bool anyContains(const std::vector<std::string> &v, const std::string &s)
{
	for(const std::string &p : v)if(p.find(s) != std::string::npos)return true;
	return false;
}

static std::string dataDir()
{
	for(const char *d : {"testdata/crawler/", "../testdata/crawler/"})
	{
		std::ifstream f(std::string(d) + "captcha.html");
		if(f)return d;
	}
	return "testdata/crawler/";
}

int main()
{
	using namespace site;

	// 1. entities and spaces
	CHECK(decodeEntities("tight&#039;ness") == "tight'ness");
	CHECK(decodeEntities("a &amp; b &lt;c&gt;") == "a & b <c>");
	CHECK(decodeEntities("1990&#x2013;2000") == "1990\xE2\x80\x93" "2000");
	CHECK(decodeEntities("x&nbsp;y") == "x y");
	CHECK(decodeEntities("re&shy;port") == "report");
	CHECK(decodeEntities("&unknown; & alone") == "&unknown; & alone");
	CHECK(normalizeSpace("  a \n\t b  ") == "a b");
	CHECK(normalizeSpace("a\xC2\xA0" "b") == "a b");

	// 1b. the HTML parser
	{
		// '>' and '<' inside quoted attribute values (Wikipedia's data-mw JSON) must not end the tag
		HTMLelement doc = parse("<div id=\"a\" data-mw='{\"x\":\"<ref>1</ref> > 2\"}'><p>text</p></div><p>after</p>");
		const HTMLelement *div = findTag(doc, "div");
		CHECK(div && div->metaData.at("id") == "a");
		CHECK(div && div->metaData.at("data-mw") == "{\"x\":\"<ref>1</ref> > 2\"}");
		CHECK(div && countTag(*div, "p") == 1);
		CHECK(countTag(doc, "p") == 2);
		// <p> is closed by the next block, <li> by the next <li>, void elements have no children
		doc = parse("<P CLASS=x>one<p>two<div>three</div><ul><li>a<li>b<br>c</ul><img src=x><span>s</span>");
		CHECK(countTag(doc, "p") == 2);
		const HTMLelement *p1 = findTag(doc, "p");
		CHECK(p1 && p1->children.size() == 1 && p1->metaData.at("class") == "x");
		const HTMLelement *ul = findTag(doc, "ul");
		CHECK(ul && ul->children.size() == 2);
		const HTMLelement *img = findTag(doc, "img");
		CHECK(img && img->children.empty());
		// stray end tags are ignored, an end tag closes the nearest open element of that name
		doc = parse("<div id=o><div id=i></span>x</div>y</p></div><b>z</b>");
		const HTMLelement *outer = findTag(doc, "div");
		CHECK(outer && outer->metaData.at("id") == "o" && countTag(*outer, "b") == 0 && countTag(*outer, "div") == 2);
		// script / style are raw text; comments and doctype are dropped; a lone '<' is text
		doc = parse("<!DOCTYPE html><!-- <p>no</p> --><script>if(a<b){x='</div>';}</script><p>a < b &amp; c</p>");
		CHECK(countTag(doc, "p") == 1 && countTag(doc, "div") == 0);
		const HTMLelement *para = findTag(doc, "p");
		CHECK(para && !para->children.empty() && para->children.front().content == "a < b &amp; c");
		// href entities are decoded
		doc = parse("<a href=\"/w/index.php?a=1&amp;b=2\">l</a>");
		const HTMLelement *a = findTag(doc, "a");
		CHECK(a && a->metaData.at("href") == "/w/index.php?a=1&b=2");
	}

	// 2. selectors
	{
		HTMLelement doc = parse("<div id=\"outer\"><div class=\"x mw-parser-output\"><p>in</p></div></div><div class=\"mw-parser-output\"><p>out</p></div>");
		SiteProfile p = SiteProfile::fromString("content = div#outer div.mw-parser-output\n");
		ExtractedPage page = extract(doc, p);
		CHECK(page.contentFound);
		CHECK(page.paragraphs.size() == 1 && page.paragraphs[0] == "in");
		Selector s = parseSelector("td.a.b#c");
		CHECK(s.chain.size() == 1 && s.chain[0].tag == "td" && s.chain[0].classes.size() == 2 && s.chain[0].id == "c");
	}

	// 3. paragraphs: inline markup, excluded parts, entities, spaces before punctuation
	{
		HTMLelement doc = parse("<html><head><title>Asthma | MedlinePlus</title></head><body><div id=\"c\">"
			"<p>wheezing, <a href=\"x\">coughing</a>, and tight&#039;ness<sup class=\"reference\">[1]</sup> .</p>"
			"<p><span class=\"mw-editsection\">[edit]</span>Second <b>paragraph</b> ( here ).</p>"
			"<script>var p = '<p>never</p>';</script><style>p{}</style>"
			"<div class=\"infobox\"><p>Infobox text</p></div>"
			"<p>unclosed one<p>unclosed two</div></body></html>");
		SiteProfile p = SiteProfile::fromString("content = div#c\nexclude = .reference .mw-editsection .infobox\ntitle_suffix =  | MedlinePlus\n");
		ExtractedPage page = extract(doc, p);
		CHECK(page.title == "Asthma");
		CHECK(page.paragraphs.size() == 4);
		if(page.paragraphs.size() == 4)
		{
			CHECK(page.paragraphs[0] == "wheezing, coughing, and tight'ness.");
			CHECK(page.paragraphs[1] == "Second paragraph (here).");
			CHECK(page.paragraphs[2] == "unclosed one");
			CHECK(page.paragraphs[3] == "unclosed two");
		}
		CHECK(!anyContains(page.paragraphs, "never"));
		CHECK(!anyContains(page.paragraphs, "Infobox"));
	}

	// 4. lists: short items become one paragraph and join a paragraph that ends with ':'; long items stay separate
	{
		HTMLelement doc = parse("<div id=\"c\"><p>They can include:</p><ul><li>Dust mites</li><li>Mold.</li><li>Pets<ul><li>cats</li><li>dogs</li></ul></li></ul>"
			"<p>Next.</p><ol><li>" + std::string(200, 'x') + "</li><li>short</li></ol></div>");
		SiteProfile p = SiteProfile::fromString("content = div#c\n");
		ExtractedPage page = extract(doc, p);
		CHECK(page.paragraphs.size() == 4);
		if(page.paragraphs.size() == 4)
		{
			CHECK(page.paragraphs[0] == "They can include: Dust mites; Mold; Pets cats, dogs.");
			CHECK(page.paragraphs[1] == "Next.");
			CHECK(page.paragraphs[2] == std::string(200, 'x'));
			CHECK(page.paragraphs[3] == "short");
		}
	}

	// 5. stop headings end the article; other headings are not paragraphs
	{
		HTMLelement doc = parse("<div id=\"c\"><h2>Uses</h2><p>Text.</p><div class=\"mw-heading\"><h2 id=\"See_also\">See also</h2></div><p>Link list.</p><h2>References</h2><p>Ref.</p></div>");
		SiteProfile p = SiteProfile::fromString("content = div#c\nstop_headings = See also|References\n");
		ExtractedPage page = extract(doc, p);
		CHECK(page.paragraphs.size() == 1 && page.paragraphs[0] == "Text.");
	}

	// 6. profiles: parsing, errors, URL matching, link rules
	{
		std::stringstream ss("name = test\nurl_prefix = https://a.org/ https://b.org/x/\nfrobnicate = 1\n");
		SiteProfile p;
		std::string error;
		CHECK(!SiteProfile::parse(ss, p, error));
		CHECK(error.find("frobnicate") != std::string::npos);
		std::vector<SiteProfile> profiles = builtinProfiles();
		CHECK(profileFor("https://en.wikipedia.org/wiki/Asthma", profiles).name == "wikipedia");
		CHECK(profileFor("https://medlineplus.gov/asthma.html", profiles).name == "medlineplus");
		CHECK(profileFor("https://example.org/page", profiles).name == "generic");
		SiteProfile w = builtinProfile("wikipedia");
		CHECK(w.followLink("https://en.wikipedia.org/wiki/Malus"));
		CHECK(!w.followLink("https://en.wikipedia.org/wiki/Special:Random"));
		CHECK(!w.followLink("https://en.wikipedia.org/wiki/Category:Apples"));
		CHECK(!w.followLink("https://en.wikipedia.org/w/index.php?title=Apple&action=edit"));
		CHECK(!w.followLink("https://de.wikipedia.org/wiki/Apfel"));
	}

	const std::string dir = dataDir();

	// 7. real page: Wikipedia "Apple" (navigation, table of contents, languages, references and footer must be gone)
	{
		ExtractedPage page = extract(parse(readFile(dir + "wikipedia_apple.html")), builtinProfile("wikipedia"));
		CHECK(page.contentFound);
		CHECK(page.title == "Apple");
		CHECK(!page.paragraphs.empty() && page.paragraphs[0].rfind("An apple is the round, edible fruit of an apple tree", 0) == 0);
		CHECK(page.paragraphs.size() >= 50 && page.paragraphs.size() <= 200);
		for(const char *junk : {"Jump to content", "Main menu", "Toggle", "Retrieved from", "This page was last edited", "Wikidata",
			"Afrikaans", "ISBN", "&#", "&amp;", "[1]", "[edit]", "Creative Commons", "Hidden categories"})
		{
			if(anyContains(page.paragraphs, junk)){ std::cout<<"junk in Wikipedia text: "<<junk<<std::endl; ++failures; }
		}
		CHECK(anyContains(page.paragraphs, "There are more than 7,500 cultivars of apples."));
		CHECK(anyContains(page.paragraphs, "Atalanta"));          // last section before "See also"
		std::size_t longest = 0;
		for(const std::string &t : page.paragraphs)longest = std::max(longest, t.size());
		CHECK(longest < 3000);
		std::size_t prose = 0;
		for(const std::string &t : page.paragraphs)if(t.size() > 100 && t.find('.') != std::string::npos)++prose;
		CHECK(prose * 10 >= page.paragraphs.size() * 7);         // at least 70% are real prose
		std::cout<<"Wikipedia Apple: "<<page.paragraphs.size()<<" paragraphs, "<<prose<<" prose, longest "<<longest<<" chars"<<std::endl;
	}

	// 8. real page: MedlinePlus "Asthma" (only the NLM summary)
	{
		ExtractedPage page = extract(parse(readFile(dir + "medlineplus_asthma.html")), builtinProfile("medlineplus"));
		CHECK(page.contentFound);
		CHECK(page.title.find("Asthma") == 0);
		CHECK(!page.paragraphs.empty() && page.paragraphs[0].rfind("Asthma is a chronic (long-term) lung disease.", 0) == 0);
		CHECK(anyContains(page.paragraphs, "They can include: Dust mites, Mold, Pets, Pollen"));   // nested list inside a long list item
		for(const char *junk : {"Learn how to cite", "National Library of Medicine", "Related Health Topics", "Clinical Trials", "Español", "&#"})
		{
			if(anyContains(page.paragraphs, junk)){ std::cout<<"junk in MedlinePlus text: "<<junk<<std::endl; ++failures; }
		}
		std::cout<<"MedlinePlus Asthma: "<<page.paragraphs.size()<<" paragraphs"<<std::endl;
	}

	// 9. a bot check page has no content root: no text at all, also with the generic profile (which falls back to <body>)
	{
		ExtractedPage page = extract(parse(readFile(dir + "captcha.html")), builtinProfile("medlineplus"));
		CHECK(!page.contentFound);
		CHECK(page.paragraphs.empty());
		page = extract(parse(readFile(dir + "captcha.html")), builtinProfile("generic"));
		CHECK(page.blocked && !page.contentFound && page.paragraphs.empty());
		page = extract(parse("<html><head><title>Just a moment...</title></head><body><p>Enable JavaScript and cookies to continue.</p></body></html>"), builtinProfile("generic"));
		CHECK(page.blocked && page.paragraphs.empty());
		// an article that only mentions the word captcha is not a bot check
		page = extract(parse("<html><head><title>CAPTCHA</title></head><body><article><p>A CAPTCHA is a type of challenge-response test used in computing to determine whether the user is human. It was named in 2003.</p></article></body></html>"), builtinProfile("generic"));
		CHECK(!page.blocked && page.paragraphs.size() == 1);
	}

	if(failures == 0)std::cout<<"PASS"<<std::endl;
	return failures == 0 ? 0 : 1;
}
