// Hypothesis: training (including multi-threaded dreaming) is deterministic.
// The same text trained into two brains must give identical levels, signatures, contents and successor tables.
#include <brain.hpp>

#include <fstream>
#include <sstream>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

static std::string fingerprint(const Brain &b)
{
	std::stringstream ss;
	for(std::size_t l = 0; l < b.getBrainLevels().size(); ++l)
	{
		ss<<"L"<<l<<":"<<b.getBrainLevels()[l].getAllClusters().size()<<"\n";
		for(ClusterIndex c : b.getBrainLevels()[l].getAllClusters())
		{
			const auto &cluster = b.getCc()[c];
			for(WordIndex w : cluster->getSignature())ss<<w.id<<",";
			ss<<"|";
			for(const ConnectedWord &cw : cluster->getContent())ss<<cw.word.id<<":"<<cw.frequency<<":"<<cw.percentage<<",";
			ss<<"|";
			for(const NextWord &nw : cluster->getNextWords())ss<<nw.word.id<<">"<<nw.nextWord.id<<":"<<nw.frequency<<",";
			ss<<"\n";
		}
	}
	return ss.str();
}

int main(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Error);

	std::string text;
	if(argc > 1)
	{
		std::ifstream in(args[1]);
		text.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	}
	else
	{
		// enough structure for several dreaming epochs and levels
		const char *subjects[] = {"the cat", "a dog", "the bird", "my horse", "the rocket", "a probe", "the whale", "a ship"};
		const char *verbs[] = {"sees", "follows", "chases", "finds", "reaches", "leaves"};
		const char *objects[] = {"the moon", "a tree", "the river", "an island", "the planet", "a bone"};
		for(int i = 0; i < 400; ++i)
		{
			text += std::string(subjects[(i * 7) % 8]) + " " + verbs[(i * 5) % 6] + " " + objects[(i * 3) % 6] + " . ";
		}
	}

	std::string first;
	for(int run = 0; run < 3; ++run)
	{
		Brain brain(5);
		brain.train(text, "test");
		brain.train(text.substr(0, text.size() / 2), "test2");
		brain.cleanup();
		std::string fp = fingerprint(brain);
		if(run == 0)
		{
			first = fp;
			std::size_t clusters = 0;
			for(const auto &l : brain.getBrainLevels())clusters += l.getAllClusters().size();
			Logger::WRITE_TO_LOG(Logger::Status, "clusters in levels: ", clusters);
			CHECK(clusters > 0);
		}
		else
		{
			CHECK(fp == first);
		}
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
