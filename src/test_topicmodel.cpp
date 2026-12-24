// Hypotheses for the document topic model:
//  1. every training call is one document with the right length and source, documents survive save/load
//  2. retrieval finds the documents of the context topic, weights are normalized
//  3. P_topic is a probability distribution concentrated on the topic words
//  4. the predictor with topicMode=Documents moves probability to topic words after a neutral word ("the")
//  5. without context nothing is retrieved
#include <nextwordpredictor.hpp>

#include <sstream>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

using std::string;
using std::vector;

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);

	Brain brain(2);
	const vector<string> space = {
		"the rocket reached the orbit near the moon .",
		"a probe left the planet and the rocket followed .",
		"the telescope saw the comet near the planet .",
	};
	const vector<string> ocean = {
		"the whale reached the reef near the island .",
		"a ship left the harbor and the whale followed .",
		"the sailor saw the shark near the reef .",
	};
	for(int round = 0; round < 3; ++round)
	{
		for(const string &s : space)brain.trainStatistics(s, "space.txt");
		for(const string &s : ocean)brain.trainStatistics(s, "ocean.txt");
	}

	// 1. documents
	const auto &docs = brain.getDocuments();
	CHECK(docs.size() == 18);
	CHECK(docs[0].length == 9);
	CHECK(brain.getSc()[docs[0].source] == "space.txt");
	CHECK(brain.getSc()[docs[3].source] == "ocean.txt");
	{
		std::stringstream ss;
		brain.save(ss);
		Brain loaded(2);
		CHECK(loaded.load(ss));
		CHECK(loaded.getDocuments().size() == docs.size());
		CHECK(loaded.getDocuments()[4].length == docs[4].length);
		CHECK(loaded.getDocuments()[4].source == docs[4].source);
		CHECK(loaded.getWordDocuments().size() == brain.getWordDocuments().size());
		CHECK(loaded.getWordDocuments().at(brain.getWc().getExistingIndex("whale").id) == brain.getWordDocuments().at(brain.getWc().getExistingIndex("whale").id));
	}

	TopicModel model;
	model.build(brain);
	const WordContainer &wc = brain.getWc();
	auto idx = [&wc](const string &s){ return wc.getExistingIndex(s); };

	// 2. retrieval
	TopicModel::Options opt;
	opt.topDocuments = 6;
	{
		vector<TopicModel::RetrievedDocument> r = model.retrieve({idx("the"), idx("rocket"), idx("left"), idx("the")}, opt);
		CHECK(!r.empty());
		CHECK(r.size() <= 6);
		double total = 0;
		for(auto &d : r)total += d.weight;
		CHECK(std::abs(total - 1.0) < 1e-9);
		CHECK(brain.getSc()[docs[r[0].document].source] == "space.txt");
		for(std::size_t i = 1; i < r.size(); ++i)CHECK(r[i-1].weight >= r[i].weight);
		CHECK(model.count(r[0].document, idx("rocket")) >= 1);
	}

	// 3. distribution
	{
		auto dist = model.distribution({idx("whale"), idx("reef")}, opt);
		double total = 0;
		for(auto &kv : dist)total += kv.second;
		CHECK(std::abs(total - 1.0) < 1e-9);
		CHECK(dist[idx("shark").id] + dist[idx("island").id] > 0);
		CHECK(dist.count(idx("rocket").id) == 0 || dist[idx("rocket").id] < dist[idx("reef").id]);
	}

	// 4. predictor
	{
		NextWordPredictor predictor(brain);
		predictor.buildIndex();
		NextWordPredictor::Options base;
		NextWordPredictor::Options topical;
		topical.topicMode = NextWordPredictor::Documents;
		topical.beta = 1.0;
		topical.topic.topDocuments = 6;

		auto share = [&](const std::map<WordIndex,double> &p, const vector<string> &words)
		{
			double total = 0, part = 0;
			for(auto &kv : p)total += kv.second;
			for(const string &w : words){auto it = p.find(idx(w)); if(it != p.end())part += it->second;}
			return part / total;
		};
		const vector<string> spaceNouns = {"rocket", "orbit", "moon", "planet", "comet"};
		double before = share(predictor.predict({idx("rocket"), idx("left"), idx("the")}, base), spaceNouns);
		double after = share(predictor.predict({idx("rocket"), idx("left"), idx("the")}, topical), spaceNouns);
		double afterOcean = share(predictor.predict({idx("whale"), idx("left"), idx("the")}, topical), spaceNouns);
		Logger::WRITE_TO_LOG(Logger::Status, "space noun share after 'the': no topic ",before,", space context ",after,", ocean context ",afterOcean);
		CHECK(after > before * 1.3);
		CHECK(afterOcean < before);
	}

	// 6. regression: a topic word that occurs in a large share of the documents (here 50%) must still be used for retrieval
	{
		Brain b(1);
		for(int i = 0; i < 30; ++i)
		{
			b.trainStatistics("the rocket reached the orbit .", "space");
			b.trainStatistics("the whale reached the reef .", "ocean");
		}
		TopicModel m;
		m.build(b);
		auto r = m.retrieve({b.getWc().getExistingIndex("rocket")}, TopicModel::Options());
		CHECK(!r.empty());
		CHECK(b.getSc()[b.getDocuments()[r[0].document].source] == "space");
	}

	// 7. retrieval n-grams: the documents are stored as token sequences and give topic specific continuations.
	// "the X reached the" continues with "orbit" in space documents and "reef" in ocean documents; globally both are equal.
	{
		const auto &tokens = brain.getDocumentTokens();
		CHECK(tokens.size() == docs.size() * 9 || tokens.size() > docs.size());
		CHECK(brain.getWc()[WordIndex(tokens[docs[0].offset + 1])] == "rocket");
		CHECK(docs[1].offset == docs[0].offset + docs[0].length);

		NextWordPredictor predictor(brain);
		predictor.buildIndex();
		NextWordPredictor::Options o;
		o.wittenBell = true;
		o.order = 3;
		o.topicMode = NextWordPredictor::Documents;
		o.beta = 0;
		o.topic.topDocuments = 6;
		o.wRetrieved = 0.8;
		auto local = predictor.retrievedNgramDistribution({idx("the"), idx("rocket"), idx("reached"), idx("the")}, o);
		CHECK(!local.empty());
		double total = 0;
		for(auto &kv : local)total += kv.second;
		CHECK(std::abs(total - 1.0) < 1e-9);
		CHECK(local[idx("orbit").id] > 0.3);
		CHECK(local[idx("orbit").id] > local[idx("reef").id]);
		NextWordPredictor::Options sharp = o;
		sharp.topic.sharpness = 3;
		auto sharpLocal = predictor.retrievedNgramDistribution({idx("the"), idx("rocket"), idx("reached"), idx("the")}, sharp);
		CHECK(sharpLocal[idx("orbit").id] > 2 * sharpLocal[idx("reef").id]);

		auto p = predictor.predict({idx("the"), idx("whale"), idx("reached"), idx("the")}, o);
		o.wRetrieved = 0;
		auto g = predictor.predict({idx("the"), idx("whale"), idx("reached"), idx("the")}, o);
		double withRetrieval = p[idx("reef")] / p[idx("orbit")];
		double without = g[idx("reef")] / g[idx("orbit")];
		Logger::WRITE_TO_LOG(Logger::Status, "reef/orbit after 'the whale reached the': without retrieval ",without,", with ",withRetrieval);
		CHECK(withRetrieval > 1.5 * without);

		// save/load keeps the token sequences
		std::stringstream ss;
		brain.save(ss);
		Brain loaded(2);
		CHECK(loaded.load(ss));
		CHECK(loaded.getDocumentTokens() == tokens);
		CHECK(loaded.getDocuments()[5].offset == docs[5].offset);
	}

	// 5. empty
	CHECK(model.retrieve({}, opt).empty());
	CHECK(model.distribution({}, opt).empty());

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
