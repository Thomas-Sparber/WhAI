#include <crawler.hpp>
#include <logger.hpp>

#include <fstream>

using std::wofstream;
using std::wstring;

int main(int /*argc*/, char */*args*/[])
{
	Crawler crawler;

	crawler.setWhitelist({ "https://en.wikipedia.org" });
	crawler.addLink("https://en.wikipedia.org/wiki/Arthur_Sullivan");

	CrawlerResult result = crawler.processNext();

	wofstream out("test.txt", std::ios::binary);
	out.imbue(std::locale(out.getloc(), new std::codecvt_utf8<wchar_t>));
	for(const wstring &text : result.texts)
	{
		out<<text<<"\n///////////////////\n";
	}

	if(out.fail())Logger::WRITE_TO_LOG(Logger::Error, "Failed to write file");

	Logger::WRITE_TO_LOG(Logger::Status, result.texts.size()," Texts, test.txt created.");

	return 0;
}