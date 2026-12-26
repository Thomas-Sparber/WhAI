// Evaluation harness: how well do different predictors guess the next word on held-out text?
//
// Usage: ./eval_nextword [corpusDir] [maxArticles] [heldOutEvery] [maxPositions]
//
// Reproducible: fixed article order (sorted file names), deterministic hold-out of every N-th paragraph.
// Metrics per predictor: top-1, top-5, MRR, perplexity (smoothed with a unigram mixture so all predictors are comparable).

#include <brain.hpp>
#include <logger.hpp>
#include <nextwordpredictor.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <dirent.h>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using std::cout;
using std::endl;
using std::map;
using std::string;
using std::vector;

typedef std::function<map<WordIndex,double>(const vector<WordIndex>&)> Predictor;

struct Metrics
{
	Metrics() : n(0), top1(0), top5(0), mrr(0), logProbSum(0), covered(0) {}
	std::size_t n, top1, top5;
	double mrr, logProbSum;
	std::size_t covered;
};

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
		// Same filter as the crawler path in whai.cpp
		if(p.length() > 100 && p.find('.') != string::npos)result.push_back(p);
		start = end + 1;
	}
	return result;
}

int main(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Error);

	string corpusDir = argc > 1 ? args[1] : "corpus";
	std::size_t maxArticles = argc > 2 ? atoi(args[2]) : 8;
	std::size_t heldOutEvery = argc > 3 ? atoi(args[3]) : 8;
	std::size_t maxPositions = argc > 4 ? atoi(args[4]) : 1500;
	string split = argc > 5 ? args[5] : "dev"; // dev = even positions (use for tuning), test = odd positions (final numbers only)
	const std::size_t contextLength = getenv("CTXLEN") ? atoi(getenv("CTXLEN")) : 64; // words of the held-out paragraph before the target

	vector<string> files = listFiles(corpusDir);
	if(files.empty())
	{
		cout<<"No corpus found in "<<corpusDir<<". Run ./tools_fetch_corpus.sh"<<endl;
		return 1;
	}
	if(files.size() > maxArticles)files.resize(maxArticles);

	Brain brain(5);
	// CLEAN_INDEX=1: original dreaming with the candidate index fix (--clean-candidate-index)
	if(getenv("CLEAN_INDEX"))
	{
		Brain::DreamOptions options;
		options.pass.cleanCandidateIndex = true;
		brain.setDreamOptions(options);
	}
	vector<vector<string>> testParagraphs;
	std::size_t trainWords = 0;

	string dirTag = corpusDir; for(char &ch : dirTag)if(ch == 0x2f)ch = 0x5f;
	string cacheFile = string("cache/eval_brain") + (getenv("NODREAM") ? "_stats_" : "_") + (getenv("CLEAN_INDEX") ? "cleanindex_" : "") + dirTag + "_" + std::to_string(files.size()) + "_" + std::to_string(heldOutEvery) + ".brain";
	bool loaded = false;
	{
		std::ifstream cached(cacheFile, std::ios::binary);
		if(cached)loaded = brain.load(cached);
	}

	auto t0 = std::chrono::steady_clock::now();
	std::size_t paragraphCounter = 0;
	for(const string &file : files)
	{
		std::ifstream in(file);
		string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		for(const string &p : splitParagraphs(text))
		{
			if(paragraphCounter++ % heldOutEvery == 0)
			{
				testParagraphs.push_back(tokenizeText(p));
			}
			else
			{
				trainWords += tokenizeText(p).size();
				if(!loaded){if(getenv("NODREAM"))brain.trainStatistics(p); else brain.train(p, file);}
			}
		}
	}
	if(!loaded)
	{
		std::ofstream out(cacheFile, std::ios::binary);
		brain.save(out);
	}
	double trainSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	cout<<(loaded ? "Loaded cached brain, " : "Trained ")<<files.size()<<" articles, "<<trainWords<<" words in "<<std::fixed<<std::setprecision(1)<<trainSec<<"s; "
		<<testParagraphs.size()<<" held-out paragraphs"<<endl;

	NextWordPredictor predictor(brain);
	predictor.buildIndex();

	const double vocab = static_cast<double>(brain.getWc().getWords().size());
	auto unigramProb = [&](WordIndex w)
	{
		return (brain.getWordFrequency(w) + 1.0) / (brain.getTotalWordFrequency() + vocab);
	};

	if(const char *probe = getenv("PROBE"))
	{
		// Diagnostic: nearest neighbors of words in the vector space, per brain level and combined
		std::stringstream ss(probe);
		string word;
		while(std::getline(ss, word, ','))
		{
			WordIndex w = brain.getWc().getExistingIndex(word);
			for(int lv = -1; lv < static_cast<int>(brain.getBrainLevels().size()); ++lv)
			{
				NextWordPredictor::Options o;
				o.neighborCount = 8;
				if(lv >= 0){o.levelWeights.assign(brain.getBrainLevels().size(), 0.0); o.levelWeights[lv] = 1.0;}
				cout<<word<<(lv < 0 ? " [all levels]: " : " [level " + std::to_string(lv + 1) + ", " + std::to_string(brain.getBrainLevels()[lv].getAllClusters().size()) + " clusters]: ");
				for(auto &nb : predictor.neighbors(w, o))cout<<brain.getWc()[WordIndex(nb.first)]<<"("<<std::setprecision(2)<<nb.second<<") ";
				cout<<endl;
			}
		}
		cout<<endl;
	}

	// Candidate positions
	struct Position { vector<WordIndex> context; WordIndex target; };
	vector<Position> positions;
	for(const vector<string> &tokens : testParagraphs)
	{
		vector<WordIndex> idx;
		for(const string &tok : tokens)idx.push_back(brain.getWc().getExistingIndex(tok));
		for(std::size_t i = 1; i < idx.size(); ++i)
		{
			if(idx[i] == brain.getWc().getEmptyWordIndex())continue; // unseen word, cannot be predicted by anyone
			Position pos;
			std::size_t from = i > contextLength ? i - contextLength : 0;
			pos.context.assign(idx.begin() + from, idx.begin() + i);
			pos.target = idx[i];
			positions.push_back(pos);
		}
	}
	{
		vector<Position> part;
		for(std::size_t i = 0; i < positions.size(); ++i)if((i % 2 == 0) == (split == "dev"))part.push_back(positions[i]);
		positions.swap(part);
	}
	if(positions.size() > maxPositions)
	{
		vector<Position> sampled;
		double step = static_cast<double>(positions.size()) / maxPositions;
		for(std::size_t i = 0; i < maxPositions; ++i)sampled.push_back(positions[static_cast<std::size_t>(i * step)]);
		positions.swap(sampled);
	}
	cout<<"Evaluating on "<<positions.size()<<" held-out positions ("<<split<<" split)"<<endl<<endl;

	vector<std::pair<string, Predictor>> predictors;

	predictors.push_back({"unigram (reference)", [&](const vector<WordIndex>&)
	{
		map<WordIndex,double> r;
		for(std::size_t i = 1; i < brain.getWc().getWords().size(); ++i)r[WordIndex(i)] = brain.getWordFrequency(WordIndex(i)) + 1;
		return r;
	}});

	if(!getenv("NODREAM"))predictors.push_back({"cluster-bigram (current WhAI)", [&](const vector<WordIndex> &ctx)
	{
		std::vector<std::vector<WordVectorComponent>> activations(brain.getBrainLevels().size());
		map<WordIndex,double> votes;
		for(WordIndex w : ctx)votes = brain.getNextVotes(w, activations);
		return votes;
	}});

	vector<NextWordPredictor::Options> presets = getenv("PRESETS") ? NextWordPredictor::parse(getenv("PRESETS")) : NextWordPredictor::presets();
	for(const NextWordPredictor::Options &opt : presets)
	{
		if(getenv("NODREAM") && (opt.source == NextWordPredictor::Clusters || opt.wClusters > 0))continue;
		predictors.push_back({"vector: " + opt.name, [&predictor, opt](const vector<WordIndex> &ctx)
		{
			return predictor.predict(ctx, opt);
		}});
	}

	cout<<std::left<<std::setw(48)<<"predictor"<<std::right<<std::setw(8)<<"top1"<<std::setw(8)<<"top5"
		<<std::setw(8)<<"MRR"<<std::setw(10)<<"perplex"<<std::setw(7)<<"mix"<<std::setw(9)<<"covered"<<std::setw(8)<<"sec"<<endl;

	for(auto &entry : predictors)
	{
		Metrics m;
		vector<std::pair<double,double>> probs; // (model probability, unigram probability) per position
		auto start = std::chrono::steady_clock::now();
		for(const Position &pos : positions)
		{
			map<WordIndex,double> scores = entry.second(pos.context);
			double total = 0;
			for(auto &kv : scores)total += kv.second;

			double targetScore = 0;
			auto it = scores.find(pos.target);
			if(it != scores.end())targetScore = it->second;

			std::size_t rank = 1;
			if(targetScore <= 0)rank = scores.size() + 1;
			else for(auto &kv : scores)if(kv.second > targetScore)++rank;

			m.n++;
			if(targetScore > 0)m.covered++;
			if(targetScore > 0 && rank == 1)m.top1++;
			if(targetScore > 0 && rank <= 5)m.top5++;
			if(targetScore > 0)m.mrr += 1.0 / rank;
			probs.push_back({total > 0 ? targetScore / total : 0.0, unigramProb(pos.target)});
		}
		double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

		// Perplexity of mu * model + (1-mu) * unigram, with mu calibrated per predictor so models are compared at their best
		double bestPerplexity = 1e18, bestMu = 0;
		for(double mu = 0.0; mu <= 0.951; mu += 0.05)
		{
			double sum = 0;
			for(auto &pr : probs)sum += std::log(mu * pr.first + (1.0 - mu) * pr.second);
			double perplexity = std::exp(-sum / probs.size());
			if(perplexity < bestPerplexity){bestPerplexity = perplexity; bestMu = mu;}
		}

		cout<<std::left<<std::setw(48)<<entry.first<<std::right<<std::fixed<<std::setprecision(3)
			<<std::setw(8)<<(double)m.top1/m.n<<std::setw(8)<<(double)m.top5/m.n<<std::setw(8)<<m.mrr/m.n
			<<std::setprecision(1)<<std::setw(10)<<bestPerplexity<<std::setprecision(2)<<std::setw(7)<<bestMu
			<<std::setprecision(3)<<std::setw(9)<<(double)m.covered/m.n<<std::setprecision(1)<<std::setw(8)<<sec<<endl;
	}

	return 0;
}
