#include <brain.hpp>

#include <fstream>
#include <iostream>
#include <shared_mutex>
#include <unordered_map>

using std::cout;
using std::endl;
using std::shared_mutex;
using std::shared_ptr;
using std::vector;
using std::unordered_map;
using std::wstring;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain(1);

	vector<wstring> tokens = tokenizeText(L"a b c d");
	vector<WordIndex> indices = brain.getWordIndices(tokens);
	SourceIndex sourceIndex = brain.getSourceIndex(L"test");
	brain.createClusters(indices, sourceIndex);

	BrainLevel &level = brain.getBrainLevels()[0];

	const std::unordered_map<WordIndex, std::vector<ClusterIndex>>& clustersByWordId = level.getClustersByWordId();
	if(clustersByWordId.size() != 4)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",clustersByWordId.size());
		return 1;
	}

	auto it = clustersByWordId.begin();
	WordIndex word = it->first;
	const std::vector<ClusterIndex> &clusters = it->second;
	for(ClusterIndex cluster : clusters)
	{
		shared_ptr<Cluster> c = brain.getCc()[cluster];
		vector<ConnectedWord> content = c->findContent(word);
		if(content.size() == 0)
		{
			Logger::WRITE_TO_LOG(Logger::Error, "Failed");
			return 1;
		}
	}

	shared_mutex percentagesMutex;
	std::unordered_map<std::pair<const std::vector<WordIndex>&,const std::vector<WordIndex>&>,double,vector_pair_hasher> percentages;
	std::vector<MergeCandidate> mergecandidates = level.calculateMergeCandidates(level.getAllClusters(), {}, percentages, percentagesMutex, brain.getCc(), brain.getWc());

	if(mergecandidates.size() != 15)
	{
		Logger::WRITE_TO_LOG(Logger::Debug, "Failed, ",mergecandidates.size());
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}