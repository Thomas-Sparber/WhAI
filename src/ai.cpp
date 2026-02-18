#include <brain.hpp>
#include <texttokenizer.hpp>

#include <fstream>
#include <iostream>

using std::cout;
using std::endl;
using std::ifstream;
using std::map;
using std::shared_ptr;
using std::string;
using std::vector;

int main(int argc, char *args[])
{
	if(argc == 1)
	{
		cout<<"Usage: "<<args[0]<<" [Text]"<<endl;
		return 1;
	}
	
	Brain brain;

	string text(args[1]);
	ifstream in(text);
	if(in)
	{
		text = string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
	}
	
	for(const string &sentence : TextTokenizer::tokenizeSentence(text))
	{
		vector<string> tokens = TextTokenizer::tokenize(sentence);
		cout<<tokens.size()<<" tokens"<<endl;

		vector<std::size_t> indices = brain.getIndices(tokens);
		vector<shared_ptr<Cluster> > clusters = brain.createClusters(indices);

		//brain.combineAllClusters(clusters);
		//cout<<"All combined clusters: "<<clusters.size()<<endl;
	}

	cout<<"Finished. All clusters:"<<endl;
	for(shared_ptr<Cluster> cluster : brain.getAllClusters())cout<<" - "<<cluster->to_string(brain.getAllWords())<<endl;

	return 0;
}