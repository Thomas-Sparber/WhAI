#include <logger.hpp>
#include <textfunctions.hpp>

#include <iostream>
#include <vector>

using std::cout;
using std::endl;
using std::string;
using std::vector;

int main(int /*argc*/, char */*args*/[])
{
	vector<string> tokens = tokenizeText("    a\nb c\n\nd.    a b d e");
	if(tokens.size() != 9)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	if(tokens != vector<string>({ "a", "b", "c", "d", ".", "a", "b", "d", "e" }))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}