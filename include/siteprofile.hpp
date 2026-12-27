#pragma once

// Site profiles: which part of a web page is the article text, and how it becomes paragraphs.
//
// A profile describes one site (or the generic fallback):
//   url_prefix      pages the profile applies to (several allowed)
//   content         selectors of the content root(s); text outside them is ignored. If no root is found, the page
//                   yields no text at all (bot checks, error pages, cookie walls).
//   exclude         selectors of subtrees inside the content that are never text (references, infoboxes, ...)
//   stop_headings   a heading with one of these texts ends the article (e.g. "References", "See also")
//   follow          link prefixes the crawler may follow from this site; skip_link: substrings that exclude a link
//   title_suffix    removed from the end of the <title> text (e.g. " - Wikipedia")
//   list_item_max   lists whose items are all at most this long become one paragraph ("a; b; c"); a paragraph that
//                   ends with ':' takes the list ("They can include: dust mites; mold; pets")
//   delay_ms        pause between two downloads from this site
//
// Selectors: tag, .class, #id and combinations (div.a.b#c), descendant chains separated by spaces
// ("div#mw-content-text div.mw-parser-output"). No other CSS.
//
// Profile files (whai crawl-list --profile <file>): one "key = value" per line, '#' starts a comment. Keys that take
// several values (url_prefix, content, exclude, follow, skip_link) can be repeated, or list several values separated by
// spaces; stop_headings are separated by '|'.

#include <htmlelement.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <istream>
#include <list>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace site
{

// ---------------------------------------------------------------------------------------------------------------- text

inline void appendUtf8(std::string &out, std::uint32_t cp)
{
	if(cp < 0x80)out += static_cast<char>(cp);
	else if(cp < 0x800){ out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
	else if(cp < 0x10000){ out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
	else if(cp < 0x110000){ out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
}

// Decodes numeric entities (&#39; &#x2013;) and the common named ones. Unknown entities are kept as they are.
inline std::string decodeEntities(const std::string &in)
{
	static const std::unordered_map<std::string, std::uint32_t> named = {
		{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0}, {"ndash", 0x2013},
		{"mdash", 0x2014}, {"hellip", 0x2026}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D},
		{"laquo", 0xAB}, {"raquo", 0xBB}, {"times", 0xD7}, {"divide", 0xF7}, {"minus", 0x2212}, {"plusmn", 0xB1},
		{"deg", 0xB0}, {"micro", 0xB5}, {"middot", 0xB7}, {"bull", 0x2022}, {"shy", 0xAD}, {"copy", 0xA9}, {"reg", 0xAE},
		{"trade", 0x2122}, {"euro", 0x20AC}, {"pound", 0xA3}, {"cent", 0xA2}, {"yen", 0xA5}, {"sect", 0xA7},
		{"para", 0xB6}, {"frac12", 0xBD}, {"frac14", 0xBC}, {"frac34", 0xBE}, {"sup2", 0xB2}, {"sup3", 0xB3},
		{"thinsp", 0x2009}, {"ensp", 0x2002}, {"emsp", 0x2003}, {"zwj", 0x200D}, {"zwnj", 0x200C}, {"le", 0x2264},
		{"ge", 0x2265}, {"ne", 0x2260}, {"asymp", 0x2248}, {"rarr", 0x2192}, {"larr", 0x2190}, {"alpha", 0x3B1},
		{"beta", 0x3B2}, {"gamma", 0x3B3}, {"delta", 0x3B4}, {"mu", 0x3BC}, {"pi", 0x3C0}, {"auml", 0xE4},
		{"ouml", 0xF6}, {"uuml", 0xFC}, {"Auml", 0xC4}, {"Ouml", 0xD6}, {"Uuml", 0xDC}, {"szlig", 0xDF},
		{"eacute", 0xE9}, {"egrave", 0xE8}, {"aacute", 0xE1}, {"oacute", 0xF3}, {"iacute", 0xED}, {"uacute", 0xFA},
		{"ntilde", 0xF1}, {"ccedil", 0xE7}};
	std::string out;
	out.reserve(in.size());
	for(std::size_t i = 0; i < in.size(); ++i)
	{
		if(in[i] == '&')
		{
			const std::size_t end = in.find(';', i + 1);
			if(end != std::string::npos && end - i <= 12)
			{
				const std::string name = in.substr(i + 1, end - i - 1);
				std::uint32_t cp = 0;
				bool ok = false;
				if(name.size() > 1 && name[0] == '#')
				{
					const bool hex = (name[1] == 'x' || name[1] == 'X');
					const std::string digits = name.substr(hex ? 2 : 1);
					if(!digits.empty() && std::all_of(digits.begin(), digits.end(), [hex](unsigned char c){ return hex ? std::isxdigit(c) : std::isdigit(c); }))
					{
						cp = static_cast<std::uint32_t>(std::stoul(digits, nullptr, hex ? 16 : 10));
						ok = cp > 0 && cp < 0x110000;
					}
				}
				else
				{
					auto it = named.find(name);
					if(it != named.end()){ cp = it->second; ok = true; }
				}
				if(ok)
				{
					if(cp == 0xAD || cp == 0x200B || cp == 0x200C || cp == 0x200D){}  // invisible: soft hyphen, zero width
					else if(cp == 0xA0 || cp == 0x2009 || cp == 0x2002 || cp == 0x2003)out += ' ';
					else appendUtf8(out, cp);
					i = end;
					continue;
				}
			}
		}
		out += in[i];
	}
	return out;
}

// Collapses all whitespace (also the UTF-8 no-break space) to single spaces and trims.
inline std::string normalizeSpace(const std::string &in)
{
	std::string out;
	out.reserve(in.size());
	bool space = false;
	for(std::size_t i = 0; i < in.size(); ++i)
	{
		const unsigned char c = static_cast<unsigned char>(in[i]);
		bool isSpace = std::isspace(c) != 0;
		if(c == 0xC2 && i + 1 < in.size() && static_cast<unsigned char>(in[i + 1]) == 0xA0){ isSpace = true; ++i; }
		if(isSpace){ space = true; continue; }
		if(space && !out.empty())out += ' ';
		space = false;
		out += static_cast<char>(c);
	}
	return out;
}

inline std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return std::tolower(c); });
	return s;
}

// ------------------------------------------------------------------------------------------------------------ selectors

struct SimpleSelector
{
	std::string tag;                  // empty = any
	std::string id;                   // empty = any
	std::vector<std::string> classes; // all must be present
};

struct Selector
{
	std::vector<SimpleSelector> chain; // descendant chain, outermost first
};

inline Selector parseSelector(const std::string &text)
{
	Selector selector;
	std::stringstream ss(text);
	std::string part;
	while(ss >> part)
	{
		SimpleSelector s;
		std::size_t i = 0;
		auto readName = [&part, &i]()
		{
			std::size_t start = i;
			while(i < part.size() && part[i] != '.' && part[i] != '#')++i;
			return part.substr(start, i - start);
		};
		s.tag = lower(readName());
		while(i < part.size())
		{
			const char kind = part[i++];
			const std::string name = readName();
			if(kind == '.')s.classes.push_back(name);
			else s.id = name;
		}
		selector.chain.push_back(s);
	}
	return selector;
}

inline bool hasClass(const HTMLelement &e, const std::string &cls)
{
	auto it = e.metaData.find("class");
	if(it == e.metaData.end())return false;
	std::stringstream ss(it->second);
	std::string c;
	while(ss >> c)if(c == cls)return true;
	return false;
}

inline bool matches(const HTMLelement &e, const SimpleSelector &s)
{
	if(e.type != HTMLelement::tag)return false;
	if(!s.tag.empty() && lower(e.name) != s.tag)return false;
	if(!s.id.empty())
	{
		auto it = e.metaData.find("id");
		if(it == e.metaData.end() || it->second != s.id)return false;
	}
	for(const std::string &c : s.classes)if(!hasClass(e, c))return false;
	return true;
}

// e matches the last part, the other parts match ancestors in order (nearest ancestors last)
inline bool matches(const std::vector<const HTMLelement*> &ancestors, const HTMLelement &e, const Selector &selector)
{
	if(selector.chain.empty() || !matches(e, selector.chain.back()))return false;
	int part = static_cast<int>(selector.chain.size()) - 2;
	for(int a = static_cast<int>(ancestors.size()) - 1; a >= 0 && part >= 0; --a)
	{
		if(matches(*ancestors[a], selector.chain[part]))--part;
	}
	return part < 0;
}

inline bool matchesAny(const std::vector<const HTMLelement*> &ancestors, const HTMLelement &e, const std::vector<Selector> &selectors)
{
	for(const Selector &s : selectors)if(matches(ancestors, e, s))return true;
	return false;
}

// -------------------------------------------------------------------------------------------------------------- profile

struct SiteProfile
{
	SiteProfile() :
		name("generic"),
		urlPrefixes(),
		content(),
		exclude(),
		stopHeadings(),
		follow(),
		skipLink(),
		titleSuffix(),
		listItemMax(150),
		delayMs(1000)
	{}

	std::string name;
	std::vector<std::string> urlPrefixes;
	std::vector<Selector> content;
	std::vector<Selector> exclude;
	std::vector<std::string> stopHeadings; // compared in lower case
	std::vector<std::string> follow;
	std::vector<std::string> skipLink;
	std::string titleSuffix;
	std::size_t listItemMax;
	std::size_t delayMs;

	bool appliesTo(const std::string &url) const
	{
		for(const std::string &p : urlPrefixes)if(url.compare(0, p.size(), p) == 0)return true;
		return false;
	}

	// May the crawler follow this link (absolute URL, without fragment)?
	bool followLink(const std::string &url) const
	{
		bool prefix = follow.empty();
		for(const std::string &p : follow)if(url.compare(0, p.size(), p) == 0){ prefix = true; break; }
		if(!prefix)return false;
		for(const std::string &s : skipLink)if(url.find(s) != std::string::npos)return false;
		return true;
	}

	bool isStopHeading(const std::string &heading) const
	{
		const std::string h = lower(heading);
		for(const std::string &s : stopHeadings)if(h == s)return true;
		return false;
	}

	// key = value lines; returns false (and an error message) for unknown keys
	static bool parse(std::istream &in, SiteProfile &profile, std::string &error)
	{
		profile = SiteProfile();
		std::string line;
		std::size_t number = 0;
		while(std::getline(in, line))
		{
			++number;
			const std::size_t hash = line.find('#');
			if(hash != std::string::npos && (hash == 0 || std::isspace(static_cast<unsigned char>(line[hash - 1]))))line = line.substr(0, hash);
			const std::size_t eq = line.find('=');
			if(normalizeSpace(line).empty())continue;
			if(eq == std::string::npos){ error = "line " + std::to_string(number) + ": missing '='"; return false; }
			const std::string key = normalizeSpace(line.substr(0, eq));
			const std::string value = normalizeSpace(line.substr(eq + 1));
			auto words = [&value]()
			{
				std::vector<std::string> v;
				std::stringstream ss(value);
				std::string w;
				while(ss >> w)v.push_back(w);
				return v;
			};
			if(key == "name")profile.name = value;
			else if(key == "url_prefix")for(const std::string &w : words())profile.urlPrefixes.push_back(w);
			else if(key == "content")profile.content.push_back(parseSelector(value));
			else if(key == "exclude")for(const std::string &w : words())profile.exclude.push_back(parseSelector(w));
			else if(key == "follow")for(const std::string &w : words())profile.follow.push_back(w);
			else if(key == "skip_link")for(const std::string &w : words())profile.skipLink.push_back(w);
			else if(key == "title_suffix")
			{
				// taken literally (leading spaces matter): only the one space after '=' is removed
				std::string raw = line.substr(eq + 1);
				if(!raw.empty() && raw[0] == ' ')raw = raw.substr(1);
				profile.titleSuffix = raw;
			}
			else if(key == "stop_headings")
			{
				std::stringstream ss(value);
				std::string h;
				while(std::getline(ss, h, '|'))if(!normalizeSpace(h).empty())profile.stopHeadings.push_back(lower(normalizeSpace(h)));
			}
			else if(key == "list_item_max")profile.listItemMax = static_cast<std::size_t>(std::stoul(value));
			else if(key == "delay_ms")profile.delayMs = static_cast<std::size_t>(std::stoul(value));
			else { error = "line " + std::to_string(number) + ": unknown key '" + key + "'"; return false; }
		}
		// trailing newline / carriage return of title_suffix
		while(!profile.titleSuffix.empty() && (profile.titleSuffix.back() == '\r' || profile.titleSuffix.back() == '\n'))profile.titleSuffix.pop_back();
		return true;
	}

	static SiteProfile fromString(const std::string &text)
	{
		std::stringstream ss(text);
		SiteProfile p;
		std::string error;
		parse(ss, p, error);
		return p;
	}
};

// Built-in profiles. They are written in the profile file syntax, so every built-in profile is also an example file.
inline const std::vector<std::pair<std::string, std::string>>& builtinProfileTexts()
{
	static const std::vector<std::pair<std::string, std::string>> texts = {
		{"wikipedia",
			"name = wikipedia\n"
			"url_prefix = https://en.wikipedia.org/wiki/\n"
			"content = div#mw-content-text div.mw-parser-output\n"
			"exclude = table .infobox .navbox .vertical-navbox .sidebar .hatnote .shortdescription .ambox .metadata\n"
			"exclude = .mw-editsection .reference .mw-references-wrap .reflist .refbegin .thumb figure .gallery\n"
			"exclude = .mw-empty-elt .noprint .navigation-not-searchable .mwe-math-element .sistersitebox .toc\n"
			"exclude = .authority-control .portalbox .side-box .mw-cite-backlink .catlinks style script\n"
			"stop_headings = See also|References|Notes|Notes and references|Footnotes|Citations|Sources|Bibliography|Further reading|External links|Works cited\n"
			"follow = https://en.wikipedia.org/wiki/\n"
			"skip_link = /wiki/Special: /wiki/Help: /wiki/Wikipedia: /wiki/File: /wiki/Talk: /wiki/Category: /wiki/Template: /wiki/Template_talk: /wiki/Portal: /wiki/User: /wiki/Main_Page ?\n"
			"title_suffix =  - Wikipedia\n"
			"delay_ms = 1000\n"},
		{"medlineplus",
			"name = medlineplus\n"
			"url_prefix = https://medlineplus.gov/\n"
			"content = div#topic-summary\n"
			"exclude = .page-actions .syndicate-ignore style script\n"
			"follow = https://medlineplus.gov/\n"
			"skip_link = /ency/ /spanish/ /lab-tests/ /druginfo/ /genetics/ ?\n"
			"title_suffix =  | MedlinePlus\n"
			"delay_ms = 2000\n"},
		{"generic",
			"name = generic\n"
			"content = article\n"
			"content = main\n"
			"content = div#content\n"
			"content = body\n"
			"exclude = nav header footer aside form table figure .nav .navigation .menu .sidebar .footer .header .breadcrumb .breadcrumbs .cookie .advertisement style script noscript\n"
			"delay_ms = 2000\n"},
	};
	return texts;
}

inline std::vector<SiteProfile> builtinProfiles()
{
	std::vector<SiteProfile> profiles;
	for(const auto &p : builtinProfileTexts())profiles.push_back(SiteProfile::fromString(p.second));
	return profiles;
}

inline SiteProfile builtinProfile(const std::string &name)
{
	for(const auto &p : builtinProfileTexts())if(p.first == name)return SiteProfile::fromString(p.second);
	return SiteProfile::fromString(builtinProfileTexts().back().second);
}

// The profile for a URL: the first one whose url_prefix matches, else the generic profile
inline SiteProfile profileFor(const std::string &url, const std::vector<SiteProfile> &profiles)
{
	for(const SiteProfile &p : profiles)if(p.appliesTo(url))return p;
	for(const SiteProfile &p : profiles)if(p.name == "generic")return p;
	return builtinProfile("generic");
}

// ----------------------------------------------------------------------------------------------------------- extraction

struct ExtractedPage
{
	ExtractedPage() :
		title(),
		paragraphs(),
		contentFound(false),
		blocked(false)
	{}

	std::string title;
	std::vector<std::string> paragraphs;
	bool contentFound; // false: no content root on the page (bot check, error page, wrong profile)
	bool blocked;      // the page is a bot check / access wall (then contentFound is false and there is no text)
};

class Extractor
{
public:
	Extractor(const SiteProfile &p) :
		profile(p),
		page(),
		pending(),
		stopped(false)
	{}

	ExtractedPage run(const HTMLelement &document)
	{
		page = ExtractedPage();
		std::vector<const HTMLelement*> ancestors;
		page.title = findTitle(document);
		if(isBotCheck(document))
		{
			page.blocked = true;
			return page;
		}
		std::vector<std::pair<const HTMLelement*, std::vector<const HTMLelement*>>> roots;
		// the first content selector that matches anything wins (the generic profile lists article, main, ... body)
		for(const Selector &s : profile.content)
		{
			findRoots(document, ancestors, s, roots);
			if(!roots.empty())break;
		}
		page.contentFound = !roots.empty();
		for(auto &root : roots)
		{
			stopped = false;
			std::vector<const HTMLelement*> a = root.second;
			walk(*root.first, a);
			flush();
		}
		return page;
	}

private:
	// Bot checks and access walls: they often come with HTTP 200 and would otherwise be stored as text.
	// Title phrases are checked exactly at the start, so an article *about* CAPTCHAs is not a bot check.
	bool isBotCheck(const HTMLelement &document) const
	{
		static const char *titles[] = {"checking your browser", "just a moment", "attention required", "access denied",
			"are you a robot", "are you human", "security check", "verify you are human", "please verify", "robot check", "pardon our interruption"};
		const std::string t = lower(page.title);
		for(const char *m : titles)if(t.rfind(m, 0) == 0)return true;
		if(t.find("recaptcha") != std::string::npos || t.find("captcha challenge") != std::string::npos)return true;
		return hasBotCheckElement(document);
	}

	static bool hasBotCheckElement(const HTMLelement &e)
	{
		if(e.type == HTMLelement::tag)
		{
			for(const char *c : {"g-recaptcha", "h-captcha", "cf-challenge", "cf-turnstile", "challenge-form"})if(hasClass(e, c))return true;
			auto id = e.metaData.find("id");
			if(id != e.metaData.end() && (id->second == "challenge-form" || id->second == "cf-challenge-running" || id->second == "captcha"))return true;
		}
		for(const HTMLelement &c : e.children)if(hasBotCheckElement(c))return true;
		return false;
	}

	static bool isBlock(const std::string &tag)
	{
		static const std::vector<std::string> blocks = {"p", "div", "section", "article", "main", "blockquote", "dd", "dt", "dl",
			"ul", "ol", "li", "h1", "h2", "h3", "h4", "h5", "h6", "table", "tr", "td", "th", "pre", "figure", "figcaption",
			"header", "footer", "nav", "aside", "form", "address", "details", "summary", "hr", "center"};
		return std::find(blocks.begin(), blocks.end(), tag) != blocks.end();
	}

	static bool isSkipped(const std::string &tag)
	{
		return tag == "script" || tag == "style" || tag == "noscript" || tag == "template" || tag == "svg" || tag == "math"
			|| tag == "iframe" || tag == "button" || tag == "input" || tag == "select" || tag == "textarea" || tag == "link" || tag == "meta";
	}

	static bool isHeading(const std::string &tag)
	{
		return tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6';
	}

	std::string findTitle(const HTMLelement &e) const
	{
		if(e.type == HTMLelement::tag && lower(e.name) == "title")
		{
			std::string t;
			for(const HTMLelement &c : e.children)if(c.type != HTMLelement::tag)t += c.content;
			t = normalizeSpace(decodeEntities(t));
			if(!profile.titleSuffix.empty() && t.size() >= profile.titleSuffix.size() && t.compare(t.size() - profile.titleSuffix.size(), profile.titleSuffix.size(), profile.titleSuffix) == 0)
				t = t.substr(0, t.size() - profile.titleSuffix.size());
			return t;
		}
		for(const HTMLelement &c : e.children)
		{
			std::string t = findTitle(c);
			if(!t.empty())return t;
		}
		return "";
	}

	void findRoots(const HTMLelement &e, std::vector<const HTMLelement*> &ancestors, const Selector &s,
		std::vector<std::pair<const HTMLelement*, std::vector<const HTMLelement*>>> &roots) const
	{
		if(e.type == HTMLelement::tag && matches(ancestors, e, s))
		{
			roots.push_back({&e, ancestors});
			return; // nested roots belong to this one
		}
		ancestors.push_back(&e);
		for(const HTMLelement &c : e.children)findRoots(c, ancestors, s, roots);
		ancestors.pop_back();
	}

	bool excluded(const std::vector<const HTMLelement*> &ancestors, const HTMLelement &e) const
	{
		if(e.type != HTMLelement::tag)return false;
		return isSkipped(lower(e.name)) || matchesAny(ancestors, e, profile.exclude);
	}

	// text of inline content (nested blocks are rendered as text too, e.g. a list inside a list item)
	void inlineText(const HTMLelement &e, std::vector<const HTMLelement*> &ancestors, std::string &out) const
	{
		if(e.type != HTMLelement::tag){ out += e.content; return; }
		if(excluded(ancestors, e))return;
		const std::string tag = lower(e.name);
		if(tag == "br"){ out += ' '; return; }
		const bool block = isBlock(tag);
		if(block)out += ' ';
		ancestors.push_back(&e);
		bool firstItem = true;
		for(const HTMLelement &c : e.children)
		{
			if(c.type == HTMLelement::tag && lower(c.name) == "li" && (tag == "ul" || tag == "ol"))
			{
				std::string item;
				inlineText(c, ancestors, item);
				item = normalizeSpace(item);
				if(item.empty())continue;
				out += firstItem ? " " : ", ";
				out += item;
				firstItem = false;
			}
			else inlineText(c, ancestors, out);
		}
		ancestors.pop_back();
		if(block)out += ' ';
	}

	static std::string clean(const std::string &raw)
	{
		std::string t = normalizeSpace(decodeEntities(raw));
		// spaces before punctuation that come from markup boundaries ("word , next" / "( word )")
		std::string out;
		for(std::size_t i = 0; i < t.size(); ++i)
		{
			if(t[i] == ' ' && i + 1 < t.size() && (t[i + 1] == ',' || t[i + 1] == '.' || t[i + 1] == ';' || t[i + 1] == ':' || t[i + 1] == ')' || t[i + 1] == '!' || t[i + 1] == '?'))continue;
			if(t[i] == ' ' && !out.empty() && out.back() == '(')continue;
			out += t[i];
		}
		return out;
	}

	void emit(const std::string &raw)
	{
		const std::string t = clean(raw);
		if(!t.empty())page.paragraphs.push_back(t);
	}

	void flush()
	{
		if(!pending.empty())emit(pending);
		pending.clear();
	}

	void renderList(const HTMLelement &list, std::vector<const HTMLelement*> &ancestors)
	{
		std::vector<std::string> items;
		ancestors.push_back(&list);
		for(const HTMLelement &c : list.children)
		{
			if(c.type != HTMLelement::tag || excluded(ancestors, c))continue;
			std::string item;
			inlineText(c, ancestors, item);
			item = clean(item);
			if(!item.empty())items.push_back(item);
		}
		ancestors.pop_back();
		if(items.empty())return;
		const bool shortItems = std::all_of(items.begin(), items.end(), [this](const std::string &i){ return i.size() <= profile.listItemMax; });
		if(shortItems)
		{
			std::string joined;
			for(std::size_t i = 0; i < items.size(); ++i)
			{
				std::string item = items[i];
				while(!item.empty() && (item.back() == '.' || item.back() == ';' || item.back() == ','))item.pop_back();
				joined += (i ? "; " : "") + item;
			}
			joined += '.';
			if(!page.paragraphs.empty() && page.paragraphs.back().back() == ':')page.paragraphs.back() += " " + joined;
			else page.paragraphs.push_back(joined);
		}
		else for(const std::string &i : items)page.paragraphs.push_back(i);
	}

	void walk(const HTMLelement &e, std::vector<const HTMLelement*> &ancestors)
	{
		ancestors.push_back(&e);
		for(const HTMLelement &c : e.children)
		{
			if(stopped)break;
			if(c.type != HTMLelement::tag){ pending += c.content; continue; }
			if(excluded(ancestors, c))continue;
			const std::string tag = lower(c.name);
			if(!isBlock(tag)){ inlineText(c, ancestors, pending); continue; }
			flush();
			if(isHeading(tag))
			{
				std::string h;
				inlineText(c, ancestors, h);
				if(profile.isStopHeading(clean(h))){ stopped = true; break; }
				continue; // headings are structure, not paragraphs
			}
			if(tag == "ul" || tag == "ol" || tag == "dl"){ renderList(c, ancestors); continue; }
			if(tag == "p" || tag == "blockquote" || tag == "dd" || tag == "dt" || tag == "pre" || tag == "li")
			{
				// a paragraph; an unclosed <p> can contain the next one: those are walked as separate paragraphs
				bool nestedBlock = false;
				for(const HTMLelement &g : c.children)if(g.type == HTMLelement::tag && isBlock(lower(g.name)))nestedBlock = true;
				if(!nestedBlock)
				{
					std::string t;
					inlineText(c, ancestors, t);
					emit(t);
					continue;
				}
			}
			walk(c, ancestors);
			flush();
		}
		ancestors.pop_back();
	}

	const SiteProfile &profile;
	ExtractedPage page;
	std::string pending;
	bool stopped;
};

inline ExtractedPage extract(const HTMLelement &document, const SiteProfile &profile)
{
	Extractor e(profile);
	return e.run(document);
}

} // namespace site
