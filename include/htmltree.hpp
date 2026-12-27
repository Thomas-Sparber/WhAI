#pragma once

// A small, forgiving HTML tree builder for the crawler. It produces the HTMLelement tree of TinyHTML++, but follows
// the HTML rules that real pages need:
// - attribute values in quotes may contain '>' and '<' (Wikipedia stores JSON with markup in data-mw attributes)
// - void elements (br, img, meta, ...) have no children; "<x/>" closes itself
// - script, style, textarea and title hold raw text up to their end tag
// - <p> is closed by the start of a block element; <li>, <dt>/<dd>, <tr>, <td>/<th> and <option> by their next sibling
// - an end tag closes the nearest open element with that name; an end tag without one is ignored
// - comments, doctype and processing instructions are dropped; a '<' that starts no tag is text
// Tag and attribute names are lower case; attribute values are entity-decoded, text nodes are kept as they are.
// Runs in linear time (the TinyHTML++ parser copies substrings recursively and needs quadratic time on large pages).

#include <siteprofile.hpp>

#include <htmlelement.h>

#include <cctype>
#include <string>
#include <vector>

namespace site
{

inline bool isVoidElement(const std::string &tag)
{
	static const char *v[] = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr", "keygen"};
	for(const char *t : v)if(tag == t)return true;
	return false;
}

inline bool closesParagraph(const std::string &tag)
{
	static const char *v[] = {"address", "article", "aside", "blockquote", "details", "div", "dl", "fieldset", "figcaption",
		"figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6", "header", "hr", "main", "nav", "ol", "p", "pre",
		"section", "table", "ul", "menu"};
	for(const char *t : v)if(tag == t)return true;
	return false;
}

inline HTMLelement parseHtml(const std::string &html)
{
	HTMLelement document(HTMLelement::tag);
	std::vector<HTMLelement*> stack = {&document};
	std::string text;
	const std::size_t n = html.size();

	auto flushText = [&]()
	{
		if(text.empty())return;
		HTMLelement t(HTMLelement::text);
		t.content = text;
		stack.back()->children.push_back(t);
		text.clear();
	};
	auto isNameChar = [](char c){ return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ':' || c == '.'; };
	auto closeTo = [&](std::size_t index){ stack.resize(index); };
	// index of the nearest open element with this name (0 = not open), not crossing one of the boundary tags
	auto findOpen = [&](const std::string &tag, std::initializer_list<const char*> boundaries) -> std::size_t
	{
		for(std::size_t i = stack.size() - 1; i > 0; --i)
		{
			if(stack[i]->name == tag)return i;
			for(const char *b : boundaries)if(stack[i]->name == b)return 0;
		}
		return 0;
	};

	std::size_t i = 0;
	while(i < n)
	{
		if(html[i] != '<'){ text += html[i++]; continue; }
		// comment, doctype, CDATA, processing instruction
		if(html.compare(i, 4, "<!--") == 0)
		{
			const std::size_t end = html.find("-->", i + 4);
			i = end == std::string::npos ? n : end + 3;
			continue;
		}
		if(html.compare(i, 9, "<![CDATA[") == 0)
		{
			const std::size_t end = html.find("]]>", i + 9);
			text += html.substr(i + 9, (end == std::string::npos ? n : end) - i - 9);
			i = end == std::string::npos ? n : end + 3;
			continue;
		}
		if(i + 1 < n && (html[i + 1] == '!' || html[i + 1] == '?'))
		{
			const std::size_t end = html.find('>', i + 2);
			i = end == std::string::npos ? n : end + 1;
			continue;
		}
		const bool endTag = (i + 1 < n && html[i + 1] == '/');
		std::size_t j = i + (endTag ? 2 : 1);
		if(j >= n || !std::isalpha(static_cast<unsigned char>(html[j]))){ text += html[i++]; continue; } // a lone '<'
		std::string tag;
		while(j < n && isNameChar(html[j]))tag += static_cast<char>(std::tolower(static_cast<unsigned char>(html[j++])));

		// attributes (quotes respected) up to the closing '>'
		HTMLelement element(HTMLelement::tag);
		element.name = tag;
		bool selfClosing = false;
		while(j < n && html[j] != '>')
		{
			if(std::isspace(static_cast<unsigned char>(html[j]))){ ++j; continue; }
			if(html[j] == '/'){ selfClosing = true; ++j; continue; }
			std::string name;
			while(j < n && !std::isspace(static_cast<unsigned char>(html[j])) && html[j] != '=' && html[j] != '>' && !(html[j] == '/' && j + 1 < n && html[j + 1] == '>'))
				name += static_cast<char>(std::tolower(static_cast<unsigned char>(html[j++])));
			while(j < n && std::isspace(static_cast<unsigned char>(html[j])))++j;
			std::string value;
			if(j < n && html[j] == '=')
			{
				++j;
				while(j < n && std::isspace(static_cast<unsigned char>(html[j])))++j;
				if(j < n && (html[j] == '"' || html[j] == '\''))
				{
					const char quote = html[j++];
					const std::size_t end = html.find(quote, j);
					value = html.substr(j, (end == std::string::npos ? n : end) - j);
					j = end == std::string::npos ? n : end + 1;
				}
				else while(j < n && !std::isspace(static_cast<unsigned char>(html[j])) && html[j] != '>')value += html[j++];
			}
			if(!name.empty() && !endTag && element.metaData.count(name) == 0)element.metaData[name] = decodeEntities(value);
			if(name.empty() && j < n && html[j] != '>')++j; // stray character, avoid an endless loop
		}
		i = j < n ? j + 1 : n;
		flushText();

		if(endTag)
		{
			std::size_t open = 0;
			if(tag == "li")open = findOpen(tag, {"ul", "ol"});
			else if(tag == "td" || tag == "th" || tag == "tr")open = findOpen(tag, {"table"});
			else open = findOpen(tag, {});
			if(open > 0)closeTo(open);
			else if(tag == "p")
			{
				// "</p>" without an open <p> is an empty paragraph in HTML; ignoring it is enough here
			}
			continue;
		}

		// implicit end tags
		if(closesParagraph(tag)){ std::size_t p = findOpen("p", {"div", "section", "article", "td", "th", "li", "blockquote", "table", "button"}); if(p > 0)closeTo(p); }
		if(tag == "li"){ std::size_t p = findOpen("li", {"ul", "ol", "menu"}); if(p > 0)closeTo(p); }
		if(tag == "dt" || tag == "dd")
		{
			std::size_t p = findOpen("dt", {"dl"});
			std::size_t q = findOpen("dd", {"dl"});
			std::size_t m = std::max(p, q);
			if(m > 0)closeTo(m);
		}
		if(tag == "tr"){ std::size_t p = findOpen("tr", {"table"}); if(p > 0)closeTo(p); }
		if(tag == "td" || tag == "th")
		{
			std::size_t p = findOpen("td", {"tr", "table"});
			std::size_t q = findOpen("th", {"tr", "table"});
			std::size_t m = std::max(p, q);
			if(m > 0)closeTo(m);
		}
		if(tag == "option"){ std::size_t p = findOpen("option", {"select"}); if(p > 0)closeTo(p); }

		stack.back()->children.push_back(element);
		HTMLelement *added = &stack.back()->children.back();
		if(selfClosing || isVoidElement(tag))continue;

		if(tag == "script" || tag == "style" || tag == "textarea" || tag == "title" || tag == "xmp")
		{
			// raw text up to the matching end tag (case-insensitive)
			std::size_t end = i;
			while(true)
			{
				end = html.find("</", end);
				if(end == std::string::npos)break;
				std::size_t k = end + 2;
				std::string name;
				while(k < n && isNameChar(html[k]))name += static_cast<char>(std::tolower(static_cast<unsigned char>(html[k++])));
				if(name == tag)break;
				end += 2;
			}
			const std::size_t stop = end == std::string::npos ? n : end;
			if(stop > i)
			{
				HTMLelement t(HTMLelement::text);
				t.content = html.substr(i, stop - i);
				added->children.push_back(t);
			}
			if(end == std::string::npos)i = n;
			else { const std::size_t gt = html.find('>', end); i = gt == std::string::npos ? n : gt + 1; }
			continue;
		}
		stack.push_back(added);
	}
	flushText();
	return document;
}

} // namespace site
