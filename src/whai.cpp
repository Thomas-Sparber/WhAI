#include <brain.hpp>
#include <crawler.hpp>
#include <textfunctions.hpp>
#include <workqueue.hpp>

#include <fstream>
#include <iostream>
#include <thread>

using std::cout;
using std::endl;
using std::ifstream;
using std::map;
using std::ofstream;
using std::shared_ptr;
using std::sort;
using std::string;
using std::thread;
using std::vector;

int main(int argc, char *args[])
{
	if(argc < 3)
	{
		cout<<"Usage: "<<args[0]<<" [command] [text]"<<endl;
		cout<<endl;
		cout<<"Available commands:"<<endl;
		cout<<" - train"<<endl;
		cout<<" - get-vector"<<endl;
		cout<<" - generate"<<endl;
		cout<<" - crawl [optional-max-links]"<<endl;
		return 1;
	}
	
	Brain brain(5);

	ifstream inBrainFile("brainfile", std::ios::binary);
	if(inBrainFile)brain.load(inBrainFile);

	string command(args[1]);
	string source = "commandline";
	string text(args[2]);
	
	ifstream in(text);
	if(in)
	{
		source = text;
		text = string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
	}

	if(command == "train")
	{
		brain.train(text, source);

		ofstream outBrainFile("brainfile", std::ios::binary);
		brain.save(outBrainFile);
	}
	else if(command == "get-vector")
	{
		WordIndex index = brain.getWordIndex(text);
		vector<WordVectorComponent> wordVector = brain.createVectorForWord(index);

		bool first = true;
		cout<<text<<": [";
		for(const WordVectorComponent &v : wordVector)
		{
			if(first)first = false;
			else cout<<",";
			cout<<v.length;
		}
		cout<<"]"<<endl;

		vector<WordVectorComponent> sortedVector = wordVector;
		sort(sortedVector.begin(), sortedVector.end(), [](const WordVectorComponent &a, const WordVectorComponent &b)
		{
			return a.length > b.length;
		});

		if(sortedVector.size() >= 3)
		{
			cout<<"Peak clusters:"<<endl;
			for(size_t i = 0; i < 3; ++i)
			{
				cout<<" - {"<<sortedVector[i].length<<"} : "<<brain.getCc()[sortedVector[i].cluster]->to_short_string(brain.getWc())<<endl;
			}
		}
	}
	else if(command == "generate")
	{
		string generated = brain.generate(text, 20);
		cout<<"Generated: "<<generated<<endl;
	}
	else if(command == "crawl")
	{
		Logger::setLogLevel(Logger::Info);

		Crawler crawler;
		WorkQueue<CrawlerResult> workQueue;

		bool hasMaxLimit = false;
		std::size_t maxLimit = 0;
		if(argc > 2)
		{
			hasMaxLimit = true;
			maxLimit = atoi(args[2]);
		}

		{
			ifstream inCrawlerFile("crawlerfile", std::ios::binary);
			if(inCrawlerFile)crawler.load(inCrawlerFile);
		}

		bool running = true;
		std::size_t pagesParsed = 0;
		thread t([&crawler,&workQueue,&running]()
		{
			while(running)
			{
				const CrawlerResult &result = crawler.processNext();
				workQueue.push(result);
			}
		});

		while(!hasMaxLimit || pagesParsed < maxLimit)
		{
			CrawlerResult result;
			if(workQueue.pop(result))
			{
				for(const std::string &text : result.texts)
				{
					if(text.length() > 100)
					{
						brain.train(text, result.url);
					}
				}

				brain.cleanup();

				++pagesParsed;
				Logger::setKPICounter("Pages-parsed", pagesParsed);
			}
		}

		workQueue.setFinished();
		running = false;
		t.join();

		ofstream outCrawlerFile("crawlerfile", std::ios::binary);
		crawler.save(outCrawlerFile);

		ofstream outBrainFile("brainfile", std::ios::binary);
		brain.save(outBrainFile);
	}
	else
	{
		cout<<"Unknown command \""<<command<<"\""<<endl;
	}

	return 0;
}