// Hypothesis: the syntactic token set contains punctuation and closed-class words in any capitalization, but no topic
// words, also when a topic word is in every document (unlike the stopwords by document frequency).
#include <brain.hpp>

#include <iostream>

#define CHECK(cond) do { if(!(cond)) { std::cout<<"FAIL line "<<__LINE__<<": " #cond<<std::endl; return 1; } } while(0)

int main()
{
	Logger::setLogLevel(Logger::Error);
	Brain brain(5);
	for(int i = 0; i < 10; ++i)brain.trainStatistics("The apple is red, and the apple tree grows in the orchard. Apple pie!", "s" + std::to_string(i));
	auto syntactic = brain.syntacticTokenSet();
	auto has = [&](const std::string &w){ WordIndex x = brain.getWc().getExistingIndex(w); return x != brain.getWc().getEmptyWordIndex() && syntactic->count(x) > 0; };
	CHECK(has(".") && has(",") && has("!"));
	CHECK(has("The") && has("the") && has("and") && has("in") && has("is"));
	CHECK(!has("apple") && !has("Apple") && !has("orchard") && !has("red"));
	auto byDf = brain.stopwordsByDocumentFrequency(0.2);
	CHECK(byDf->count(brain.getWc().getExistingIndex("apple")) == 1); // the df stopwords do contain the topic word
	std::cout<<"PASS"<<std::endl;
	return 0;
}
