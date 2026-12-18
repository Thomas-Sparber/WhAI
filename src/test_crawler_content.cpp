#include <crawler.hpp>
#include <iostream>

int main()
{
	Crawler crawler;
	
	// Add a real article URL manually
	crawler.addLink("https://en.wikipedia.org/wiki/Apple");
	
	for(int i = 0; i < 1; ++i)
	{
		std::cout << "\n=== Processing page " << (i+1) << " ===" << std::endl;
		CrawlerResult result = crawler.processNext();
		
		std::cout << "URL: " << result.url << std::endl;
		std::cout << "Number of text chunks: " << result.texts.size() << std::endl;
		
		if(result.texts.empty())
		{
			std::cout << "NO TEXT CHUNKS!" << std::endl;
		}
		else
		{
			std::cout << "SUCCESS! Got " << result.texts.size() << " chunks" << std::endl;
			for(size_t j = 0; j < result.texts.size() && j < 2; ++j)
			{
				std::cout << "  Chunk " << (j+1) << ": " << result.texts[j].length() << " chars" << std::endl;
				std::cout << "    " << result.texts[j].substr(0, std::min<size_t>(150, result.texts[j].length())) << "..." << std::endl;
			}
		}
	}
	
	return 0;
}
