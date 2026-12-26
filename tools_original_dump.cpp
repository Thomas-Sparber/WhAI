// Trains a brain on a corpus directory exactly like "whai train-corpus" without options (one train() call per
// paragraph, cleanup() after every file) and prints every level: signature, content, successors and sources.
// It uses only the API that already existed in commit 941db8a, so the same file compiles against the original
// headers and against the current ones. tools_original_check.sh compares both outputs.
#include <brain.hpp>

#include <dirent.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char *args[])
{
	if(argc < 2)
	{
		std::cerr<<"usage: tools_original_dump <corpus directory>"<<std::endl;
		return 1;
	}
	Logger::setLogLevel(Logger::Error);

	std::vector<std::string> files;
	if(DIR *dir = opendir(args[1]))
	{
		while(dirent *entry = readdir(dir))
		{
			std::string name(entry->d_name);
			if(name.size() > 4 && name.substr(name.size() - 4) == ".txt")files.push_back(std::string(args[1]) + "/" + name);
		}
		closedir(dir);
	}
	std::sort(files.begin(), files.end());

	Brain brain(5);
	for(const std::string &file : files)
	{
		std::ifstream in(file);
		std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		std::size_t start = 0;
		while(start < content.size())
		{
			std::size_t end = content.find('\n', start);
			if(end == std::string::npos)end = content.size();
			std::string paragraph = content.substr(start, end - start);
			start = end + 1;
			if(paragraph.length() <= 100 || paragraph.find('.') == std::string::npos)continue;
			brain.train(paragraph, file);
		}
		brain.cleanup();
	}
	brain.cleanup();

	const WordContainer &wc = brain.getWc();
	const SourceContainer &sc = brain.getSc();
	std::vector<BrainLevel> &levels = brain.getBrainLevels();
	for(std::size_t l = 0; l < levels.size(); ++l)
	{
		std::cout<<"L"<<l<<" "<<levels[l].getAllClusters().size()<<"\n";
		for(ClusterIndex c : levels[l].getAllClusters())
		{
			Cluster &cluster = *brain.getCc()[c];
			for(WordIndex w : cluster.getSignature())std::cout<<wc[w]<<",";
			std::cout<<" |";
			for(const ConnectedWord &cw : cluster.getContent())std::cout<<" "<<wc[cw.word]<<":"<<cw.frequency<<":"<<cw.percentage;
			std::cout<<" |";
			for(const NextWord &nw : cluster.getNextWords())std::cout<<" "<<wc[nw.word]<<">"<<wc[nw.nextWord]<<":"<<nw.frequency;
			std::cout<<" |";
			for(const Source &s : cluster.getSources())std::cout<<" "<<sc[s.source]<<":"<<s.frequency;
			std::cout<<"\n";
		}
	}
	return 0;
}
