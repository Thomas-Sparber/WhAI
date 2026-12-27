#pragma once

#include <crawlerresult.hpp>
#include <httpclient.hpp>
#include <logger.hpp>
#include <siteprofile.hpp>
#include <textfunctions.hpp>

#include <chrono>
#include <list>
#include <map>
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
		parsedLinks(),
		profiles(site::builtinProfiles()),
		userAgent("WhAI-crawler/0.2 (research crawler; https://github.com/; polite: one request per site and second)"),
		cacheDirectory("cache"),
		lastDownload()
	{
		setWhitelist(defaultWhitelist);
		setWantedHtmlElements(defaultWantedHtmlElements);
	}

	// Site profiles decide which part of a page is text and which links are followed (see siteprofile.hpp).
	// A profile added here is checked before the built-in ones.
	void addProfile(const site::SiteProfile &profile)
	{
		profiles.insert(profiles.begin(), profile);
	}

	const std::vector<site::SiteProfile>& getProfiles() const
	{
		return profiles;
	}

	void setUserAgent(const std::string &agent)
	{
		userAgent = agent;
	}

	void setCacheDirectory(const std::string &directory)
	{
		cacheDirectory = directory;
	}

	// Downloads (or reads from the cache) and extracts one page, without following its links
	CrawlerResult processUrl(const std::string &url);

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

	void addLink(const std::string &link)
	{
		linksQueue.push_back(link);
	}

	CrawlerResult processNext();

	void save(std::ostream &out)
	{
		const char magic[4] = {'C', 'R', 'L', '1'};
		out.write(magic, 4);

		std::uint64_t numLinksQueue = linksQueue.size();
		out.write(reinterpret_cast<const char*>(&numLinksQueue), sizeof(numLinksQueue));
		for(const std::string &link : linksQueue)
		{
			std::uint64_t num_chars = link.size();
			std::uint64_t byte_size = num_chars * sizeof(char);
			out.write(reinterpret_cast<const char*>(&num_chars), sizeof(num_chars));
			out.write(reinterpret_cast<const char*>(link.data()), byte_size);
		}

		std::uint64_t numQueuedLinks = queuedLinks.size();
		out.write(reinterpret_cast<const char*>(&numQueuedLinks), sizeof(numQueuedLinks));
		for(const std::string &link : queuedLinks)
		{
			std::uint64_t num_chars = link.size();
			std::uint64_t byte_size = num_chars * sizeof(char);
			out.write(reinterpret_cast<const char*>(&num_chars), sizeof(num_chars));
			out.write(reinterpret_cast<const char*>(link.data()), byte_size);
		}

		std::uint64_t numParsedLinks = parsedLinks.size();
		out.write(reinterpret_cast<const char*>(&numParsedLinks), sizeof(numParsedLinks));
		for(const std::string &link : parsedLinks)
		{
			std::uint64_t num_chars = link.size();
			std::uint64_t byte_size = num_chars * sizeof(char);
			out.write(reinterpret_cast<const char*>(&num_chars), sizeof(num_chars));
			out.write(reinterpret_cast<const char*>(link.data()), byte_size);
		}

		Logger::WRITE_TO_LOG(Logger::Info, "Crawler successfully saved");
	}

	bool load(std::istream &in)
	{
		char magic[4];
		in.read(magic, 4);
		if(magic[0] != 'C' || magic[1] != 'R' || magic[2] != 'L' || magic[3] != '1') {
			Logger::WRITE_TO_LOG(Logger::Error, "Invalid file format!");
			return false;
		}

		std::string link;

		std::uint64_t numLinksQueue;
		in.read(reinterpret_cast<char*>(&numLinksQueue), sizeof(numLinksQueue));
		linksQueue.clear();
		for(std::uint64_t i = 0; i < numLinksQueue; ++i)
		{
			std::uint64_t len;
			in.read(reinterpret_cast<char*>(&len), sizeof(len));
			link.resize(len);
			in.read(reinterpret_cast<char*>(&link[0]), len * sizeof(char));
			linksQueue.push_back(link);
		}

		std::uint64_t numQueuedLinks;
		in.read(reinterpret_cast<char*>(&numQueuedLinks), sizeof(numQueuedLinks));
		queuedLinks.clear();
		for(std::uint64_t i = 0; i < numQueuedLinks; ++i)
		{
			std::uint64_t len;
			in.read(reinterpret_cast<char*>(&len), sizeof(len));
			link.resize(len);
			in.read(reinterpret_cast<char*>(&link[0]), len * sizeof(char));
			queuedLinks.insert(link);
		}

		std::uint64_t numParsedLinks;
		in.read(reinterpret_cast<char*>(&numParsedLinks), sizeof(numParsedLinks));
		parsedLinks.clear();
		for(std::uint64_t i = 0; i < numParsedLinks; ++i)
		{
			std::uint64_t len;
			in.read(reinterpret_cast<char*>(&len), sizeof(len));
			link.resize(len);
			in.read(reinterpret_cast<char*>(&link[0]), len * sizeof(char));
			parsedLinks.insert(link);
		}

		Logger::WRITE_TO_LOG(Logger::Info, "Crawler successfully loaded");
		return true;
	}

private:
	std::vector<std::string> whitelist;
	std::unordered_set<std::string> wantedHtmlElements;
	std::list<std::string> linksQueue;
	std::unordered_set<std::string> queuedLinks;
	std::unordered_set<std::string> parsedLinks;
	std::vector<site::SiteProfile> profiles;
	std::string userAgent;
	std::string cacheDirectory;
	std::map<std::string, std::chrono::steady_clock::time_point> lastDownload; // per profile, for the delay

	// page source and HTTP status; only status 200 is cached
	std::string fetch(const std::string &url, const site::SiteProfile &profile, long &status);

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
		"co",
		"dd",
		"de",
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
		"labe",
		"legend",
		"li",
		"mark",
		"p",
		"pre",
		"q",
		"s",
		"samp",
		"section",
		"smal",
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