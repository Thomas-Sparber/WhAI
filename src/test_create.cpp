#include <brain.hpp>

#include <fstream>
#include <iostream>
#include <set>

using std::cout;
using std::endl;
using std::shared_ptr;
using std::set;
using std::vector;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain(1);

	std::vector<std::string> tokens = TextTokenizer::tokenize("a b b c c c");
	std::vector<WordIndex> indices = brain.getWordIndices(tokens);
	vector<ClusterIndex> created = brain.createClusters(indices);

	set<ClusterIndex> usedClusters;
	
	cout<<"Created"<<endl;
	for(ClusterIndex cluster : created)
	{
		bool used = usedClusters.count(cluster) > 0;
		if(!used)usedClusters.insert(cluster);
		cout<<brain.getCc()[cluster]->to_string(brain.getWc(), brain.getCc())<<(used ? " (reused)" : "")<<endl;
	}

	return 0;
}