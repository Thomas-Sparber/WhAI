#include <brain.hpp>

#include <fstream>
#include <iostream>
#include <shared_mutex>
#include <unordered_map>

using std::cout;
using std::endl;
using std::shared_mutex;
using std::shared_ptr;
using std::string;
using std::vector;
using std::unordered_map;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain(1);

	vector<string> tokens = TextTokenizer::tokenize("a b c d");
	vector<WordIndex> indices = brain.getWordIndices(tokens);
	vector<ClusterIndex> created = brain.createClusters(indices);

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
	unordered_map<vector<std::size_t>,double,vector_hasher> percentages;
	std::vector<MergeCandidate> mergecandidates = level.calculateMergeCandidates(level.getAllClusters(), false, percentages, percentagesMutex, brain.getCc(), brain.getWc());

	if(mergecandidates.size() != 66)
	{
		Logger::WRITE_TO_LOG(Logger::Debug, "Failed, ",mergecandidates.size());
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}