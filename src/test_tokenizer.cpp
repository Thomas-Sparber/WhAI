#include <logger.hpp>
#include <textfunctions.hpp>

#include <iostream>
#include <vector>

using std::cout;
using std::endl;
using std::vector;
using std::wstring;

int main(int /*argc*/, char */*args*/[])
{
	vector<wstring> tokens = tokenizeText(L"    a\nb c\n\nd.    a b d e");
	if(tokens.size() != 9)
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	if(tokens != vector<wstring>({ L"a", L"b", L"c", L"d", L".", L"a", L"b", L"d", L"e" }))
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed");
		return 1;
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}