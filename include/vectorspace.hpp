#pragma once

#include <brain.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

// A word vector space built directly from the exact co-occurrence counts of the brain.
//
// Dimension = context word, value = positive pointwise mutual information (PPMI) of word and context word.
// Every dimension is a real word, so every similarity can be explained ("rocket ~ probe because both
// co-occur with orbit, launch, ..."). Vectors are L2 normalized; an inverted index (context word -> words)
// makes nearest neighbor and context queries sparse and fast.
class VectorSpace
{

public:
	struct Options
	{
		Options() :
			contextSmoothing(0.75),
			minCount(0.5f),
			minWordFrequency(1),
			dimensionIdfPower(2.0)
		{}

		double contextSmoothing;     // exponent that dampens the influence of very frequent context words
		float minCount;              // co-occurrence weights below this are ignored (noise)
		std::size_t minWordFrequency; // words that were seen less often get no vector
		double dimensionIdfPower;    // dimensions (context words) that co-occur with many words say little about topic: weight = idf^power
	};

	struct Entry
	{
		std::uint32_t dimension;
		float value;
	};

	VectorSpace() :
		vectors(),
		pmiRows(),
		inverted()
	{}

	void build(const Brain &brain, const Options &opt = Options())
	{
		const auto &cooc = brain.getCooccurrences();
		const std::size_t vocabulary = brain.getWc().getWords().size();

		vectors.assign(vocabulary, {});
		inverted.assign(vocabulary, {});
		pmiRows.assign(vocabulary, {});

		std::vector<double> rowSum(vocabulary, 0.0);
		double total = 0;
		for(const auto &[word, contexts] : cooc)
		{
			if(word >= vocabulary)continue;
			for(const auto &kv : contexts)rowSum[word] += kv.second;
			total += rowSum[word];
		}
		if(total <= 0)return;

		double smoothedTotal = 0;
		for(double r : rowSum)smoothedTotal += std::pow(r, opt.contextSmoothing);

		// pass 1: PPMI values and document frequency of the dimensions
		std::vector<double> dimensionFrequency(vocabulary, 0.0);
		double wordsWithVector = 0;

		for(const auto &[word, contexts] : cooc)
		{
			if(word >= vocabulary || brain.getWordFrequency(WordIndex(word)) < opt.minWordFrequency)continue;

			std::vector<Entry> &vec = vectors[word];
			double pw = rowSum[word] / total;

			for(const auto &[ctx, weight] : contexts)
			{
				if(ctx >= vocabulary || weight < opt.minCount)continue;
				double pc = std::pow(rowSum[ctx], opt.contextSmoothing) / smoothedTotal;
				double pmi = std::log((weight / total) / (pw * pc));
				if(pmi > 0)
				{
					vec.push_back({static_cast<std::uint32_t>(ctx), static_cast<float>(pmi)});
					dimensionFrequency[ctx] += 1.0;
				}
			}

			if(!vec.empty())wordsWithVector += 1.0;
			std::sort(vec.begin(), vec.end(), [](const Entry &a, const Entry &b){ return a.dimension < b.dimension; });
			pmiRows[word] = vec; // raw PPMI values, before idf weighting and normalization
		}

		// pass 2: idf weighting, normalization, inverted index
		for(std::size_t word = 0; word < vocabulary; ++word)
		{
			std::vector<Entry> &vec = vectors[word];
			if(vec.empty())continue;

			double norm = 0;
			for(Entry &e : vec)
			{
				double idf = std::log((wordsWithVector + 1.0) / (dimensionFrequency[e.dimension] + 1.0));
				e.value = static_cast<float>(e.value * std::pow(std::max(idf, 0.0), opt.dimensionIdfPower));
				norm += static_cast<double>(e.value) * e.value;
			}
			norm = std::sqrt(norm);
			if(norm <= 0){vec.clear(); continue;}
			for(Entry &e : vec)
			{
				e.value = static_cast<float>(e.value / norm);
				inverted[e.dimension].push_back({static_cast<std::uint32_t>(word), e.value});
			}
		}
	}

	std::size_t size() const
	{
		return vectors.size();
	}

	// number of stored (dimension, value) entries: word vectors, raw PPMI rows and the inverted index
	std::size_t entryCount() const
	{
		std::size_t n = 0;
		for(const auto &v : vectors)n += v.size();
		for(const auto &v : pmiRows)n += v.size();
		for(const auto &v : inverted)n += v.size();
		return n;
	}

	const std::vector<Entry>& vectorOf(WordIndex word) const
	{
		static const std::vector<Entry> empty;
		return word.id < vectors.size() ? vectors[word.id] : empty;
	}

	bool hasVector(WordIndex word) const
	{
		return !vectorOf(word).empty();
	}

	// Cosine similarity of two words
	double cosine(WordIndex a, WordIndex b) const
	{
		const std::vector<Entry> &va = vectorOf(a);
		const std::vector<Entry> &vb = vectorOf(b);
		double dot = 0;
		std::size_t i = 0, j = 0;
		while(i < va.size() && j < vb.size())
		{
			if(va[i].dimension == vb[j].dimension){dot += static_cast<double>(va[i].value) * vb[j].value; ++i; ++j;}
			else if(va[i].dimension < vb[j].dimension)++i;
			else ++j;
		}
		return dot;
	}

	// Cosine similarity of every word to the context vector: the (distance weighted) sum of the vectors of the
	// last `contextWords` words. Only words that share at least one dimension with the context appear in the result.
	std::unordered_map<std::size_t, double> similarity(const std::vector<WordIndex> &context, std::size_t contextWords, double decay) const
	{
		std::unordered_map<std::size_t, double> result;
		if(context.empty())return result;

		std::unordered_map<std::uint32_t, double> ctxVec;
		std::size_t used = std::min(context.size(), contextWords);
		for(std::size_t i = 0; i < used; ++i)
		{
			WordIndex w = context[context.size() - 1 - i];
			double weight = std::pow(decay, static_cast<double>(i));
			for(const Entry &e : vectorOf(w))ctxVec[e.dimension] += weight * e.value;
		}

		double norm = 0;
		for(auto &kv : ctxVec)norm += kv.second * kv.second;
		norm = std::sqrt(norm);
		if(norm <= 0)return result;

		for(auto &kv : ctxVec)
		{
			for(const Entry &e : inverted[kv.first])result[e.dimension] += kv.second * e.value; // e.dimension = word id here
		}
		for(auto &kv : result)kv.second /= norm;

		return result;
	}

	// Raw PPMI of two words (0 if they never co-occur more than expected)
	double pmi(WordIndex word, WordIndex context) const
	{
		if(word.id >= pmiRows.size())return 0.0;
		const std::vector<Entry> &row = pmiRows[word.id];
		auto it = std::lower_bound(row.begin(), row.end(), static_cast<std::uint32_t>(context.id), [](const Entry &e, std::uint32_t d){ return e.dimension < d; });
		return (it != row.end() && it->dimension == context.id) ? it->value : 0.0;
	}

	// Topic evidence of the context for every word: the distance weighted mean of PPMI(contextWord, word).
	// Unlike the cosine this is ~0 for function words (they co-occur with everything) and large for words that
	// are specifically tied to the context, which is what is needed to re-weight a next word distribution.
	std::unordered_map<std::size_t, double> pmiSum(const std::vector<WordIndex> &context, std::size_t contextWords, double decay) const
	{
		std::unordered_map<std::size_t, double> result;
		std::size_t used = std::min(context.size(), contextWords);
		double weightSum = 0;
		for(std::size_t i = 0; i < used; ++i)
		{
			WordIndex w = context[context.size() - 1 - i];
			if(w.id >= pmiRows.size() || pmiRows[w.id].empty())continue;
			double weight = std::pow(decay, static_cast<double>(i));
			weightSum += weight;
			for(const Entry &e : pmiRows[w.id])result[e.dimension] += weight * e.value;
		}
		if(weightSum > 0)for(auto &kv : result)kv.second /= weightSum;
		return result;
	}

	// The k nearest words of a word (without the word itself)
	std::vector<std::pair<std::size_t, double>> neighbors(WordIndex word, std::size_t k) const
	{
		std::unordered_map<std::size_t, double> sim = similarity({word}, 1, 1.0);
		sim.erase(word.id);
		sim.erase(0);

		std::vector<std::pair<std::size_t, double>> ranked(sim.begin(), sim.end());
		k = std::min(k, ranked.size());
		std::partial_sort(ranked.begin(), ranked.begin() + k, ranked.end(), [](const auto &a, const auto &b)
		{
			return a.second > b.second || (a.second == b.second && a.first < b.first);
		});
		ranked.resize(k);
		return ranked;
	}

private:
	std::vector<std::vector<Entry>> vectors;
	std::vector<std::vector<Entry>> pmiRows;  // raw PPMI per word, sorted by dimension
	std::vector<std::vector<Entry>> inverted; // dimension -> (word, normalized value); Entry::dimension holds the word id

}; //end class VectorSpace
