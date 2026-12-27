#pragma once

// The HTML tree for the crawler: TinyHTML++ (libs/tinyhtmlpp). Since its parser rewrite (submodule commit 1876223)
// it follows the rules real pages need: quoted attribute values may contain '>' (Wikipedia stores JSON with markup in
// data-mw attributes), void elements, raw text elements, implied end tags (<p>, <li>, <td>, ...), stray end tags,
// and it runs in linear time. Attribute values are entity-decoded, text nodes keep their entities.

#include <htmlelement.h>
#include <htmlparser.h>

#include <string>

namespace site
{

inline HTMLelement parseHtml(const std::string &html)
{
	HTMLparser parser;
	HTMLelement document;
	parser.parse(html, document);
	return document;
}

} // namespace site
