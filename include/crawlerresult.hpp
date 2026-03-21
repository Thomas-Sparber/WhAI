#pragma once

#include <string>
#include <vector>

struct CrawlerResult
{

	CrawlerResult() :
		url(),
		texts()
	{}

	std::wstring url;
	std::vector<std::wstring> texts;

}; //end struct CrawlerResult