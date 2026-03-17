#pragma once

#include <httpclient.hpp>
#include <logger.hpp>
#include <textfunctions.hpp>

#include <queue>
#include <string>
#include <unordered_set>
#include <vector>

class Crawler
{

public:
	Crawler() :
		whitelist(),
		wantedHtmlElements(),
		linksQueue(),
		queuedLinks(),
		parsedLinks()
	{
		setWhitelist(defaultWhitelist);
		setWantedHtmlElements(defaultWantedHtmlElements);
	}

	void setWhitelist(const std::vector<std::string> &v_whitelist)
	{
		whitelist = v_whitelist;
		std::sort(whitelist.begin(), whitelist.end());
	}

	bool isInWhitelist(const std::string &url) const
	{
		auto it = std::lower_bound(whitelist.begin(), whitelist.end(), url);

		if(it != whitelist.end())
		{
			 //exact match
			if(url.find(*it) == 0)return true;
		}

		if(it == whitelist.begin())return false;
		--it;

		return (url.find(*it) == 0);
	}

	void setWantedHtmlElements(const std::vector<std::string> &v_wantedHtmlElements)
	{
		wantedHtmlElements.clear();
		wantedHtmlElements.insert(v_wantedHtmlElements.begin(), v_wantedHtmlElements.end());
	}

	bool isWantedHtmlElement(std::string tag) const
	{
		std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c){ return std::tolower(c); });
		return (wantedHtmlElements.count(tag) > 0);
	}

	std::wstring processNext();

private:
	std::vector<std::string> whitelist;
	std::unordered_set<std::string> wantedHtmlElements;
	std::queue<std::string> linksQueue;
	std::unordered_set<std::string> queuedLinks;
	std::unordered_set<std::string> parsedLinks;

	const std::vector<std::string> defaultWhitelist = {
		"https://en.wikipedia.org"
	};

	const std::vector<std::string> defaultWantedHtmlElements = {
		"a",
		"abbr",
		"address",
		"article",
		"aside",
		"b",
		"bdi",
		"bdo",
		"blockquote",
		"caption",
		"cite",
		"col",
		"dd",
		"del",
		"details",
		"dfn",
		"div",
		"dt",
		"em",
		"figcaption",
		"figure",
		"footer",
		"h1",
		"h2",
		"h3",
		"h4",
		"h5",
		"h6",
		"header",
		"i",
		"iframe",
		"ins",
		"kbd",
		"label",
		"legend",
		"li",
		"mark",
		"p",
		"pre",
		"q",
		"s",
		"samp",
		"section",
		"small",
		"span",
		"strong",
		"sub",
		"summary",
		"sup",
		"td",
		"th",
		"time",
		"title",
		"u",
		"var",
		"wbr"
	};

}; //end class Crawler