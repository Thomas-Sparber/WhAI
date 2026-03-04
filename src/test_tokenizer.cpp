#include <logger.hpp>
#include <texttokenizer.hpp>

#include <iostream>
#include <vector>

using std::cout;
using std::endl;
using std::string;
using std::vector;

int main(int /*argc*/, char */*args*/[])
{
	vector<string> sentences = TextTokenizer::tokenizeSentence("a b c d. a b d e");
	if(sentences.size() != 2)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	if(sentences[0] != "a b c d" || sentences[1] != "a b d e")
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed: ",sentences[0],", ",sentences[1]);
		return 1;
	}

	vector<string> tokens1 = TextTokenizer::tokenize(sentences[0]);
	if(tokens1.size() != 4)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	if(tokens1 != vector<string>({ "a", "b", "c", "d" }))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	vector<string> tokens2 = TextTokenizer::tokenize(sentences[1]);
	if(tokens2.size() != 4)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	if(tokens2 != vector<string>({ "a", "b", "d", "e" }))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}