// Hypotheses for the dreaming options:
//  1. default: level 0 is cleared after every training call, a word pair cluster only knows the current source
//  2. deferred: level 0 collects word pairs over all training calls, a pair seen in two texts has two sources
//  3. minPairSources: deferred dreaming only uses pairs from at least N sources
//  4. crossSourceOnly: no merged cluster comes from a single source only
//  5. the default options still give the original result (fingerprint equal to a brain without setDreamOptions)
#include <brain.hpp>

#include <cstdlib>
#include <memory>
#include <set>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)
#define CHECK_VOID(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); std::exit(1); } } while(0)

static std::vector<std::string> texts()
{
	// three "articles" about animals, shared vocabulary (cat, dog, food, sleep), different sentences
	return {
		"the cat eats food and the dog eats food . the cat likes to sleep in the sun while the dog likes to sleep at night . a cat and a dog are pets .",
		"my dog eats food every morning . our cat sleeps all day and the dog sleeps near the door . the dog and the cat play together .",
		"a hungry cat wants food , a tired dog wants sleep . the cat eats fish and the dog eats meat . cats and dogs sleep a lot .",
	};
}

static std::size_t totalClusters(const Brain &b)
{
	std::size_t n = 0;
	for(const auto &l : b.getBrainLevels())n += l.getAllClusters().size();
	return n;
}

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);
	const std::vector<std::string> t = texts();
	const char *sources[] = {"a.txt", "b.txt", "c.txt"};

	// 1. default
	{
		Brain b(3);
		for(std::size_t i = 0; i < t.size(); ++i)b.train(t[i], sources[i]);
		std::size_t multi = 0;
		for(const auto &l : b.getBrainLevels())
			for(ClusterIndex c : l.getAllClusters())if(b.getCc()[c]->getSources().size() >= 2)++multi;
		Logger::WRITE_TO_LOG(Logger::Status, "default: ",totalClusters(b)," clusters, ",multi," with >= 2 sources");
	}

	// 2. deferred: before dreaming, level 0 keeps the pair (cat, dog) from all three texts
	Brain::DreamOptions deferred;
	deferred.deferred = true;
	{
		Brain b(3);
		b.setDreamOptions(deferred);
		for(std::size_t i = 0; i < t.size(); ++i)b.train(t[i], sources[i]);
		CHECK(!b.getBrainLevels()[0].getAllClusters().empty());
		CHECK(b.getBrainLevels()[1].getAllClusters().empty()); // nothing dreamed yet
		WordIndex cat = b.getWc().getExistingIndex("cat"), dog = b.getWc().getExistingIndex("dog");
		bool found = false;
		for(ClusterIndex c : b.getBrainLevels()[0].getAllClusters())
		{
			const auto &sig = b.getCc()[c]->getSignature();
			if(sig.size() == 2 && ((sig[0] == cat && sig[1] == dog) || (sig[0] == dog && sig[1] == cat)))
			{
				found = true;
				CHECK(b.getCc()[c]->getSources().size() == 3);
			}
		}
		CHECK(found);
		b.dreamDeferred();
		CHECK(totalClusters(b) > 0);
	}

	// 3. minPairSources
	{
		Brain b(3);
		Brain::DreamOptions o = deferred;
		o.minPairSources = 3;
		o.twoPassCollection = false; // this part checks the filter on collected clusters; 12. checks that both ways are equal
		b.setDreamOptions(o);
		for(std::size_t i = 0; i < t.size(); ++i)b.train(t[i], sources[i]);
		std::size_t before = b.getBrainLevels()[0].getAllClusters().size();
		b.dreamDeferred();
		std::size_t after = 0;
		for(const auto &l : b.getBrainLevels())
			for(ClusterIndex c : l.getAllClusters())
			{
				++after;
				CHECK(b.getCc()[c]->getSources().size() >= 3); // only pairs from all three texts take part
			}
		Logger::WRITE_TO_LOG(Logger::Status, "minPairSources=3: ",before," level 0 clusters collected, ",after," clusters after dreaming");
		CHECK(after > 0);
		CHECK(after < before);
	}

	// 4. crossSourceOnly
	{
		Brain b(3);
		Brain::DreamOptions o = deferred;
		o.crossSourceOnly = true;
		b.setDreamOptions(o);
		for(std::size_t i = 0; i < t.size(); ++i)b.train(t[i], sources[i]);
		b.dreamDeferred();
		for(std::size_t l = 1; l < b.getBrainLevels().size(); ++l)
			for(ClusterIndex c : b.getBrainLevels()[l].getAllClusters())
			{
				// a merged cluster has a signature of more than 2 words; it must combine different sources
				if(b.getCc()[c]->getSignature().size() > 2)CHECK(b.getCc()[c]->getSources().size() >= 2);
			}
	}

	// 6. building blocks: cosine of idf weighted content, source subset rule
	{
		Cluster a, b, c;
		a.addContent(WordIndex(1), 2, 1.0f); a.addContent(WordIndex(2), 1, 1.0f);
		b.addContent(WordIndex(1), 2, 1.0f); b.addContent(WordIndex(2), 1, 1.0f);
		c.addContent(WordIndex(3), 5, 1.0f);
		CHECK(std::abs(BrainLevel::cosine(a, b, {}) - 1.0f) < 1e-5f);
		CHECK(BrainLevel::cosine(a, c, {}) == 0.0f);
		// a word with idf 0 does not count: only word 2 remains, both clusters still identical
		std::vector<float> idf = {1.0f, 0.0f, 1.0f, 1.0f};
		CHECK(std::abs(BrainLevel::cosine(a, b, idf) - 1.0f) < 1e-5f);
		Cluster d;
		d.addContent(WordIndex(1), 2, 1.0f); d.addContent(WordIndex(3), 1, 1.0f);
		CHECK(BrainLevel::cosine(a, d, {}) > 0.0f);
		CHECK(BrainLevel::cosine(a, d, idf) == 0.0f); // they only share the word with idf 0

		a.addSource(SourceIndex(1), 1);
		b.addSource(SourceIndex(1), 1); b.addSource(SourceIndex(2), 1);
		c.addSource(SourceIndex(3), 1);
		CHECK(BrainLevel::sourcesSubset(a, b));
		CHECK(!BrainLevel::sourcesSubset(b, a));
		CHECK(!BrainLevel::sourcesSubset(a, c));
		CHECK(BrainLevel::shareSource(a, b));
		CHECK(!BrainLevel::shareSource(a, c));
	}

	// 7. the configuration of the dreaming experiment: deferred, merges must add sources, prefiltered candidates, cosine
	{
		Brain b(3);
		Brain::DreamOptions o = deferred;
		o.pass.requireNewSources = true;
		o.pass.candidatesPerWord = 30;
		o.pass.useElbow = false;
		o.pass.cosineSimilarity = true;
		o.pass.minScore = 0.2f;
		o.pass.prefilterCandidates = true;
		b.setDreamOptions(o);
		// more text: three sources that describe the same topics with varying words
		const char *subjects[] = {"rocket", "probe", "satellite", "whale", "shark", "dolphin"};
		const char *verbs[] = {"reaches", "orbits", "circles", "swims", "dives", "hunts"};
		const char *objects[] = {"planet", "moon", "comet", "reef", "ocean", "island"};
		for(int s = 0; s < 3; ++s)
		{
			std::string text;
			for(int i = 0; i < 120; ++i)
			{
				int topic = (i / 3) % 2;
				text += std::string("the ") + subjects[topic * 3 + (i + s) % 3] + " " + verbs[topic * 3 + (i * 2 + s) % 3] + " the " + objects[topic * 3 + (i * 5 + s) % 3] + " quickly . ";
			}
			b.train(text, sources[s]);
		}
		b.dreamDeferred();
		std::size_t merged = 0;
		for(std::size_t l = 1; l < b.getBrainLevels().size(); ++l)
			for(ClusterIndex c : b.getBrainLevels()[l].getAllClusters())
			{
				if(b.getCc()[c]->getSignature().size() > 2)
				{
					++merged;
					CHECK(b.getCc()[c]->getSources().size() >= 2);
				}
			}
		Logger::WRITE_TO_LOG(Logger::Status, "experiment configuration: ",merged," merged clusters, all from >= 2 sources");
		CHECK(merged > 0);
	}

	// 8. stopwords by document frequency
	{
		Brain b(2);
		b.trainStatistics("the cat sleeps .", "a");
		b.trainStatistics("the dog sleeps .", "b");
		b.trainStatistics("the bird sings .", "c");
		b.trainStatistics("a fish swims .", "d");
		auto stop = b.stopwordsByDocumentFrequency(0.5);
		const WordContainer &w = b.getWc();
		CHECK(stop->count(w.getExistingIndex("the")) == 1);   // 3 of 4 documents
		CHECK(stop->count(w.getExistingIndex(".")) == 1);     // 4 of 4
		CHECK(stop->count(w.getExistingIndex("sleeps")) == 0); // 2 of 4 is not more than half
		CHECK(stop->count(w.getExistingIndex("cat")) == 0);
	}

	// 9. vector similarity building blocks
	{
		auto vectors = std::make_shared<std::vector<BrainLevel::SparseVector>>(5);
		(*vectors)[1] = {{0, 1.0f}};
		(*vectors)[2] = {{0, 1.0f}};             // word 2 means the same as word 1
		(*vectors)[3] = {{1, 1.0f}};             // word 3 means something else
		BrainLevel::DreamPassOptions o;
		o.wordVectors = vectors;
		Cluster a, b, c;
		a.addContent(WordIndex(1), 1, 1.0f);
		b.addContent(WordIndex(2), 1, 1.0f);
		c.addContent(WordIndex(3), 1, 1.0f);
		auto va = BrainLevel::clusterVector(a, {}, o);
		auto vb = BrainLevel::clusterVector(b, {}, o);
		auto vc = BrainLevel::clusterVector(c, {}, o);
		CHECK(std::abs(BrainLevel::sparseDot(va, vb) - 1.0f) < 1e-5f); // no common word, same meaning
		CHECK(BrainLevel::sparseDot(va, vc) == 0.0f);
		CHECK(BrainLevel::cosine(a, b, {}) == 0.0f);                  // the word based cosine sees no similarity
		std::vector<float> idf = {1, 0, 1, 1, 1};                       // idf 0 removes word 1
		CHECK(BrainLevel::clusterVector(a, idf, o).empty() || BrainLevel::sparseDot(BrainLevel::clusterVector(a, idf, o), vb) == 0.0f);
	}

	// 10. two-stage dreaming and concept vectors
	{
		Brain b(3);
		Brain::DreamOptions o = deferred;
		o.pass.requireNewSources = true;
		o.pass.candidatesPerWord = 30;
		o.pass.useElbow = false;
		o.pass.cosineSimilarity = true;
		o.pass.minScore = 0.2f;
		o.pass.prefilterCandidates = true;
		o.pass.requireNewSources = false;   // every pair occurs in all three sources here, no merge could add a source
		o.pass.avoidSingleSourceMerge = true;
		o.pass.maxSignature = 12;
		o.stopwordDocumentFrequency = 0.6; // every paragraph has one topic, so topic words occur in about half of the documents
		o.pass.stripContentStopwords = true;
		o.twoStage = true;
		b.setDreamOptions(o);
		const char *subjects[] = {"rocket", "probe", "satellite", "whale", "shark", "dolphin"};
		const char *verbs[] = {"reaches", "orbits", "circles", "swims", "dives", "hunts"};
		const char *objects[] = {"planet", "moon", "comet", "reef", "ocean", "island"};
		for(int s = 0; s < 3; ++s)
		{
			for(int p = 0; p < 10; ++p)
			{
				std::string text;
				for(int i = 0; i < 12; ++i)
				{
					int topic = p % 2;
					text += std::string("the ") + subjects[topic * 3 + (i + s + p) % 3] + " " + verbs[topic * 3 + (i * 2 + s) % 3] + " the " + objects[topic * 3 + (i * 5 + s + p) % 3] + " quickly . ";
				}
				b.train(text, sources[s]);
			}
		}
		b.dreamDeferred();
		std::size_t clusters = 0;
		for(std::size_t l = 1; l < b.getBrainLevels().size(); ++l)
			for(ClusterIndex c : b.getBrainLevels()[l].getAllClusters())
			{
				++clusters;
				CHECK(b.getCc()[c]->getSignature().size() <= 12);
			}
		Logger::WRITE_TO_LOG(Logger::Status, "two-stage: ",clusters," clusters on levels >= 2");
		CHECK(clusters > 0);
		CHECK(!b.getDreamOptions().pass.wordVectors); // the concept vectors are only used during stage 2

		auto concepts = b.conceptVectors();
		WordIndex rocket = b.getWc().getExistingIndex("rocket");
		CHECK(rocket.id < concepts->size());
		double norm = 0;
		for(auto &e : (*concepts)[rocket.id])norm += static_cast<double>(e.second) * e.second;
		CHECK((*concepts)[rocket.id].empty() || std::abs(norm - 1.0) < 1e-4);
	}

	// 11. avoidSingleSourceMerge: with one source only nothing is merged, with several sources merges happen
	{
		for(int sourcesUsed : {1, 3})
		{
			Brain b(3);
			Brain::DreamOptions o = deferred;
			o.pass.avoidSingleSourceMerge = true;
			o.pass.candidatesPerWord = 30;
			o.pass.useElbow = false;
			o.pass.cosineSimilarity = true;
			o.pass.minScore = 0.2f;
			o.pass.prefilterCandidates = true;
			o.stopwordDocumentFrequency = 0.6;
			b.setDreamOptions(o);
			for(int p = 0; p < 12; ++p)
			{
				std::string text = (p % 2 == 0) ? "the rocket reaches the planet quickly . the probe orbits the moon quickly . the satellite circles the comet quickly ."
				                                : "the whale swims to the reef quickly . the shark dives in the ocean quickly . the dolphin hunts near the island quickly .";
				b.train(text, sources[p % sourcesUsed]);
			}
			b.dreamDeferred();
			std::size_t merged = 0;
			for(std::size_t l = 1; l < b.getBrainLevels().size(); ++l)
				for(ClusterIndex c : b.getBrainLevels()[l].getAllClusters())if(b.getCc()[c]->getSignature().size() > 2)++merged;
			Logger::WRITE_TO_LOG(Logger::Status, "avoidSingleSourceMerge with ",sourcesUsed," source(s): ",merged," merged clusters");
			if(sourcesUsed == 1)CHECK(merged == 0);
			else CHECK(merged > 0);
		}
	}

	// 12. two-pass collection gives the same clusters as collecting all pairs and filtering afterwards;
	//     without cluster successors the clusters are the same except for the empty successor tables
	{
		auto fingerprint = [](const Brain &b, bool withSuccessors)
		{
			std::string fp;
			for(std::size_t l = 0; l < b.getBrainLevels().size(); ++l)
			{
				fp += "L" + std::to_string(l) + ":";
				for(ClusterIndex c : b.getBrainLevels()[l].getAllClusters())
				{
					const auto &cl = b.getCc()[c];
					for(WordIndex w : cl->getSignature())fp += std::to_string(w.id) + ",";
					fp += "|";
					for(const ConnectedWord &cw : cl->getContent())fp += std::to_string(cw.word.id) + ":" + std::to_string(cw.frequency) + ":" + std::to_string(cw.percentage) + ",";
					fp += "|";
					for(const Source &s : cl->getSources())fp += std::to_string(s.source.id) + ":" + std::to_string(s.frequency) + ",";
					if(withSuccessors){ fp += "|"; for(const NextWord &nw : cl->getNextWords())fp += std::to_string(nw.word.id) + ">" + std::to_string(nw.nextWord.id) + ":" + std::to_string(nw.frequency) + ","; }
					fp += ";";
				}
			}
			return fp;
		};
		auto train = [&](bool twoPass, bool successors)
		{
			auto b = std::make_unique<Brain>(3);
			Brain::DreamOptions o = deferred;
			o.minPairSources = 2;
			o.pass.avoidSingleSourceMerge = true;
			o.pass.candidatesPerWord = 30;
			o.pass.useElbow = false;
			o.pass.cosineSimilarity = true;
			o.pass.minScore = 0.2f;
			o.pass.prefilterCandidates = true;
			o.pass.maxSignature = 12;
			o.stopwordDocumentFrequency = 0.6;
			o.pass.stripContentStopwords = true;
			o.twoPassCollection = twoPass;
			o.storeClusterSuccessors = successors;
			b->setDreamOptions(o);
			for(int p = 0; p < 18; ++p)
			{
				std::string text = (p % 2 == 0) ? "the rocket reaches the planet quickly . the probe orbits the moon quickly . the satellite circles the comet quickly . a rocket and a probe ."
				                                : "the whale swims to the reef quickly . the shark dives in the ocean quickly . the dolphin hunts near the island quickly . a whale and a shark .";
				b->train(text + (p % 3 == 0 ? " the long text has more than one chunk ." : ""), sources[p % 3]);
			}
			std::size_t collected = b->getBrainLevels()[0].getAllClusters().size();
			if(twoPass)CHECK_VOID(collected == 0); // nothing is collected during training
			b->dreamDeferred();
			return b;
		};
		auto onePass = train(false, true);
		auto twoPass = train(true, true);
		auto noSuccessors = train(true, false);
		std::string a = fingerprint(*onePass, true), b = fingerprint(*twoPass, true);
		Logger::WRITE_TO_LOG(Logger::Status, "two-pass collection: fingerprints of ",a.size()," bytes, equal: ",(a == b));
		CHECK(a.size() > 100);
		CHECK(a == b);
		CHECK(fingerprint(*onePass, false) == fingerprint(*noSuccessors, false));
		for(const auto &level : noSuccessors->getBrainLevels())
			for(ClusterIndex c : level.getAllClusters())CHECK(noSuccessors->getCc()[c]->getNextWords().empty());

		// pass 1 on a tiny example: "x y" occurs in sources a and b, "y z" only in a
		Brain tiny(2);
		tiny.trainStatistics("x y z", "a");
		tiny.trainStatistics("x y", "b");
		tiny.trainStatistics("x y", "b");
		auto pairs = tiny.pairsFromSources(2);
		const WordContainer &w = tiny.getWc();
		std::size_t x = w.getExistingIndex("x").id, y = w.getExistingIndex("y").id, z = w.getExistingIndex("z").id;
		CHECK(pairs.count(Brain::pairKey(std::min(x, y), std::max(x, y))) == 1);
		CHECK(pairs.count(Brain::pairKey(std::min(y, z), std::max(y, z))) == 0);
		CHECK(pairs.count(Brain::pairKey(std::min(x, z), std::max(x, z))) == 0);
		CHECK(pairs.size() == 1);
	}

	// 13. the word -> cluster index after collecting has one entry per pair occurrence (weight 1); cleanCandidateIndex
	//     rebuilds it with one entry per cluster and the real content weight
	{
		Brain b(2);
		Brain::DreamOptions o = deferred;
		o.twoPassCollection = false;
		b.setDreamOptions(o);
		for(int i = 0; i < 4; ++i)b.train("the cat chased the dog and the cat ate .", "a.txt");
		WordIndex cat = b.getWc().getExistingIndex("cat");
		BrainLevel level0 = b.getBrainLevels()[0];
		std::size_t entriesBefore = level0.getWordClusterWeight().at(cat).size();
		bool allOne = true;
		for(const auto &e : level0.getWordClusterWeight().at(cat))if(e.second != 1.0f)allOne = false;
		level0.rebuildIndices(b.getCc());
		std::size_t entriesAfter = level0.getWordClusterWeight().at(cat).size();
		std::set<std::size_t> distinct;
		for(ClusterIndex c : level0.getAllClusters())if(b.getCc()[c]->findContent(cat) != b.getCc()[c]->getContent().cend())distinct.insert(c.id);
		Logger::WRITE_TO_LOG(Logger::Status, "index entries for 'cat': ",entriesBefore," after collecting, ",entriesAfter," after rebuild, ",distinct.size()," clusters contain it");
		CHECK(allOne);                              // the problem: every occurrence counts as weight 1
		CHECK(entriesBefore > distinct.size());     // and occurs several times
		CHECK(entriesAfter == distinct.size());     // after the rebuild: one entry per cluster
	}

	// 5. default options == no options
	{
		Brain a(3), b(3);
		b.setDreamOptions(Brain::DreamOptions());
		for(std::size_t i = 0; i < t.size(); ++i){ a.train(t[i], sources[i]); b.train(t[i], sources[i]); }
		CHECK(totalClusters(a) == totalClusters(b));
		for(std::size_t l = 0; l < a.getBrainLevels().size(); ++l)
		{
			const auto &ca = a.getBrainLevels()[l].getAllClusters();
			const auto &cb = b.getBrainLevels()[l].getAllClusters();
			CHECK(ca.size() == cb.size());
			for(std::size_t i = 0; i < ca.size(); ++i)CHECK(a.getCc()[ca[i]]->getSignature() == b.getCc()[cb[i]]->getSignature());
		}
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
