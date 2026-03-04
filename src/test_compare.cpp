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

	shared_ptr<Cluster> clusterA = make_shared<Cluster>(WordIndex(0));
	shared_ptr<Cluster> clusterB = make_shared<Cluster>(WordIndex(1));
	shared_ptr<Cluster> clusterC = make_shared<Cluster>(WordIndex(2));
	shared_ptr<Cluster> clusterD = make_shared<Cluster>(WordIndex(3));

	ClusterIndex indexA = cc.create(clusterA);
	ClusterIndex indexB = cc.create(clusterB);
	ClusterIndex indexC = cc.create(clusterC);
	ClusterIndex indexD = cc.create(clusterD);

	shared_ptr<Cluster> combined1 = make_shared<Cluster>(WordIndex(0));
	combined1->addReference(indexB);

	combined1->addContent(indexA, indexB, 1, 1);
	combined1->addContent(indexB, indexC, 1, 1);
	combined1->addContent(indexC, cc.getEmptyClusterIndex(), 1, 1);

	combined1->calculatePercentages(cc);

	shared_ptr<Cluster> combined2 = make_shared<Cluster>(WordIndex(0));
	combined2->addReference(indexB);
	combined2->addReference(indexC);

	combined2->addContent(indexA, indexB, 1, 1);
	combined2->addContent(indexB, indexC, 1, 1);
	combined2->addContent(indexC, indexD, 1, 1);
	//combined2->addContent(indexD, cc.getEmptyClusterIndex(), 1, 1);

	combined2->calculatePercentages(cc);

	float score = combined1->compare(*combined2);

	Logger::WRITE_TO_LOG(Logger::Info, "Score: ",score);

	return 0;
}