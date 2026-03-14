#include <brain.hpp>

#include <fstream>
#include <iostream>

using std::cout;
using std::endl;
using std::ifstream;
using std::map;
using std::ofstream;
using std::shared_ptr;
using std::sort;
using std::string;
using std::vector;

int main(int argc, char *args[])
{
	if(argc < 3)
	{
		cout<<"Usage: "<<args[0]<<" [command] [text]"<<endl;
		cout<<endl;
		cout<<"Available commands:"<<endl;
		cout<<" - train"<<endl;
		cout<<" - get-vector"<<endl;
		return 1;
	}
	
	Brain brain(5);

	ifstream inBrainFile("brainfile", std::ios::binary);
	if(inBrainFile)brain.load(inBrainFile);

	string command(args[1]);
	string text(args[2]);
	ifstream in(text);
	if(in)
	{
		text = string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
	}

	if(command == "train")
	{
		brain.train(text);

		ofstream outBrainFile("brainfile", std::ios::binary);
		brain.save(outBrainFile);
	}
	else if(command == "get-vector")
	{
		WordIndex index = brain.getWordIndex(text);
		vector<WordVectorComponent> wordVector = brain.createVectorForWord(index);

		bool first = true;
		cout<<text<<": [";
		for(const WordVectorComponent &v : wordVector)
		{
			if(first)first = false;
			else cout<<",";
			cout<<v.length;
		}
		cout<<"]"<<endl;

		vector<WordVectorComponent> sortedVector = wordVector;
		sort(sortedVector.begin(), sortedVector.end(), [](const WordVectorComponent &a, const WordVectorComponent &b)
		{
			return a.length > b.length;
		});

		if(sortedVector.size() >= 3)
		{
			cout<<"Peak clusters:"<<endl;
			for(size_t i = 0; i < 3; ++i)
			{
				cout<<" - {"<<sortedVector[i].length<<"} : "<<brain.getCc()[sortedVector[i].cluster]->to_short_string(brain.getWc())<<endl;
			}
		}
	}
	else if(command == "generate")
	{
		string generated = brain.generate(text, 20);
		cout<<"Generated: "<<generated<<endl;
	}
	else
	{
		cout<<"Unknown command \""<<command<<"\""<<endl;
	}

	return 0;
}