// Evaluates generated text (not only single next word predictions).
//
// Usage: [PRESETS="name:key=value,...;..."] ./eval_generation [corpusDir] [maxArticles] [prompts] [length]
//
// Prompts are the first words of held-out paragraphs (every 8th paragraph is held out, as in eval_nextword).
// Metrics per configuration (averaged over prompts and 3 random seeds):
//  - on-topic:   share of generated content words (alphabetic, >3 chars) that occur in the article of the prompt
//  - trigrams:   share of generated word trigrams that were seen in training (local grammaticality proxy)
//  - copy:       mean length of the longest generated span that also occurs as a whole in the training data (plagiarism)
//  - distinct2:  distinct bigrams / all bigrams in the generated text (repetitiveness)
//  - sentEnd:    share of outputs that contain a sentence end

#include <generator.hpp>

#include <chrono>
#include <dirent.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <unordered_set>

using std::cout;
using std::endl;
using std::string;
using std::vector;

static vector<string> listFiles(const string &dir)
{
	vector<string> files;
	DIR *d = opendir(dir.c_str());
	if(!d)return files;
	while(dirent *e = readdir(d))
	{
		string n = e->d_name;
		if(n.size() > 4 && n.substr(n.size() - 4) == ".txt")files.push_back(dir + "/" + n);
	}
	closedir(d);
	std::sort(files.begin(), files.end());
	return files;
}

static vector<string> splitParagraphs(const string &text)
{
	vector<string> result;
	std::size_t start = 0;
	while(start < text.size())
	{
		std::size_t end = text.find('\n', start);
		if(end == string::npos)end = text.size();
		string p = text.substr(start, end - start);
		if(p.length() > 100 && p.find('.') != string::npos)result.push_back(p);
		start = end + 1;
	}
	return result;
}

static bool isContentWord(const string &s)
{
	return s.size() > 3 && std::isalpha(static_cast<unsigned char>(s[0]));
}

int main(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Error);

	string corpusDir = argc > 1 ? args[1] : "corpus";
	std::size_t maxArticles = argc > 2 ? atoi(args[2]) : 59;
	std::size_t numPrompts = argc > 3 ? atoi(args[3]) : 60;
	std::size_t length = argc > 4 ? atoi(args[4]) : 30;
	const std::size_t promptWords = 6;

	vector<string> files = listFiles(corpusDir);
	if(files.size() > maxArticles)files.resize(maxArticles);
	if(files.empty())
	{
		cout<<"No corpus in "<<corpusDir<<endl;
		return 1;
	}

	Brain brain(getenv("LEGACY") ? 5 : 1);
	struct Prompt { string text; std::size_t article; };
	vector<Prompt> prompts;
	vector<std::unordered_set<string>> articleWords(files.size());

	std::size_t counter = 0;
	for(std::size_t f = 0; f < files.size(); ++f)
	{
		std::ifstream in(files[f]);
		string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		for(const string &p : splitParagraphs(text))
		{
			vector<string> tokens = tokenizeText(p);
			if(counter++ % 8 == 0)
			{
				if(tokens.size() > promptWords)
				{
					string prompt;
					for(std::size_t i = 0; i < promptWords; ++i)prompt += (i ? " " : "") + tokens[i];
					prompts.push_back({prompt, f});
				}
			}
			else
			{
				if(getenv("LEGACY"))brain.train(p, files[f]);
				else brain.trainStatistics(p, files[f]);
				for(const string &t : tokens)articleWords[f].insert(t);
			}
		}
	}

	// evenly spread prompts over all articles
	if(prompts.size() > numPrompts)
	{
		vector<Prompt> sampled;
		double step = static_cast<double>(prompts.size()) / numPrompts;
		for(std::size_t i = 0; i < numPrompts; ++i)sampled.push_back(prompts[static_cast<std::size_t>(i * step)]);
		prompts.swap(sampled);
	}

	Generator generator(brain);
	const WordContainer &wc = brain.getWc();
	const auto &trigrams = brain.getWordTrigrams();

	vector<std::pair<string, Generator::Options>> configs;
	if(const char *spec = getenv("PRESETS"))
	{
		for(const NextWordPredictor::Options &p : NextWordPredictor::parse(spec))
		{
			Generator::Options g;
			g.prediction = p;
			if(getenv("NOANCHOR"))g.anchorPrompt = false;
			configs.push_back({p.name, g});
		}
	}
	else if(getenv("LEGACY"))
	{
		Generator::Options bigram;
		bigram.prediction = NextWordPredictor::Options();
		configs.push_back({"bigram, no topic", bigram});
		configs.push_back({"new default (trigram WB + docs topic)", Generator::Options()});
	}
	else
	{
		Generator::Options bigram;
		bigram.prediction = NextWordPredictor::Options();
		configs.push_back({"bigram, no topic", bigram});

		Generator::Options topicNoAnchor;
		topicNoAnchor.anchorPrompt = false;
		configs.push_back({"bigram + docs topic, no anchor", topicNoAnchor});

		Generator::Options topic;
		configs.push_back({"bigram + docs topic (default)", topic});

		Generator::Options wb3;
		wb3.prediction.wittenBell = true;
		wb3.prediction.order = 3;
		wb3.prediction.topicMode = NextWordPredictor::Cosine;
		wb3.prediction.beta = 0;
		configs.push_back({"trigram WB, no topic", wb3});

		Generator::Options wb3topic = wb3;
		wb3topic.prediction.topicMode = NextWordPredictor::Documents;
		wb3topic.prediction.beta = 0.5;
		configs.push_back({"trigram WB + docs topic", wb3topic});
	}

	if(getenv("LEGACY"))configs.insert(configs.begin(), {"LEGACY: current WhAI generate()", Generator::Options()});

	if(const char *t = getenv("TEMPERATURE"))for(auto &c : configs)c.second.temperature = atof(t);

	cout<<"Corpus: "<<files.size()<<" articles, "<<brain.getDocuments().size()<<" training paragraphs, "<<prompts.size()<<" prompts, "<<length<<" tokens each"<<endl<<endl;
	cout<<std::left<<std::setw(40)<<"config"<<std::right<<std::setw(10)<<"on-topic"<<std::setw(10)<<"trigrams"<<std::setw(8)<<"copy"<<std::setw(11)<<"distinct2"<<std::setw(9)<<"sentEnd"<<std::setw(8)<<"sec"<<endl;

	string example;
	for(auto &config : configs)
	{
		double onTopic = 0, onTopicN = 0, trigramHits = 0, trigramN = 0, copySum = 0, distinct = 0, distinctN = 0, sentEnds = 0, runs = 0;
		auto start = std::chrono::steady_clock::now();
		for(const Prompt &prompt : prompts)
		{
			for(std::uint32_t seed = 1; seed <= 3; ++seed)
			{
				Generator::Options opt = config.second;
				opt.length = length;
				opt.randomSeed = seed;
				opt.explain = false;
				Generator::Result r;
				if(config.first.rfind("LEGACY", 0) == 0)
				{
					// The old generator only accepts one seed word: use the last known prompt word, keep the prompt for metrics
					vector<WordIndex> promptWords;
					for(const string &t : tokenizeText(prompt.text))
					{
						WordIndex w = wc.getExistingIndex(t);
						if(w != wc.getEmptyWordIndex())promptWords.push_back(w);
					}
					if(promptWords.empty())continue;
					srand(seed);
					string out = brain.generate(wc[promptWords.back()], length);
					r.prompt = promptWords;
					vector<string> tokens = tokenizeText(out);
					for(std::size_t i = 1; i < tokens.size(); ++i)
					{
						Generator::Step s;
						s.word = wc.getExistingIndex(tokens[i]);
						r.steps.push_back(s);
					}
					r.text = prompt.text + " | " + out;
				}
				else r = generator.generate(prompt.text, opt);
				runs += 1;

				vector<WordIndex> all = r.prompt;
				for(const Generator::Step &s : r.steps)all.push_back(s.word);
				const std::size_t first = r.prompt.size();

				bool hasEnd = false;
				std::set<std::pair<std::size_t,std::size_t>> bigramsSeen;
				for(std::size_t i = first; i < all.size(); ++i)
				{
					const string &w = wc[all[i]];
					if(w == "." || w == "!" || w == "?")hasEnd = true;
					if(isContentWord(w))
					{
						onTopicN += 1;
						if(articleWords[prompt.article].count(w))onTopic += 1;
					}
					if(i >= 2)
					{
						trigramN += 1;
						auto it = trigrams.find(Brain::pairKey(all[i-2].id, all[i-1].id));
						if(it != trigrams.end() && it->second.count(all[i].id))trigramHits += 1;
					}
					if(i >= first + 1)
					{
						distinctN += 1;
						bigramsSeen.insert({all[i-1].id, all[i].id});
					}
				}
				distinct += bigramsSeen.size();
				if(hasEnd)sentEnds += 1;

				// longest copied span: extend while every trigram of the span exists (approximation of an exact substring search)
				std::size_t longest = 0, current = 2;
				for(std::size_t i = std::max<std::size_t>(first, 2); i < all.size(); ++i)
				{
					auto it = trigrams.find(Brain::pairKey(all[i-2].id, all[i-1].id));
					if(it != trigrams.end() && it->second.count(all[i].id))++current;
					else current = 2;
					longest = std::max(longest, current);
				}
				copySum += longest;

				if(seed == 1 && &prompt == &prompts[prompts.size() / 3])example += "  [" + config.first + "] " + r.text + "\n";
			}
		}
		double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		cout<<std::left<<std::setw(40)<<config.first<<std::right<<std::fixed<<std::setprecision(3)
			<<std::setw(10)<<onTopic / std::max(1.0, onTopicN)
			<<std::setw(10)<<trigramHits / std::max(1.0, trigramN)
			<<std::setprecision(1)<<std::setw(8)<<copySum / runs
			<<std::setprecision(3)<<std::setw(11)<<distinct / std::max(1.0, distinctN)
			<<std::setw(9)<<sentEnds / runs
			<<std::setprecision(1)<<std::setw(8)<<sec<<endl;
	}

	cout<<endl<<"Example (same prompt for all configs, seed 1):"<<endl<<example;
	return 0;
}
