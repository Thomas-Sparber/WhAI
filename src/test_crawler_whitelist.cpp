#include <crawler.hpp>
#include <logger.hpp>

int main(int /*argc*/, char */*args*/[])
{
	Crawler crawler;

	crawler.setWhitelist({ "https://en.wikipedia.org" });

	if(!crawler.isInWhitelist("https://en.wikipedia.org/wiki/Main_Page"))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Not in whitelist");
		return 1;
	}

	if(crawler.isInWhitelist("https://google.com"))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "In whitelist");
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}