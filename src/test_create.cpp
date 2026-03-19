#include <brain.hpp>

#include <fstream>
#include <iostream>
#include <set>

using std::endl;
using std::shared_ptr;
using std::set;
using std::vector;
using std::wcout;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain(1);

	std::vector<std::wstring> tokens = tokenizeText(L"a b b c c c");
	std::vector<WordIndex> indices = brain.getWordIndices(tokens);
	SourceIndex sourceIndex = brain.getSourceIndex(L"test");
	brain.createClusters(indices, sourceIndex);

	vector<ClusterIndex> created = brain.getBrainLevels()[0].getAllClusters();

	set<ClusterIndex> usedClusters;
	
	wcout<<"Created"<<endl;
	for(ClusterIndex cluster : created)
	{
		bool used = usedClusters.count(cluster) > 0;
		if(!used)usedClusters.insert(cluster);
		wcout<<brain.getCc()[cluster]->to_string(brain.getWc())<<(used ? " (reused)" : "")<<endl;
	}

	return 0;
}