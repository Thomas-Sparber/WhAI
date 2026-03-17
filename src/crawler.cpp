#include <crawler.hpp>
#include <httpclient.hpp>
#include <logger.hpp>

#include <codecvt>
#include <htmlparser.h>
#include <htmlelement.h>

using std::queue;
using std::string;
using std::wstring;


std::string getLink(const HTMLelement &e, const std::string &url)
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

wstring Crawler::processNext()
{
	if(linksQueue.empty())
	{
		std::size_t counter = 0;
		for(auto it = queuedLinks.begin(); it != queuedLinks.end() && counter < 10; ++it, ++counter)
		{
			linksQueue.push(*it);
		}

		if(linksQueue.empty())
		{
			for(const string &link : whitelist)
			{
				linksQueue.push(link);
			}
		}
	}

	if(linksQueue.empty())
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Crawler queue empty");
		return L"";
	}

	string url = linksQueue.front();
	linksQueue.pop();

	HTTPResponse response = httpGet(url);

	HTMLparser parser;
	HTMLelement site;
	parser.parse(response.responseString, site);

	//Get the html page as pure text
	string content;
	if(parsedLinks.count(url) == 0)
	{
		content = site.getFormattedString([this] (const HTMLelement &e)
		{
			return isWantedHtmlElement(e.name);
		});
	}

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
				linksQueue.push(link);
			}
		}

		for(auto it = e->children.begin(); it != e->children.end(); ++it)q.push(&(*it));
	}

	return to_wstring(content);
}