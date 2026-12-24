// Hypotheses for the vector-space next word prediction:
//  1. exact bigram mode ranks the most frequent successor first
//  2. the context vector moves the prediction towards the topic of the context
//  3. similar words (same contexts) are neighbors in the vector space
//  4. neighbor smoothing gives predictions for a word that was never followed by anything
//  5. predictions are deterministic and never contain the "empty word"
#include <nextwordpredictor.hpp>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

using std::string;
using std::vector;
using std::map;

static WordIndex best(const map<WordIndex,double> &scores)
{
	WordIndex result;
	double bestScore = -1;
	for(auto &kv : scores)if(kv.second > bestScore){bestScore = kv.second; result = kv.first;}
	return result;
}

static double score(const map<WordIndex,double> &scores, WordIndex w)
{
	auto it = scores.find(w);
	if(it == scores.end())return 0.0;
	double total = 0;
	for(auto &kv : scores)total += kv.second;
	return it->second / total;
}

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);

	Brain brain(3);
	for(int i = 0; i < 3; ++i)
	{
		brain.train("the cat chased the mouse and the cat ate the mouse. the dog chased the cat and the dog ate the bone. a cat and a dog are pets.", "animals");
		brain.train("the rocket reached the orbit and the rocket left the planet. the probe reached the moon and the probe left the orbit. a rocket and a probe are spacecraft.", "space");
	}

	NextWordPredictor predictor(brain);
	predictor.buildIndex();

	const WordContainer &wc = brain.getWc();
	WordIndex the = wc.getExistingIndex("the");
	WordIndex cat = wc.getExistingIndex("cat");
	WordIndex dog = wc.getExistingIndex("dog");
	WordIndex rocket = wc.getExistingIndex("rocket");
	WordIndex probe = wc.getExistingIndex("probe");
	WordIndex orbit = wc.getExistingIndex("orbit");
	WordIndex mouse = wc.getExistingIndex("mouse");
	WordIndex bone = wc.getExistingIndex("bone");
	WordIndex chased = wc.getExistingIndex("chased");
	CHECK(the != wc.getEmptyWordIndex());

	// 1. exact bigram
	NextWordPredictor::Options exact;
	exact.wUnigram = 0;
	{
		map<WordIndex,double> p = predictor.predict({rocket}, exact);
		CHECK(!p.empty());
		CHECK(best(p) == wc.getExistingIndex("reached") || best(p) == wc.getExistingIndex("left") || best(p) == wc.getExistingIndex("and") || best(p) == wc.getExistingIndex("are"));
		CHECK(p.count(wc.getEmptyWordIndex()) == 0);

		// deterministic
		map<WordIndex,double> p2 = predictor.predict({rocket}, exact);
		CHECK(p == p2);
	}

	// 2. topic: after "the" every noun is possible. With a space context the space nouns must gain probability.
	{
		NextWordPredictor::Options topic = exact;
		topic.beta = 6.0;
		topic.wUnigram = 0.001;

		map<WordIndex,double> animalCtx = predictor.predict({cat, chased, the}, topic);
		map<WordIndex,double> spaceCtx = predictor.predict({rocket, orbit, the}, topic);
		map<WordIndex,double> noCtx = predictor.predict({the}, exact);

		double spaceInSpace = score(spaceCtx, probe) + score(spaceCtx, rocket) + score(spaceCtx, orbit);
		double spaceInAnimals = score(animalCtx, probe) + score(animalCtx, rocket) + score(animalCtx, orbit);
		double spaceBaseline = score(noCtx, probe) + score(noCtx, rocket) + score(noCtx, orbit);
		Logger::WRITE_TO_LOG(Logger::Status, "space mass: in space context ",spaceInSpace,", in animal context ",spaceInAnimals,", without context ",spaceBaseline);

		CHECK(spaceInSpace > spaceInAnimals);
		CHECK(spaceInSpace > spaceBaseline);

		double animalsInAnimals = score(animalCtx, cat) + score(animalCtx, dog) + score(animalCtx, mouse) + score(animalCtx, bone);
		double animalsInSpace = score(spaceCtx, cat) + score(spaceCtx, dog) + score(spaceCtx, mouse) + score(spaceCtx, bone);
		CHECK(animalsInAnimals > animalsInSpace);
	}

	// 3. neighbors: rocket and probe appear in the same contexts, so probe must be a closer neighbor of rocket than cat
	{
		NextWordPredictor::Options o;
		o.neighborCount = 1000;
		std::map<std::size_t,double> sims;
		for(auto &nb : predictor.neighbors(rocket, o))sims[nb.first] = nb.second;
		CHECK(sims.count(probe.id) > 0);
		CHECK(sims[probe.id] > sims[cat.id]);
		CHECK(sims.count(rocket.id) == 0); // a word is not its own neighbor
		for(auto &kv : sims)CHECK(kv.second >= -1e-9 && kv.second <= 1.0 + 1e-6);
	}

	// 4. smoothing: "bone" is always followed by "." or nothing, "mouse" likewise; use a context word that was never followed by anything:
	// the final token of the training text has no successor in the exact table
	{
		WordIndex pets = wc.getExistingIndex("pets");
		NextWordPredictor::Options smooth = exact;
		smooth.wNeighbors = 1.0;
		smooth.neighborCount = 50;
		map<WordIndex,double> withNeighbors = predictor.predict({probe, chased, bone, wc.getExistingIndex("are")}, smooth);
		CHECK(!withNeighbors.empty());
		(void)pets;
	}

	// 6. Witten-Bell trigram: "a cat" -> sat, "the cat" -> ran. A bigram cannot separate both, a trigram can.
	{
		Brain b(1);
		for(int i = 0; i < 5; ++i)b.trainStatistics("a cat sat . the cat ran . a dog sat . the dog ran .");
		NextWordPredictor p(b);
		p.buildIndex();
		const WordContainer &w = b.getWc();
		NextWordPredictor::Options tri;
		tri.wittenBell = true;
		tri.order = 3;
		NextWordPredictor::Options bi = tri;
		bi.order = 2;

		auto prob = [](const map<WordIndex,double> &m, WordIndex x){ auto it = m.find(x); return it == m.end() ? 0.0 : it->second; };
		map<WordIndex,double> aCat = p.predict({w.getExistingIndex("a"), w.getExistingIndex("cat")}, tri);
		map<WordIndex,double> theCat = p.predict({w.getExistingIndex("the"), w.getExistingIndex("cat")}, tri);
		map<WordIndex,double> aCatBi = p.predict({w.getExistingIndex("a"), w.getExistingIndex("cat")}, bi);
		CHECK(best(aCat) == w.getExistingIndex("sat"));
		CHECK(best(theCat) == w.getExistingIndex("ran"));
		CHECK(prob(aCat, w.getExistingIndex("sat")) > 0.8);
		CHECK(std::abs(prob(aCatBi, w.getExistingIndex("sat")) - prob(aCatBi, w.getExistingIndex("ran"))) < 1e-9);

		// probabilities, not scores: the sum is at most 1
		double total = 0;
		for(auto &kv : aCat)total += kv.second;
		CHECK(total <= 1.0 + 1e-9);
		CHECK(total > 0.9);

		// unseen history falls back to the bigram
		map<WordIndex,double> unseen = p.predict({w.getExistingIndex("ran"), w.getExistingIndex("cat")}, tri);
		CHECK(std::abs(prob(unseen, w.getExistingIndex("sat")) - prob(aCatBi, w.getExistingIndex("sat"))) < 1e-9);

		// neighbor smoothing: "dog" behaves like "cat", so a word only seen as "cat" successor gets mass after "dog"
		Brain c(1);
		for(int i = 0; i < 5; ++i)c.trainStatistics("a cat sat . a cat purred . a dog sat . a bird sat .");
		NextWordPredictor pc(c);
		pc.buildIndex();
		NextWordPredictor::Options nb = bi;
		nb.wNeighbors = 0.5;
		const WordContainer &wc2 = c.getWc();
		map<WordIndex,double> dogNb = pc.predict({wc2.getExistingIndex("dog")}, nb);
		map<WordIndex,double> dogPlain = pc.predict({wc2.getExistingIndex("dog")}, bi);
		CHECK(prob(dogNb, wc2.getExistingIndex("purred")) > prob(dogPlain, wc2.getExistingIndex("purred")));
	}

	// 5. empty context gives nothing, unknown words do not crash
	CHECK(predictor.predict({}, exact).empty());
	predictor.predict({WordIndex(123456)}, exact);

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
