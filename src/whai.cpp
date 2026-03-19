#include <brain.hpp>
#include <textfunctions.hpp>

#include <fstream>
#include <iostream>

using std::endl;
using std::ifstream;
using std::map;
using std::ofstream;
using std::shared_ptr;
using std::sort;
using std::string;
using std::vector;
using std::wcout;
using std::wstring;

int main(int argc, char *args[])
{
	std::locale::global(std::locale(""));
    //std::wcout.imbue(std::locale());

	if(argc < 3)
	{
		wcout<<"Usage: "<<args[0]<<" [command] [text]"<<endl;
		wcout<<endl;
		wcout<<"Available commands:"<<endl;
		wcout<<" - train"<<endl;
		wcout<<" - get-vector"<<endl;
		return 1;
	}
	
	Brain brain(5);

	ifstream inBrainFile("brainfile", std::ios::binary);
	if(inBrainFile)brain.load(inBrainFile);

	wstring command = to_wstring(args[1]);
	wstring source = L"commandline";
	wstring text = to_wstring(args[2]);
	wstring temp;
	if(readUTF8File(args[2], temp))
	{
		source = text;
		text = temp;
	}

	if(command == L"train")
	{
		brain.train(text, source);

		ofstream outBrainFile("brainfile", std::ios::binary);
		brain.save(outBrainFile);
	}
	else if(command == L"get-vector")
	{
		WordIndex index = brain.getWordIndex(text);
		vector<WordVectorComponent> wordVector = brain.createVectorForWord(index);

		bool first = true;
		wcout<<text<<": [";
		for(const WordVectorComponent &v : wordVector)
		{
			if(first)first = false;
			else wcout<<",";
			wcout<<v.length;
		}
		wcout<<"]"<<endl;

		vector<WordVectorComponent> sortedVector = wordVector;
		sort(sortedVector.begin(), sortedVector.end(), [](const WordVectorComponent &a, const WordVectorComponent &b)
		{
			return a.length > b.length;
		});

		if(sortedVector.size() >= 3)
		{
			wcout<<"Peak clusters:"<<endl;
			for(size_t i = 0; i < 3; ++i)
			{
				wcout<<" - {"<<sortedVector[i].length<<"} : "<<brain.getCc()[sortedVector[i].cluster]->to_short_string(brain.getWc())<<endl;
			}
		}
	}
	else if(command == L"generate")
	{
		wstring generated = brain.generate(text, 20);
		wcout<<"Generated: "<<generated<<endl;
	}
	else
	{
		wcout<<"Unknown command \""<<command<<"\""<<endl;
	}

	return 0;
}