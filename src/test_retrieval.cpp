// Hypotheses for the BM25 retrieval index:
//  1. the paragraph that contains the rare query words ranks first
//  2. matching ignores case and punctuation
//  3. rare terms weigh more than frequent ones (idf)
//  4. weighted query terms (expansion) can find a paragraph that shares no original query word, but rank below exact matches
//  5. the document filter restricts the result
#include <retrieval.hpp>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);

	Brain brain(1);
	brain.trainStatistics("The heart pumps blood through the body .", "heart.txt");          // 0
	brain.trainStatistics("Coffee beans are roasted before brewing .", "coffee.txt");        // 1
	brain.trainStatistics("The cardiac muscle contracts in a rhythm .", "heart.txt");        // 2
	brain.trainStatistics("The train left the station , the train was late .", "rail.txt");  // 3

	RetrievalIndex index;
	index.build(brain);
	CHECK(index.size() == 4);

	auto q = [&](const std::string &s){ return index.queryOf(tokenizeText(s)); };

	// 1 + 2
	auto hits = index.search(q("ROASTED coffee!"), 10);
	CHECK(!hits.empty());
	CHECK(hits[0].document == 1);
	CHECK(index.termOf("Heart") == index.termOf("heart"));
	CHECK(index.termOf(".") == index.termOf(".") && q(". , !").empty());

	// 3
	CHECK(index.idf(index.termOf("the")) < index.idf(index.termOf("cardiac")));
	hits = index.search(q("the cardiac"), 10);
	CHECK(hits[0].document == 2);

	// 4: "heart pumps" does not occur in document 2, an expansion term "cardiac" with weight 0.5 finds it
	auto expanded = q("heart pumps");
	expanded[index.termOf("cardiac")] = 0.5;
	hits = index.search(expanded, 10);
	CHECK(hits.size() >= 2);
	CHECK(hits[0].document == 0);
	bool found = false;
	for(auto &h : hits)if(h.document == 2)found = true;
	CHECK(found);

	// 5
	std::vector<bool> allowed = {false, false, true, true};
	hits = index.search(q("heart cardiac train"), 10, allowed);
	for(auto &h : hits)CHECK(h.document == 2 || h.document == 3);

	// topK is deterministic for equal scores
	std::unordered_map<std::uint32_t, double> scores = {{5, 1.0}, {3, 1.0}, {9, 2.0}};
	auto top = RetrievalIndex::topK(scores, 2);
	CHECK(top.size() == 2 && top[0].document == 9 && top[1].document == 3);

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
