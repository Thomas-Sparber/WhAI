#include <crawler.hpp>
#include <logger.hpp>

using std::wstring;

int main(int /*argc*/, char */*args*/[])
{
	Crawler crawler;

	crawler.setWhitelist({ "https://en.wikipedia.org" });

	wstring text = crawler.processNext();

	Logger::WRITE_TO_LOG(Logger::Status, text);

	return 0;
}