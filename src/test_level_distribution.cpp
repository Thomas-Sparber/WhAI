#include <brain.hpp>
#include <iostream>
#include <fstream>

using namespace std;

int main()
{
	Brain brain(5);

	ifstream inBrainFile("brainfile.backup", std::ios::binary);
	if(!inBrainFile)
	{
		cout << "Could not open brainfile.backup" << endl;
		return 1;
	}
	brain.load(inBrainFile);

	cout << "=== Brain Structure ===" << endl;
	cout << "Words: " << brain.getWc().getWords().size() << endl;
	cout << "Sources: " << brain.getSc().getSources().size() << endl;
	cout << "Total clusters: " << brain.getCc().getClusters().size() << endl;

	cout << "\n=== Level Distribution ===" << endl;
	for(size_t i = 0; i < brain.getBrainLevels().size(); ++i)
	{
		const auto &level = brain.getBrainLevels()[i];
		cout << "Level " << (i+1) << ": " << level.getAllClusters().size() << " clusters" << endl;
	}

	// Sample a few clusters from the top level
	cout << "\n=== Sample clusters from top level ===" << endl;
	const auto &topLevel = brain.getBrainLevels()[brain.getBrainLevels().size() - 1];
	const auto &topClusters = topLevel.getAllClusters();

	for(size_t i = 0; i < min<size_t>(5, topClusters.size()); ++i)
	{
		const auto &cluster = brain.getCc()[topClusters[i]];
		cout << "  Cluster " << i << ": " << cluster->to_short_string(brain.getWc()) << endl;
		cout << "    NextWords: " << cluster->getNextWords().size() << endl;
		cout << "    Content: " << cluster->getContent().size() << " words" << endl;
	}

	return 0;
}
