// Hypotheses for the generator:
//  1. the same random seed gives the same text, a different seed (usually) a different text
//  2. greedy generation (temperature 0) follows the most frequent path
//  3. the prompt topic steers the output: a space prompt yields more space words than an ocean prompt
//  4. stopAtSentenceEnd stops after a sentence end, length is respected
//  5. unknown prompts give an empty result instead of crashing
//  6. every step carries an explanation
#include <generator.hpp>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

using std::string;
using std::vector;

static std::uint32_t lcg = 777;
static std::size_t rnd(std::size_t n)
{
	lcg = lcg * 1664525u + 1013904223u;
	return (lcg >> 8) % n;
}

static const vector<vector<string>> nouns =
{
	{"rocket", "probe", "orbit", "planet", "moon", "comet", "galaxy", "telescope"},
	{"whale", "shark", "reef", "harbor", "wave", "island", "ship", "sailor"},
};

static int topicOf(const string &w)
{
	for(std::size_t t = 0; t < nouns.size(); ++t)for(const string &n : nouns[t])if(n == w)return static_cast<int>(t);
	return -1;
}

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);

	Brain brain(2);
	for(int i = 0; i < 200; ++i)
	{
		std::size_t t = i % 2;
		string text;
		for(int s = 0; s < 6; ++s)
		{
			const vector<string> &n = nouns[t];
			text += "the " + n[rnd(8)] + " reached the " + n[rnd(8)] + " near a " + n[rnd(8)] + " . ";
		}
		brain.trainStatistics(text, t == 0 ? "space.txt" : "ocean.txt");
	}

	Generator generator(brain);
	Generator::Options opt;
	opt.length = 40;

	// 1. reproducibility
	{
		Generator::Result a = generator.generate("the rocket", opt);
		Generator::Result b = generator.generate("the rocket", opt);
		CHECK(!a.steps.empty());
		CHECK(a.text == b.text);
		bool anyDifferent = false;
		for(std::uint32_t seed = 2; seed < 6; ++seed)
		{
			Generator::Options o = opt;
			o.randomSeed = seed;
			if(generator.generate("the rocket", o).text != a.text)anyDifferent = true;
		}
		CHECK(anyDifferent);
		Logger::WRITE_TO_LOG(Logger::Status, "sample: ", a.text);
	}

	// 2. greedy: after "reached" always comes "the"
	{
		Generator::Options greedy = opt;
		greedy.temperature = 0;
		greedy.length = 1;
		Generator::Result r = generator.generate("the comet reached", greedy);
		CHECK(r.steps.size() == 1);
		CHECK(brain.getWc()[r.steps[0].word] == "the");
		CHECK(r.text == "the comet reached the");
	}

	// 3. topic steering over many seeds
	{
		std::size_t spaceInSpace = 0, spaceInOcean = 0, nounsSpace = 0, nounsOcean = 0;
		for(std::uint32_t seed = 1; seed <= 20; ++seed)
		{
			Generator::Options o = opt;
			o.randomSeed = seed;
			for(const Generator::Step &s : generator.generate("the rocket reached the orbit", o).steps)
			{
				int t = topicOf(brain.getWc()[s.word]);
				if(t >= 0){++nounsSpace; if(t == 0)++spaceInSpace;}
			}
			for(const Generator::Step &s : generator.generate("the whale reached the reef", o).steps)
			{
				int t = topicOf(brain.getWc()[s.word]);
				if(t >= 0){++nounsOcean; if(t == 0)++spaceInOcean;}
			}
		}
		double a = static_cast<double>(spaceInSpace) / nounsSpace;
		double b = static_cast<double>(spaceInOcean) / nounsOcean;
		Logger::WRITE_TO_LOG(Logger::Status, "share of space nouns: space prompt ",a,", ocean prompt ",b);
		CHECK(a > 0.75);
		CHECK(b < 0.25);

		// a stronger topic weight steers more
		std::size_t strongSpace = 0, strongNouns = 0;
		for(std::uint32_t seed = 1; seed <= 20; ++seed)
		{
			Generator::Options o = opt;
			o.randomSeed = seed;
			o.prediction.beta = 1.0;
			for(const Generator::Step &s : generator.generate("the rocket reached the orbit", o).steps)
			{
				int t = topicOf(brain.getWc()[s.word]);
				if(t >= 0){++strongNouns; if(t == 0)++strongSpace;}
			}
		}
		double strong = static_cast<double>(strongSpace) / strongNouns;
		Logger::WRITE_TO_LOG(Logger::Status, "share of space nouns, space prompt, beta 1: ",strong);
		CHECK(strong > a);

		// without topic steering the prompt has much less influence
		Generator::Options noTopic = opt;
		noTopic.prediction.beta = 0;
		std::size_t s0 = 0, n0 = 0;
		for(std::uint32_t seed = 1; seed <= 20; ++seed)
		{
			noTopic.randomSeed = seed;
			for(const Generator::Step &s : generator.generate("the whale reached the reef", noTopic).steps)
			{
				int t = topicOf(brain.getWc()[s.word]);
				if(t >= 0){++n0; if(t == 0)++s0;}
			}
		}
		double c = static_cast<double>(s0) / n0;
		Logger::WRITE_TO_LOG(Logger::Status, "share of space nouns, ocean prompt, no topic: ",c);
		CHECK(c > b + 0.2);
	}

	// 4. stopping
	{
		Generator::Options o = opt;
		o.stopAtSentenceEnd = true;
		Generator::Result r = generator.generate("the rocket", o);
		CHECK(!r.steps.empty());
		CHECK(brain.getWc()[r.steps.back().word] == ".");
		for(std::size_t i = 0; i + 1 < r.steps.size(); ++i)CHECK(brain.getWc()[r.steps[i].word] != "." || i < 2);

		o.stopAtSentenceEnd = false;
		o.length = 7;
		CHECK(generator.generate("the rocket", o).steps.size() == 7);
	}

	// 5. unknown prompt
	CHECK(generator.generate("zzzunknown", opt).steps.empty());
	CHECK(generator.generate("", opt).steps.empty());

	// 6. explanation
	{
		Generator::Result r = generator.generate("the rocket reached the", opt);
		for(const Generator::Step &s : r.steps)
		{
			CHECK(s.probability > 0 && s.probability <= 1.0 + 1e-9);
			CHECK(s.bigramShare >= 0 && s.bigramShare <= 1.0 + 1e-9);
			CHECK(s.topicBoost > 0);
		}
		string explanation = generator.explainResult(r);
		CHECK(explanation.find("via") != string::npos);
		CHECK(explanation.find("[source: space.txt]") != string::npos);
		CHECK(explanation.find("[source: ocean.txt]") == string::npos);
	}

	// detokenizer
	{
		const WordContainer &wc = brain.getWc();
		CHECK(Generator::detokenize({wc.getExistingIndex("the"), wc.getExistingIndex("rocket"), wc.getExistingIndex(".")}, wc) == "the rocket.");
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
