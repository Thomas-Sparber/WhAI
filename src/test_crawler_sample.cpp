#include <crawler.hpp>
#include <iostream>
#include <fstream>

int main()
{
	Crawler crawler;
	crawler.addLink("https://en.wikipedia.org/wiki/Apple");
	
	std::cout << "Processing Apple article..." << std::endl;
	CrawlerResult result = crawler.processNext();
	
	std::cout << "URL: " << result.url << std::endl;
	std::cout << "Total chunks: " << result.texts.size() << std::endl;
	
	// Save all chunks to a file for inspection
	std::ofstream out("crawler_output.txt");
	for(size_t i = 0; i < result.texts.size(); ++i)
	{
		out << "=== CHUNK " << (i+1) << " (" << result.texts[i].length() << " chars) ===" << std::endl;
		out << result.texts[i] << std::endl;
		out << std::endl;
	}
	out.close();
	
	std::cout << "Saved all chunks to crawler_output.txt" << std::endl;
	
	// Show summary
	size_t goodChunks = 0;
	size_t badChunks = 0;
	
	for(const auto &text : result.texts)
	{
		bool isGood = (text.length() > 100 && 
		               (text.find('.') != std::string::npos || 
		                text.find('?') != std::string::npos ||
		                text.find('!') != std::string::npos));
		
		if(isGood) ++goodChunks;
		else ++badChunks;
	}
	
	std::cout << "Good chunks (>100 chars, has punctuation): " << goodChunks << std::endl;
	std::cout << "Bad chunks: " << badChunks << std::endl;
	
	return 0;
}
