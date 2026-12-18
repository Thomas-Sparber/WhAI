#include <brain.hpp>
#include <iostream>
#include <fstream>
#include <iomanip>

using namespace std;

int main()
{
	ifstream in("apple.txt");
	if(!in)
	{
		cout << "Could not open apple.txt" << endl;
		return 1;
	}
	string text((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());

	cout << "Training Brain on apple.txt (" << text.size() << " bytes)..." << endl;

	// Let's test with 1 level and with 3 levels
	cout << "\n--- TEST 1: Brain with 1 level ---" << endl;
	{
		Brain brain(1);
		brain.train(text, "apple.txt");

		cout << "Generated from 'apple' (length 30):" << endl;
		cout << brain.generate("apple", 30) << endl;

		cout << "Generated from 'The' (length 30):" << endl;
		cout << brain.generate("The", 30) << endl;

		cout << "Generated from 'Apple' (length 30):" << endl;
		cout << brain.generate("Apple", 30) << endl;
	}

	cout << "\n--- TEST 2: Brain with 3 levels ---" << endl;
	{
		Brain brain(3);
		brain.train(text, "apple.txt");

		cout << "Generated from 'apple' (length 30):" << endl;
		cout << brain.generate("apple", 30) << endl;

		cout << "Generated from 'The' (length 30):" << endl;
		cout << brain.generate("The", 30) << endl;

		cout << "Generated from 'Apple' (length 30):" << endl;
		cout << brain.generate("Apple", 30) << endl;
	}

	return 0;
}
