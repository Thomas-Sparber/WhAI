#include <cluster.hpp>
#include <clustercontainer.hpp>

#include <fstream>
#include <iostream>

using std::cout;
using std::endl;
using std::make_shared;
using std::shared_ptr;
using std::string;
using std::vector;

int main(int /*argc*/, char */*args*/[])
{
	ClusterContainer cc;

	vector<string> words = { "a", "b", "c" };

	shared_ptr<Cluster> clusterA = make_shared<Cluster>(WordIndex(0));
	shared_ptr<Cluster> clusterB = make_shared<Cluster>(WordIndex(1));
	shared_ptr<Cluster> clusterC = make_shared<Cluster>(WordIndex(2));

	ClusterIndex indexA = cc.create(clusterA);
	ClusterIndex indexB = cc.create(clusterB);
	ClusterIndex indexC = cc.create(clusterC);

	shared_ptr<Cluster> combined = make_shared<Cluster>(WordIndex(0));
	combined->addReference(indexB);

	combined->addContent(indexA, 1, 1);
	combined->addContent(indexB, 2, 1);
	combined->addContent(indexC, 3, 1);

	size_t referenceFrequency = combined->getReferenceFrequency(cc);
	if(referenceFrequency != 2)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed. Reference frequency: ",referenceFrequency);
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}