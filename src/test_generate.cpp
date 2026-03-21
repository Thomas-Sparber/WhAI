#include <brain.hpp>
#include <logger.hpp>

using std::string;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain(1);

	//std::vector<std::string> tokens = tokenizeText("a b c d. a b c d. a b c e");
	//std::vector<WordIndex> indices = brain.getWordIndices(tokens);
	//brain.createClusters(indices);

	brain.train("a b c d. a b c d. a b c e", "test");

	wstring generated = brain.generate("a", 1);
	if(generated != "a b")
	{
		Logger::WRITE_TO_LOG(Logger::Error, generated);
		return 1;
	}

	generated = brain.generate("b", 1);
	if(generated != "b c")
	{
		Logger::WRITE_TO_LOG(Logger::Error, generated);
		return 1;
	}

	std::vector<std::vector<WordVectorComponent>> activations(brain.getBrainLevels().size());
	std::map<WordIndex,double> nextVotes = brain.getNextVotes(brain.getWc().getExistingIndex("c"), activations);

	for(auto [word, weight] : nextVotes)
	{
		Logger::WRITE_TO_LOG(Logger::Debug, brain.getWc()[word],": ",weight);
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}