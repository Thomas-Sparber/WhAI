#include <brain.hpp>
#include <logger.hpp>

using std::wstring;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain(1);

	//std::vector<std::wstring> tokens = tokenizeText(L"a b c d. a b c d. a b c e");
	//std::vector<WordIndex> indices = brain.getWordIndices(tokens);
	//brain.createClusters(indices);

	brain.train(L"a b c d. a b c d. a b c e", L"test");

	wstring generated = brain.generate(L"a", 1);
	if(generated != L"a b")
	{
		Logger::WRITE_TO_LOG(Logger::Error, generated);
		return 1;
	}

	generated = brain.generate(L"b", 1);
	if(generated != L"b c")
	{
		Logger::WRITE_TO_LOG(Logger::Error, generated);
		return 1;
	}

	std::vector<std::vector<WordVectorComponent>> activations(brain.getBrainLevels().size());
	std::map<WordIndex,double> nextVotes = brain.getNextVotes(brain.getWc().getExistingIndex(L"c"), activations);

	for(auto [word, weight] : nextVotes)
	{
		Logger::WRITE_TO_LOG(Logger::Debug, brain.getWc()[word],": ",weight);
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}