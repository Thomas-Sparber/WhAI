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

	shared_ptr<Cluster> combined = make_shared<Cluster>(WordIndex(0), WordIndex(1));

	combined->addContent(WordIndex(1), WordIndex(2), 1, 1);
	combined->addContent(WordIndex(2), WordIndex(3), 2, 1);
	combined->addContent(WordIndex(3), WordIndex(0), 3, 1);

	combined->calculatePercentages();

	auto resultA = combined->findContent(WordIndex(1));
	if(resultA.size() == 0)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	vector<ConnectedWord> result = combined->findContent(WordIndex(1));
	if(result.size() == 0)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	if(result[0].word != WordIndex(1))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}