#pragma once

#include <string>
#include <vector>

struct CrawlerResult
{

	CrawlerResult() :
		url(),
		texts()
	{}

	std::string url;
	std::vector<std::string> texts;

}; //end struct CrawlerResult