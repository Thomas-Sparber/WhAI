#include <crawler.hpp>
#include <iostream>

int main()
{
	Crawler c;
	
	std::vector<std::string> testTags = {"p", "P", "div", "DIV", "span", "SPAN", "table", "TABLE"};
	
	for(const std::string &tag : testTags)
	{
		bool wanted = c.isWantedHtmlElement(tag);
		std::cout << "Tag '" << tag << "': " << (wanted ? "WANTED" : "NOT wanted") << std::endl;
	}
	
	return 0;
}
