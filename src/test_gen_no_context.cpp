#include <brain.hpp>
#include <logger.hpp>
#include <iostream>
#include <cstdlib>
#include <ctime>

using std::cout;
using std::endl;
using std::string;

// Minimal smoke-test: train on a few hand-crafted sentences and check that
// generation produces words that actually appeared in the training data.
// No brainfile is loaded, so this is fully self-contained.

int main()
{
	Logger::setLogLevel(Logger::Warning);

	srand(static_cast<unsigned int>(time(nullptr)));

	const string trainingText =
		"The apple is a fruit. "
		"The apple grows on trees. "
		"An apple a day keeps the doctor away. "
		"Apples are red or green. "
		"The fruit is sweet and tasty. "
		"Trees grow in gardens. "
		"A garden has many trees and fruits. "
		"The doctor visits the garden every day.";

	// Collect all tokens that appear in training so we can validate output.
	std::vector<std::string> trainingTokens = tokenizeText(trainingText);
	std::unordered_set<std::string> knownWords(trainingTokens.begin(), trainingTokens.end());

	bool allPassed = true;

	for(int levels = 1; levels <= 3; ++levels)
	{
		cout << "\n=== Brain with " << levels << " level(s) ===" << endl;

		Brain brain(levels);
		brain.train(trainingText, "test");

		const std::vector<std::string> seeds = { "The", "apple", "fruit", "Trees" };

		for(const string &seed : seeds)
		{
			string result = brain.generate(seed, 15);

			cout << "  seed='" << seed << "': " << result << endl;

			// Basic sanity: result must start with the seed word
			if(result.find(seed) != 0)
			{
				cout << "  FAIL: result does not start with seed!" << endl;
				allPassed = false;
				continue;
			}

			// Every generated token must be a word that existed in training
			std::vector<std::string> resultTokens = tokenizeText(result);
			bool ok = true;
			for(const string &tok : resultTokens)
			{
				if(knownWords.find(tok) == knownWords.end())
				{
					cout << "  FAIL: generated unknown token '" << tok << "'" << endl;
					ok = false;
					allPassed = false;
				}
			}
			if(ok) cout << "  OK" << endl;
		}

		// Test that an unknown seed is handled gracefully
		string unknownResult = brain.generate("xyzzy_unknown", 5);
		if(unknownResult.find("Seed unknown") == string::npos)
		{
			cout << "  FAIL: unknown seed did not return error message, got: " << unknownResult << endl;
			allPassed = false;
		}
		else
		{
			cout << "  Unknown-seed handling: OK" << endl;
		}
	}

	if(allPassed)
	{
		Logger::WRITE_TO_LOG(Logger::Status, "All generation tests passed.");
		return 0;
	}
	else
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Some generation tests FAILED.");
		return 1;
	}
}
