#include <brain.hpp>

#include <fstream>
#include <iostream>
#include <set>

using std::cout;
using std::endl;
using std::shared_ptr;
using std::set;
using std::string;
using std::vector;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain(1);

	vector<string> tokens = tokenizeText("a b b c c c");
	vector<WordIndex> indices = brain.getWordIndices(tokens);
	SourceIndex sourceIndex = brain.getSourceIndex("test");
	brain.createClusters(indices, sourceIndex);

	vector<ClusterIndex> created = brain.getBrainLevels()[0].getAllClusters();

	set<ClusterIndex> usedClusters;
	
	cout<<"Created"<<endl;
	for(ClusterIndex cluster : created)
	{
		bool used = usedClusters.count(cluster) > 0;
		if(!used)usedClusters.insert(cluster);
		cout<<brain.getCc()[cluster]->to_string(brain.getWc())<<(used ? " (reused)" : "")<<endl;
	}

	return 0;
}