// Hypotheses for the dreaming options:
//  1. default: level 0 is cleared after every training call, a word pair cluster only knows the current source
//  2. deferred: level 0 collects word pairs over all training calls, a pair seen in two texts has two sources
//  3. minPairSources: deferred dreaming only uses pairs from at least N sources
//  4. crossSourceOnly: no merged cluster comes from a single source only
//  5. the default options still give the original result (fingerprint equal to a brain without setDreamOptions)
#include <brain.hpp>

#include <set>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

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
