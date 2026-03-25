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
	vector<string> words = { "a", "b", "c" };

	shared_ptr<Cluster> combined = make_shared<Cluster>(WordIndex(1), WordIndex(2));

	combined->addContent(WordIndex(1), 1, 1);
	combined->addContent(WordIndex(2), 2, 1);
	combined->addContent(WordIndex(3), 3, 1);
	
	combined->addNextWord(WordIndex(1), WordIndex(2), 1);
	combined->addNextWord(WordIndex(2), WordIndex(3), 2);
	combined->addNextWord(WordIndex(3), WordIndex(0), 3);

	combined->calculatePercentages();

	auto resultA = combined->findContent(WordIndex(1));
	if(resultA == combined->getContent().cend())
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	if(resultA->word != WordIndex(1))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}