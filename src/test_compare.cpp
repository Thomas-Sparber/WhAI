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
	shared_ptr<Cluster> combined1 = make_shared<Cluster>(WordIndex(1), WordIndex(2));

	combined1->addContent(WordIndex(1), 1, 1);
	combined1->addContent(WordIndex(2), 1, 1);
	combined1->addContent(WordIndex(3), 1, 1);

	combined1->addNextWord(WordIndex(1), WordIndex(2), 1);
	combined1->addNextWord(WordIndex(2), WordIndex(3), 1);
	combined1->addNextWord(WordIndex(3), WordIndex(0), 1);

	combined1->calculatePercentages();

	shared_ptr<Cluster> combined2 = make_shared<Cluster>(WordIndex(1), WordIndex(2));
	combined2->addReference(WordIndex(3));

	combined2->addContent(WordIndex(1), 1, 1);
	combined2->addContent(WordIndex(2), 1, 1);
	combined2->addContent(WordIndex(3), 1, 1);
	//combined2->addContent(WordIndex(4), 1, 1);

	combined2->addNextWord(WordIndex(1), WordIndex(2), 1);
	combined2->addNextWord(WordIndex(2), WordIndex(3), 1);
	combined2->addNextWord(WordIndex(3), WordIndex(4), 1);
	//combined2->addNextWord(WordIndex(4), WordIndex(0), 1);

	combined2->calculatePercentages();

	float score = combined1->compare(*combined2);

	Logger::WRITE_TO_LOG(Logger::Info, "Score: ",score);

	return 0;
}