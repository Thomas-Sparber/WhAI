#pragma once

#include <nextwordpredictor.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>
#include <string>
#include <vector>

// Text generation on top of NextWordPredictor.
//
// - The whole prompt (all known words) becomes the context, so the topic of the prompt steers the output.
// - Sampling: temperature, top-k and nucleus (top-p) on the predicted distribution.
// - Repetition penalty for recently used content words.
// - Deterministic for a given random seed.
// - Every generated word carries an explanation (bigram share, topic boost, the context word that boosted it most).
class Generator
{

public:
	struct Options
	{
		Options() :
			prediction(),
			temperature(0.8),
			topK(40),
			topP(0.95),
			repetitionPenalty(0.3),
			repetitionWindow(12),
			length(30),
			stopAtSentenceEnd(false),
			explain(true),
			anchorPrompt(true),
			randomSeed(1)
		{
			// Defaults chosen with eval_generation / eval_nextword on 59 Wikipedia articles (see docs/vector-generation.md)
			prediction.wittenBell = true;
			prediction.order = 3;
			prediction.trigramWeight = 0.5;
			prediction.topicMode = NextWordPredictor::Documents;
			prediction.beta = 0.5;
			prediction.topic.topDocuments = 50;
			prediction.topic.contextWords = 10;
			prediction.topic.anchorWeight = 10.0;
		}

		NextWordPredictor::Options prediction;
		double temperature;        // <1 sharper, >1 flatter, 0 = greedy
		std::size_t topK;          // only the k best words are sampled (0 = all)
		double topP;               // only the smallest set of words with this cumulative probability is sampled
		double repetitionPenalty;  // multiplier for content words that occur in the repetition window
		std::size_t repetitionWindow;
		std::size_t length;        // maximum number of generated tokens
		bool stopAtSentenceEnd;    // stop after ".", "!" or "?" (at least 3 tokens are generated)
		bool explain;              // fill the explanation fields of every step (costs 3 extra predictions per token)
		bool anchorPrompt;         // the prompt words always take part in topic retrieval (see TopicModel::Options::anchorWords)
		std::uint32_t randomSeed;
	};

	struct Step
	{
		WordIndex word;
		double probability;     // probability of the chosen word after sampling filters
		double bigramShare;     // part of the score that came from the exact n-gram statistics (as opposed to the unigram prior)
		double topicBoost;      // factor by which the context changed the score
		WordIndex strongestContextWord; // context word with the highest PMI to the chosen word (empty if none)
		SourceIndex source;             // source of the retrieved document that contributed most to the chosen word
	};

	struct Result
	{
		std::vector<WordIndex> prompt;
		std::vector<Step> steps;
		std::string text;
	};

	explicit Generator(const Brain &brain) :
		brain(brain),
		predictor(brain)
	{
		predictor.buildIndex();
	}

	const NextWordPredictor& getPredictor() const
	{
		return predictor;
	}

	Result generate(const std::string &prompt, const Options &opt) const
	{
		Result result;
		const WordContainer &wc = brain.getWc();

		for(const std::string &token : tokenizeText(prompt))
		{
			WordIndex w = wc.getExistingIndex(token);
			if(w != wc.getEmptyWordIndex())result.prompt.push_back(w);
		}
		if(result.prompt.empty())return result;

		std::mt19937 rng(opt.randomSeed);
		std::vector<WordIndex> context = result.prompt;
		Options local = opt;
		if(opt.anchorPrompt)local.prediction.topic.anchorWords = result.prompt.size();

		for(std::size_t i = 0; i < opt.length; ++i)
		{
			std::map<WordIndex,double> scores = predictor.predict(context, local.prediction);
			if(scores.empty())break;

			applyRepetitionPenalty(scores, context, opt);

			std::vector<std::pair<WordIndex,double>> candidates = filter(scores, opt);
			if(candidates.empty())break;

			std::size_t chosen = 0;
			if(opt.temperature > 0)
			{
				std::vector<double> weights;
				for(auto &c : candidates)weights.push_back(c.second);
				std::discrete_distribution<std::size_t> dist(weights.begin(), weights.end());
				chosen = dist(rng);
			}

			double total = 0;
			for(auto &c : candidates)total += c.second;

			Step step;
			step.word = candidates[chosen].first;
			step.probability = total > 0 ? candidates[chosen].second / total : 0.0;
			step.bigramShare = 0;
			step.topicBoost = 1;
			step.strongestContextWord = brain.getWc().getEmptyWordIndex();
			step.source = brain.getSc().getEmptySourceIndex();
			if(opt.explain)explain(step, context, local);
			result.steps.push_back(step);
			context.push_back(step.word);

			if(opt.stopAtSentenceEnd && i >= 2 && isSentenceEnd(wc[step.word]))break;
		}

		result.text = detokenize(context);
		return result;
	}

	std::string explainResult(const Result &r) const
	{
		const WordContainer &wc = brain.getWc();
		std::stringstream ss;
		ss.setf(std::ios::fixed);
		ss.precision(2);
		for(const Step &s : r.steps)
		{
			ss<<"  "<<wc[s.word]<<"  p="<<s.probability<<" ngram="<<s.bigramShare<<" topic x"<<s.topicBoost;
			if(s.strongestContextWord != wc.getEmptyWordIndex())ss<<" (via \""<<wc[s.strongestContextWord]<<"\")";
			if(s.source != brain.getSc().getEmptySourceIndex())ss<<" [source: "<<brain.getSc()[s.source]<<"]";
			ss<<"\n";
		}
		return ss.str();
	}

	static std::string detokenize(const std::vector<WordIndex> &words, const WordContainer &wc)
	{
		std::string out;
		for(WordIndex w : words)
		{
			const std::string &s = wc[w];
			bool attach = s.size() == 1 && std::string(".,;:!?)%").find(s[0]) != std::string::npos;
			if(!out.empty() && !attach && out.back() != '(')out += " ";
			out += s;
		}
		return out;
	}

private:
	std::string detokenize(const std::vector<WordIndex> &words) const
	{
		return detokenize(words, brain.getWc());
	}

	static bool isSentenceEnd(const std::string &s)
	{
		return s == "." || s == "!" || s == "?";
	}

	static bool isContentWord(const std::string &s)
	{
		return s.size() > 3 && std::isalpha(static_cast<unsigned char>(s[0]));
	}

	void applyRepetitionPenalty(std::map<WordIndex,double> &scores, const std::vector<WordIndex> &context, const Options &opt) const
	{
		std::size_t from = context.size() > opt.repetitionWindow ? context.size() - opt.repetitionWindow : 0;
		for(std::size_t i = from; i < context.size(); ++i)
		{
			if(!isContentWord(brain.getWc()[context[i]]))continue;
			auto it = scores.find(context[i]);
			if(it != scores.end())it->second *= opt.repetitionPenalty;
		}
	}

	std::vector<std::pair<WordIndex,double>> filter(const std::map<WordIndex,double> &scores, const Options &opt) const
	{
		std::vector<std::pair<WordIndex,double>> ranked(scores.begin(), scores.end());
		std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b)
		{
			return a.second > b.second || (a.second == b.second && a.first < b.first);
		});

		if(opt.temperature <= 0)
		{
			ranked.resize(1);
			return ranked;
		}

		if(opt.topK > 0 && ranked.size() > opt.topK)ranked.resize(opt.topK);

		// temperature on probabilities: p^(1/T)
		double total = 0;
		for(auto &r : ranked)
		{
			r.second = std::pow(r.second, 1.0 / opt.temperature);
			total += r.second;
		}

		if(opt.topP < 1.0 && total > 0)
		{
			double cumulative = 0;
			std::size_t keep = 0;
			while(keep < ranked.size())
			{
				cumulative += ranked[keep].second / total;
				++keep;
				if(cumulative >= opt.topP)break;
			}
			ranked.resize(keep);
		}

		return ranked;
	}

	void explain(Step &step, const std::vector<WordIndex> &context, const Options &opt) const
	{
		NextWordPredictor::Options noTopic = opt.prediction;
		noTopic.beta = 0;
		std::map<WordIndex,double> base = predictor.predict(context, noTopic);
		NextWordPredictor::Options onlyExact = noTopic;
		onlyExact.wNeighbors = 0;
		onlyExact.wClusters = 0;
		onlyExact.wUnigram = 0;
		std::map<WordIndex,double> exact = predictor.predict(context, onlyExact);
		std::map<WordIndex,double> full = predictor.predict(context, opt.prediction);

		double b = base.count(step.word) ? base[step.word] : 0.0;
		double e = exact.count(step.word) ? exact[step.word] : 0.0;
		double f = full.count(step.word) ? full[step.word] : 0.0;
		step.bigramShare = b > 0 ? std::min(1.0, e / b) : 0.0;
		step.topicBoost = b > 0 ? f / b : 1.0;

		step.source = brain.getSc().getEmptySourceIndex();
		{
			double bestContribution = 0;
			const TopicModel &tm = predictor.getTopicModel();
			for(const TopicModel::RetrievedDocument &d : tm.retrieve(context, opt.prediction.topic))
			{
				double contribution = d.weight * tm.count(d.document, step.word) / std::max<double>(1.0, brain.getDocuments()[d.document].length);
				if(contribution > bestContribution){bestContribution = contribution; step.source = brain.getDocuments()[d.document].source;}
			}
		}

		step.strongestContextWord = brain.getWc().getEmptyWordIndex();
		double best = 0;
		std::size_t used = std::min(context.size(), opt.prediction.contextWords);
		for(std::size_t i = 0; i < used; ++i)
		{
			WordIndex c = context[context.size() - 1 - i];
			double pmi = predictor.getSpace().pmi(c, step.word);
			if(pmi > best){best = pmi; step.strongestContextWord = c;}
		}
	}

	const Brain &brain;
	NextWordPredictor predictor;

}; //end class Generator
