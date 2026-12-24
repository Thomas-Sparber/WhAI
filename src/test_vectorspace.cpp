// Hypotheses for the co-occurrence vector space (PPMI):
//  1. words of the same topic are nearest neighbors of each other (purity far above chance)
//  2. the context vector of topic words favors words of that topic
//  3. vectors are L2 normalized, cosine is symmetric and within [0,1]
//  4. unknown words and an empty context are handled
// For comparison the same purity is measured for the cluster based vectors of the brain (reported, not asserted).
#include <nextwordpredictor.hpp>
#include <vectorspace.hpp>

#include <set>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

using std::string;
using std::vector;

static std::uint32_t lcg = 12345;
static std::size_t rnd(std::size_t n)
{
	lcg = lcg * 1664525u + 1013904223u;
	return (lcg >> 8) % n;
}

static const vector<vector<string>> nouns =
{
	{"rocket", "probe", "orbit", "planet", "moon", "comet", "galaxy", "telescope"},
	{"whale", "shark", "reef", "harbor", "wave", "island", "ship", "sailor"},
	{"pan", "recipe", "oven", "flour", "sauce", "onion", "soup", "knife"},
};

static string noun(std::size_t t) { return nouns[t][rnd(nouns[t].size())]; }

static string generate(std::size_t topic)
{
	string text;
	for(int s = 0; s < 6; ++s)
	{
		switch(rnd(3))
		{
			case 0: text += "the " + noun(topic) + " reached the " + noun(topic) + " . "; break;
			case 1: text += "a " + noun(topic) + " and a " + noun(topic) + " are near the " + noun(topic) + " . "; break;
			default: text += "every " + noun(topic) + " left a " + noun(topic) + " in the " + noun(topic) + " . "; break;
		}
	}
	return text;
}

static int topicOf(const string &w)
{
	for(std::size_t t = 0; t < nouns.size(); ++t)for(const string &n : nouns[t])if(n == w)return static_cast<int>(t);
	return -1;
}

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);

	Brain statsBrain(2);
	Brain fullBrain(5);
	for(int i = 0; i < 90; ++i)
	{
		string text = generate(i % 3);
		statsBrain.trainStatistics(text);
		if(i < 45)fullBrain.train(text, "synthetic");
	}

	VectorSpace::Options vo;
	if(getenv("VS_IDF"))vo.dimensionIdfPower = atof(getenv("VS_IDF"));
	if(getenv("VS_MIN"))vo.minCount = atof(getenv("VS_MIN"));
	if(getenv("VS_SMOOTH"))vo.contextSmoothing = atof(getenv("VS_SMOOTH"));
	VectorSpace space;
	space.build(statsBrain, vo);

	const WordContainer &wc = statsBrain.getWc();
	std::size_t hits = 0, total = 0;
	for(std::size_t t = 0; t < nouns.size(); ++t)
	{
		for(const string &n : nouns[t])
		{
			WordIndex w = wc.getExistingIndex(n);
			CHECK(space.hasVector(w));
			if(getenv("VERBOSE")){std::cout<<n<<":";for(auto &nb : space.neighbors(w, 8))std::cout<<" "<<wc[WordIndex(nb.first)]<<"("<<nb.second<<")";std::cout<<std::endl;}
			std::size_t counted = 0;
			for(auto &nb : space.neighbors(w, 40))
			{
				if(topicOf(wc[WordIndex(nb.first)]) < 0)continue; // only content words are compared, function words are topic neutral
				if(++counted > 5)break;
				++total;
				if(topicOf(wc[WordIndex(nb.first)]) == static_cast<int>(t))++hits;
				CHECK(nb.second >= -1e-6 && nb.second <= 1.0 + 1e-6);
			}
		}
	}
	double purity = static_cast<double>(hits) / total;
	Logger::WRITE_TO_LOG(Logger::Status, "PPMI neighbor purity (5 nearest content words in the same topic): ",purity);
	CHECK(purity > 0.9);

	// Reference: cluster vectors of the full brain
	{
		NextWordPredictor clusterSpace(fullBrain);
		clusterSpace.buildIndex();
		NextWordPredictor::Options o;
		o.neighborCount = 5;
		std::size_t chits = 0, ctotal = 0;
		for(std::size_t t = 0; t < nouns.size(); ++t)
		{
			for(const string &n : nouns[t])
			{
				WordIndex w = fullBrain.getWc().getExistingIndex(n);
				o.neighborCount = 40;
				std::size_t counted = 0;
				for(auto &nb : clusterSpace.neighbors(w, o))
				{
					if(topicOf(fullBrain.getWc()[WordIndex(nb.first)]) < 0)continue;
					if(++counted > 5)break;
					++ctotal;
					if(topicOf(fullBrain.getWc()[WordIndex(nb.first)]) == static_cast<int>(t))++chits;
				}
			}
		}
		Logger::WRITE_TO_LOG(Logger::Status, "Cluster neighbor purity (reference): ",ctotal ? static_cast<double>(chits)/ctotal : 0.0," (chance is about 0.33)");
	}

	// 2. context
	{
		vector<WordIndex> ctx = { wc.getExistingIndex("rocket"), wc.getExistingIndex("orbit") };
		auto sim = space.similarity(ctx, 8, 0.8);
		double inTopic = 0, other = 0;
		for(const string &n : nouns[0])inTopic += sim[wc.getExistingIndex(n).id];
		for(const string &n : nouns[1])other += sim[wc.getExistingIndex(n).id];
		CHECK(inTopic > 2 * other);
	}

	// 3. normalization and symmetry
	{
		WordIndex a = wc.getExistingIndex("rocket"), b = wc.getExistingIndex("probe");
		double norm = 0;
		for(auto &e : space.vectorOf(a))norm += static_cast<double>(e.value) * e.value;
		CHECK(std::abs(norm - 1.0) < 1e-4);
		CHECK(std::abs(space.cosine(a, b) - space.cosine(b, a)) < 1e-9);
		CHECK(space.cosine(a, a) > 0.999);
		CHECK(space.cosine(a, b) > space.cosine(a, wc.getExistingIndex("whale")));
	}

	// 4. robustness
	CHECK(space.similarity({}, 8, 0.8).empty());
	CHECK(!space.hasVector(WordIndex(987654)));
	CHECK(space.neighbors(WordIndex(987654), 5).empty());
	CHECK(space.similarity({WordIndex(987654)}, 8, 0.8).empty());

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
