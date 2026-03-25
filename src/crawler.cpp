#include <crawler.hpp>
#include <httpclient.hpp>
#include <logger.hpp>

#include <algorithm>
#include <cctype>
#include <codecvt>
#include <filesystem>
#include <htmlparser.h>
#include <htmlelement.h>
#include <locale>
#include <queue>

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

CrawlerResult Crawler::processNext()
{
	CrawlerResult result;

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
		return result;
	}

	string url = linksQueue.front();
	linksQueue.pop_front();

	string responseString;
	string filename = "cache/" + urlToFilename(url);
	if(std::filesystem::exists(filename))
	{
		ifstream in(filename);
		responseString = string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
	}
	else
	{
		HTTPResponse response = httpGet(url);
		responseString = response.responseString;

		ofstream out(filename);
		out<<responseString;
	}

	HTMLparser parser;
	HTMLelement site;
	parser.parse(responseString, site);

	//Get the html page as pure text
	string content;
	if(parsedLinks.count(url) == 0)
	{
		if(url.find("https://en.wikipedia.org") == 0)
		{
			//Wikipedia content
			content = site.getFormattedString([this] (const std::list<const HTMLelement*> &parents, const HTMLelement &e)
			{
				if(!isWantedHtmlElement(e.name))return false;

				/*if(e.name == "div")
				{
					auto it = e.metaData.find("id");
					if(it != e.metaData.cend())
					{
						if(it->second == "mw-content-text")
						{
							Logger::WRITE_TO_LOG(Logger::Debug, "Wikipedia content found");
							return true;
						}
					}
				}*/

				for(const HTMLelement *parent : parents)
				{
					auto it = parent->metaData.find("id");
					if(it != parent->metaData.cend())
					{
						if(it->second == "mw-content-text")
						{
							//Logger::WRITE_TO_LOG(Logger::Debug, "Wikipedia content found in parent");
							return true;
						}
					}
				}

				return false;
			});
		}
		else
		{
			content = site.getFormattedString([this] (const std::list<const HTMLelement*> &/*parents*/, const HTMLelement &e)
			{
				return isWantedHtmlElement(e.name);
			});
		}
	}

	Logger::WRITE_TO_LOG(Logger::Debug, "Content size: ",content.size());

	parsedLinks.insert(url);

	//Find all links using BFS
	queue<const HTMLelement*> q;
	q.push(&site);
	while(!q.empty())
	{
		const HTMLelement *e = q.front();
		q.pop();
		string tag = e->name;
		std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c){ return std::tolower(c); });
		if(tag == "a")
		{
			string link = getLink(*e, url);
			if(link != "" && isInWhitelist(link) && queuedLinks.count(link) == 0)
			{
				queuedLinks.insert(link);
				linksQueue.push_back(link);
			}
		}

		for(auto it = e->children.begin(); it != e->children.end(); ++it)q.push(&(*it));
	}

	result.url = url;
	result.texts = splitContent(content);
	return result;
}