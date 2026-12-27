#include <crawler.hpp>
#include <httpclient.hpp>
#include <logger.hpp>

#include <algorithm>
#include <cctype>
#include <codecvt>
#include <filesystem>
#include <htmltree.hpp>
#include <htmlelement.h>
#include <locale>
#include <queue>
#include <thread>

using std::ifstream;
using std::ofstream;
using std::queue;
using std::string;
using std::vector;
using std::string;


inline void ltrim(std::string &s)
{
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch)
	{
        return !std::isspace(ch);
    }));
}

inline void rtrim(std::string &s)
{
    s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch)
	{
        return !std::isspace(ch);
    }).base(), s.end());
}

inline void trim(std::string &s)
{
    rtrim(s);
    ltrim(s);
}

vector<string> split(const string &s, const string &delimiter)
{
    vector<string> tokens;
    size_t start = 0;
    size_t end = s.find(delimiter);

    while(end != string::npos) 
    {
        if(end > start)
        {
			string token = s.substr(start, end - start);
			trim(token);
            tokens.push_back(token);
        }
        
        start = end + delimiter.length();
        end = s.find(delimiter, start);
    }

    if(start < s.length()) 
    {
		string token = s.substr(start);
		trim(token);
        tokens.push_back(token);
    }

    return tokens;
}

vector<string> splitContent(const string &s, std::size_t maxEmptyLines=3)
{
	vector<string> tokens;
	string currentString;
	std::size_t emptyLinesCounter = 0;

	for(const string &token : split(s, "\n"))
	{
		if(token.empty())
		{
			++emptyLinesCounter;

			if(emptyLinesCounter >= maxEmptyLines && !currentString.empty())
			{
				tokens.push_back(currentString);
				currentString.clear();
			}
		}
		else
		{
			emptyLinesCounter = 0;
			if(!currentString.empty())currentString += "\n";
			currentString += token;
		}
	}

	if(!currentString.empty())
	{
		tokens.push_back(currentString);
	}

	return tokens;
}

string getLink(const HTMLelement &e, const std::string &url)
{
    if(e.metaData.count("href") == 0) return "";
    
    std::string href = e.metaData.at("href");
    if (href.empty()) return "";

    std::string href_lower = href;
    std::transform(href_lower.begin(), href_lower.end(), href_lower.begin(), [](unsigned char c){ return std::tolower(c); });

    if(href[0] == '#' || (href_lower.length() >= 11 && href_lower.substr(0,11) == "javascript:")) return "";
    if(href_lower.length() >= 4 && href_lower.substr(0,4) == "http") return href;

    std::string domain = "";
    int slashCount = 0;
    for(std::size_t i = 0; i < url.length(); ++i)
    {
        if(url[i] == '/') ++slashCount;
        if(slashCount == 3) break;
        domain += url[i];
    }

    if(href[0] == '/')
    {
        return domain + href;
    }
    else
    {
        std::size_t lastSlashPos = url.find_last_of('/');

        if(lastSlashPos != std::string::npos && lastSlashPos >= 8) 
        {
            return url.substr(0, lastSlashPos + 1) + href;
        }
        else
        {
            return url + "/" + href;
        }
    }
}

string urlToFilename(string url)
{
    string illegalChars = "\\/:?\"<>|*";

    url.erase(std::remove_if(url.begin(), url.end(), [&](char c) {
        return illegalChars.find(c) != string::npos;
    }), url.end());

    return url;
}

std::string Crawler::fetch(const std::string &url, const site::SiteProfile &profile, long &status)
{
	const string filename = cacheDirectory + "/" + urlToFilename(url);
	if(std::filesystem::exists(filename))
	{
		ifstream in(filename, std::ios::binary);
		status = 200;
		return string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
	}

	// politeness: at most one download per delay_ms and site
	auto last = lastDownload.find(profile.name);
	if(last != lastDownload.end())
	{
		const auto wait = std::chrono::milliseconds(profile.delayMs) - (std::chrono::steady_clock::now() - last->second);
		if(wait.count() > 0)std::this_thread::sleep_for(wait);
	}

	HTTPResponse response;
	try
	{
		response = httpGet(url, userAgent);
	}
	catch(const std::exception &e)
	{
		Logger::WRITE_TO_LOG(Logger::Warning, "Download failed: ",url,": ",e.what());
		status = 0;
		lastDownload[profile.name] = std::chrono::steady_clock::now();
		return "";
	}
	lastDownload[profile.name] = std::chrono::steady_clock::now();
	status = response.responseCode;

	// error pages, bot checks with an error status and redirects to login pages must not end up in the cache
	if(status == 200)
	{
		std::filesystem::create_directories(cacheDirectory);
		ofstream out(filename, std::ios::binary);
		out<<response.responseString;
	}
	else Logger::WRITE_TO_LOG(Logger::Warning, "HTTP ",status," for ",url," (not cached)");
	return response.responseString;
}

CrawlerResult Crawler::processUrl(const std::string &url)
{
	CrawlerResult result;
	result.url = url;
	const site::SiteProfile profile = site::profileFor(url, profiles);
	result.profile = profile.name;

	const string html = fetch(url, profile, result.status);
	if(result.status != 200)return result;

	const HTMLelement document = site::parseHtml(html);
	const site::ExtractedPage page = site::extract(document, profile);
	result.title = page.title;
	result.texts = page.paragraphs;
	result.contentFound = page.contentFound;
	if(page.blocked)
	{
		// a bot check must not stay in the cache, otherwise it would be "the page" forever
		std::error_code ec;
		std::filesystem::remove(cacheDirectory + "/" + urlToFilename(url), ec);
		result.status = 403;
		Logger::WRITE_TO_LOG(Logger::Warning, "Bot check / access wall on ",url," (title \"",page.title,"\"): skipped and removed from the cache");
	}
	else if(!page.contentFound)Logger::WRITE_TO_LOG(Logger::Warning, "No content root (profile ",profile.name,") on ",url,": title \"",page.title,"\"");
	return result;
}

// all links of a page that the profile allows, as absolute URLs without fragment
static void collectLinks(const HTMLelement &e, const std::string &url, const site::SiteProfile &profile, std::vector<std::string> &links)
{
	if(e.type == HTMLelement::tag && e.name == "a")
	{
		string link = getLink(e, url);
		const std::size_t hash = link.find('#');
		if(hash != string::npos)link = link.substr(0, hash);
		if(!link.empty() && profile.followLink(link))links.push_back(link);
	}
	for(const HTMLelement &c : e.children)collectLinks(c, url, profile, links);
}

CrawlerResult Crawler::processNext()
{
	if(linksQueue.empty())
	{
		for(const string &link : whitelist)
		{
			linksQueue.push_back(link);
		}
	}

	if(linksQueue.empty())
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Crawler queue empty");
		return CrawlerResult();
	}

	string url = linksQueue.front();
	linksQueue.pop_front();

	const bool alreadyParsed = parsedLinks.count(url) > 0;
	CrawlerResult result = processUrl(url);
	parsedLinks.insert(url);
	if(alreadyParsed)result.texts.clear();

	Logger::WRITE_TO_LOG(Logger::Debug, "Paragraphs: ",result.texts.size()," (profile ",result.profile,")");

	// follow the links of the page (only within the whitelist and the link rules of the profile)
	if(result.status == 200)
	{
		const site::SiteProfile profile = site::profileFor(url, profiles);
		const HTMLelement document = site::parseHtml(fetch(url, profile, result.status));
		std::vector<std::string> links;
		collectLinks(document, url, profile, links);
		for(const string &link : links)
		{
			if(isInWhitelist(link) && queuedLinks.count(link) == 0)
			{
				queuedLinks.insert(link);
				linksQueue.push_back(link);
			}
		}
	}

	return result;
}
