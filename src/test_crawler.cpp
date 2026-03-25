#include <crawler.hpp>
#include <logger.hpp>

#include <fstream>

using std::ofstream;
using std::string;

int main(int /*argc*/, char */*args*/[])
{
	Crawler crawler;

	crawler.setWhitelist({ "https://en.wikipedia.org" });
	crawler.addLink("https://en.wikipedia.org/wiki/Arthur_Sullivan");

	CrawlerResult result = crawler.processNext();

	ofstream out("test.txt", std::ios::binary);
	for(const string &text : result.texts)
	{
		out<<text<<"\n///////////////////\n";
	}

	if(out.fail())Logger::WRITE_TO_LOG(Logger::Error, "Failed to write file");

	Logger::WRITE_TO_LOG(Logger::Status, result.texts.size()," Texts, test.txt created.");

	return 0;
}