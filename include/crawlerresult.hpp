#pragma once

#include <string>
#include <vector>

struct CrawlerResult
{

	CrawlerResult() :
		url(),
		title(),
		texts(),
		profile(),
		status(0),
		contentFound(false)
	{}

	std::string url;
	std::string title;
	std::vector<std::string> texts; // the paragraphs of the article text
	std::string profile;            // name of the site profile used for the extraction
	long status;                    // HTTP status (200 also for pages from the cache)
	bool contentFound;              // false: the page had no content root (bot check, error page, wrong profile)

}; //end struct CrawlerResult