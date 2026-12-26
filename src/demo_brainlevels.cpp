// Shows how the brain levels fill up, for the README example (tools_gen_apple_corpus.py).
//
// Usage: ./demo_brainlevels <corpusDir> [original|repaired] > out.tsv
//
// original: like "whai train-corpus" without options. For the first paragraph the level 0 clusters are printed
//           before dreaming (the "short-term memory") and all levels after dreaming. After every paragraph the
//           number of clusters per level is printed, and at the end all levels.
// repaired: the A4m2 options (dreaming once over the whole corpus); only the final levels.
// At the end: the cosine similarity of word vectors. The vector of a word has one dimension per cluster (all levels),
// the value is the weight of the word in the cluster content (frequency x percentage, see BrainLevel::createVectorForWord).
//
// Output lines (tab separated):
//   sizes <paragraph> <level 0> ... <level 4>
//   cluster <snapshot> <level 0-4> <signature> <top content words word:weight,...> <sources>
//   cosine <word1> <word2> <value>
#include <brain.hpp>

#include <dirent.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static std::string base(const std::string &path)
{
	std::size_t p = path.find_last_of('/');
	std::string b = p == std::string::npos ? path : path.substr(p + 1);
	return b.size() > 4 ? b.substr(0, b.size() - 4) : b;
}

static void printLevels(Brain &brain, const std::string &snapshot, std::size_t onlyLevel = SIZE_MAX)
{
	const WordContainer &wc = brain.getWc();
	std::vector<BrainLevel> &levels = brain.getBrainLevels();
	for(std::size_t l = 0; l < levels.size(); ++l)
	{
		if(onlyLevel != SIZE_MAX && l != onlyLevel)continue;
		for(ClusterIndex c : levels[l].getAllClusters())
		{
			Cluster &cluster = *brain.getCc()[c];
			std::cout<<"cluster\t"<<snapshot<<"\t"<<l<<"\t";
			for(std::size_t i = 0; i < cluster.getSignature().size(); ++i)std::cout<<(i ? " " : "")<<wc[cluster.getSignature()[i]];
			std::vector<ConnectedWord> content = cluster.getContent();
			std::sort(content.begin(), content.end(), [](const ConnectedWord &a, const ConnectedWord &b)
			{
				double wa = a.frequency * a.percentage, wb = b.frequency * b.percentage;
				return wa > wb || (wa == wb && a.word < b.word);
			});
			std::cout<<"\t";
			for(std::size_t i = 0; i < content.size() && i < 12; ++i)std::cout<<(i ? "," : "")<<wc[content[i].word]<<":"<<content[i].frequency * content[i].percentage;
			std::cout<<"\t";
			for(std::size_t i = 0; i < cluster.getSources().size(); ++i)std::cout<<(i ? "," : "")<<base(brain.getSc()[cluster.getSources()[i].source]);
			std::cout<<"\n";
		}
	}
}

static std::vector<float> wordVector(Brain &brain, const std::string &word)
{
	std::vector<float> v;
	WordIndex w = brain.getWc().getExistingIndex(word);
	for(const BrainLevel &level : brain.getBrainLevels())
	{
		for(const WordVectorComponent &c : level.createVectorForWord(w, brain.getCc()))v.push_back(c.length);
	}
	return v;
}

static double cosine(const std::vector<float> &a, const std::vector<float> &b)
{
	double dot = 0, na = 0, nb = 0;
	for(std::size_t i = 0; i < a.size() && i < b.size(); ++i){ dot += a[i] * b[i]; na += a[i] * a[i]; nb += b[i] * b[i]; }
	return na > 0 && nb > 0 ? dot / std::sqrt(na * nb) : 0.0;
}

int main(int argc, char *args[])
{
	if(argc < 2)
	{
		std::cerr<<"usage: demo_brainlevels <corpusDir> [original|repaired]"<<std::endl;
		return 1;
	}
	Logger::setLogLevel(Logger::Error);
	const std::string mode = argc > 2 ? args[2] : "original";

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
	if(mode == "repaired")
	{
		Brain::DreamOptions o;
		o.deferred = true;
		o.minPairSources = 2;
		o.stopwordDocumentFrequency = 0.2;
		o.storeClusterSuccessors = false;
		o.pass.avoidSingleSourceMerge = true;
		o.pass.candidatesPerWord = 30;
		o.pass.useElbow = false;
		o.pass.cosineSimilarity = true;
		o.pass.minScore = 0.2f;
		o.pass.prefilterCandidates = true;
		o.pass.stripContentStopwords = true;
		o.pass.maxSignature = 20;
		o.pass.cleanCandidateIndex = true;
		brain.setDreamOptions(o);
	}

	std::size_t paragraphs = 0;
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
			if(mode == "original" && paragraphs == 0)
			{
				// train() = statistics + createClusters() + dream(); split here to look at level 0 before dreaming
				brain.createClusters(brain.getWordIndices(tokenizeText(paragraph)), brain.getSourceIndex(file));
				printLevels(brain, "first_paragraph_before_dreaming", 0);
				brain.dream();
				printLevels(brain, "first_paragraph_after_dreaming");
			}
			else brain.train(paragraph, file);
			++paragraphs;
			if(mode == "original")
			{
				std::cout<<"sizes\t"<<paragraphs;
				for(const BrainLevel &level : brain.getBrainLevels())std::cout<<"\t"<<level.getAllClusters().size();
				std::cout<<"\n";
			}
		}
		if(mode == "original")brain.cleanup();
	}
	if(mode == "repaired")brain.dreamDeferred();
	brain.cleanup();
	printLevels(brain, "final");

	const std::vector<std::string> words = {"apple", "pie", "juice", "tree", "iphone", "software", "laptop"};
	for(const std::string &a : words)
	{
		for(const std::string &b : words)std::cout<<"cosine\t"<<a<<"\t"<<b<<"\t"<<cosine(wordVector(brain, a), wordVector(brain, b))<<"\n";
	}
	return 0;
}
