// Hypothesis: the brain keeps exact word frequencies and word bigram counts and they survive save/load.
#include <brain.hpp>

#include <sstream>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);

	Brain brain(2);
	brain.train("a b c d. a b c d. a b c e", "test");

	const WordContainer &wc = brain.getWc();
	WordIndex a = wc.getExistingIndex("a");
	WordIndex b = wc.getExistingIndex("b");
	WordIndex c = wc.getExistingIndex("c");
	WordIndex d = wc.getExistingIndex("d");
	WordIndex e = wc.getExistingIndex("e");

	// frequencies
	CHECK(brain.getWordFrequency(a) == 3);
	CHECK(brain.getWordFrequency(c) == 3);
	CHECK(brain.getWordFrequency(d) == 2);
	CHECK(brain.getWordFrequency(e) == 1);
	CHECK(brain.getWordFrequency(WordIndex(999999)) == 0);
	CHECK(brain.getTotalWordFrequency() == 12 + 2); // 12 letters + 2 dots

	// bigrams
	const auto &bigrams = brain.getWordBigrams();
	CHECK(bigrams.at(a.id).at(b.id) == 3);
	CHECK(bigrams.at(b.id).at(c.id) == 3);
	CHECK(bigrams.at(c.id).at(d.id) == 2);
	CHECK(bigrams.at(c.id).at(e.id) == 1);
	CHECK(bigrams.at(c.id).count(a.id) == 0);

	// save / load round trip
	std::stringstream ss;
	brain.save(ss);

	Brain loaded(2);
	CHECK(loaded.load(ss));
	CHECK(loaded.getWordFrequency(a) == 3);
	CHECK(loaded.getTotalWordFrequency() == brain.getTotalWordFrequency());
	CHECK(loaded.getWordBigrams().at(c.id).at(d.id) == 2);
	CHECK(loaded.getWordBigrams().size() == brain.getWordBigrams().size());

	// word indices must be stable across save/load (index of a word and word of an index)
	CHECK(loaded.getWc().getWords().size() == brain.getWc().getWords().size());
	CHECK(loaded.getWc().getExistingIndex("c") == c);
	CHECK(loaded.getWc()[c] == "c");
	CHECK(loaded.getWc().getExistingIndex("") == loaded.getWc().getEmptyWordIndex());
	CHECK(loaded.getSc().getSources().size() == brain.getSc().getSources().size());

	// an old format must be rejected instead of misread
	std::stringstream bad;
	bad.write("BRN1", 4);
	Brain rejected(2);
	CHECK(!rejected.load(bad));

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
