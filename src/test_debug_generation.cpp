#include <brain.hpp>
#include <iostream>
#include <fstream>

using namespace std;

int main()
{
	Brain brain(5);

	ifstream inBrainFile("brainfile", std::ios::binary);
	if(!inBrainFile) return 1;
	brain.load(inBrainFile);

	cout << "Total sources: " << brain.getSc().getSources().size() << endl;
	for(size_t i = 0; i < min((size_t)30, brain.getSc().getSources().size()); ++i)
	{
		cout << "Source " << i << ": " << brain.getSc()[SourceIndex(i)] << endl;
	}

	return 0;
}
