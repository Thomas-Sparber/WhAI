#include <brain.hpp>
#include <iostream>
#include <fstream>
#include <iomanip>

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

	cout << "Loaded: " << brain.getWc().getWords().size() << " words, "
	     << brain.getCc().getClusters().size() << " clusters" << endl;

	// Test word: "the"
	vector<string> testWords = {"the", "The", "apple", "is", "a", "Wikipedia"};

	for(const string &word : testWords)
	{
		WordIndex idx = brain.getWc().getExistingIndex(word);
		if(idx == brain.getWc().getEmptyWordIndex())
		{
			cout << "\nWord '" << word << "': NOT FOUND" << endl;
			continue;
		}

		cout << "\n=== Word: '" << word << "' ===" << endl;

		// Get next-word predictions using the generation logic
		vector<vector<WordVectorComponent>> activations(brain.getBrainLevels().size());
		map<WordIndex, double> votes = brain.getNextVotes(idx, activations);

		cout << "Total votes: " << votes.size() << endl;

		if(votes.empty())
		{
			cout << "  NO VOTES!" << endl;
		}
		else
		{
			// Show top 10
			vector<pair<WordIndex, double>> sorted(votes.begin(), votes.end());
			sort(sorted.begin(), sorted.end(), [](auto &a, auto &b) { return a.second > b.second; });

			cout << "  Top 10 next words:" << endl;
			for(size_t i = 0; i < min<size_t>(10, sorted.size()); ++i)
			{
				cout << "    " << setw(3) << (i+1) << ". "
				     << setw(20) << left << brain.getWc()[sorted[i].first]
				     << " (weight: " << fixed << setprecision(2) << sorted[i].second << ")" << endl;
			}
		}
	}

	return 0;
}
