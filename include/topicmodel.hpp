#pragma once

#include <brain.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

// Document based topic model (retrieval instead of hidden topics).
//
// 1. The context words are matched against all training documents (TF-IDF, sparse via the inverted index).
// 2. The best matching documents form the "topic" of the context.
// 3. P_topic(w) = sum_d weight(d) * count(w, d) / length(d)
// The ratio P_topic(w) / P_unigram(w) says how much more likely w is in this topic than in general.
// Every boost can be traced back to concrete documents and their sources.
class TopicModel
{

public:
	struct Options
	{
		Options() :
			contextWords(40),
			decay(0.97),
			topDocuments(20),
			sharpness(1.0),
			maxDocumentFrequency(0.5),
			anchorWords(0),
			anchorWeight(1.0)
		{}

		std::size_t contextWords; // how many of the last words are used for retrieval
		double decay;             // weight decay per word of distance
		std::size_t topDocuments; // number of retrieved documents
		double sharpness;         // document weights = score^sharpness
		double maxDocumentFrequency; // words in more than this share of documents are ignored for retrieval (speed; their idf is ~0)
		std::size_t anchorWords;  // the first N context words (the prompt) always take part with anchorWeight, independent of the window
		double anchorWeight;      // keeps the generation on the topic of the prompt instead of drifting with its own output
	};

	struct RetrievedDocument
	{
		std::uint32_t document;
		double weight; // normalized, sums to 1 over the retrieved documents
	};

	TopicModel(const TopicModel&) = default;
	TopicModel& operator=(const TopicModel&) = default;

	TopicModel() :
		brain(nullptr),
		idf(),
		documentWords(),
		documentNorms()
	{}

	void build(const Brain &b)
	{
		brain = &b;
		const auto &docs = b.getDocuments();
		const std::size_t vocabulary = b.getWc().getWords().size();
		const double n = static_cast<double>(docs.size());

		idf.assign(vocabulary, 0.0f);
		documentWords.assign(docs.size(), {});
		documentNorms.assign(docs.size(), 0.0f);

		for(const auto &[word, list] : b.getWordDocuments())
		{
			if(word >= vocabulary)continue;
			idf[word] = static_cast<float>(std::log((n + 1.0) / (list.size() + 0.5)));
			for(const auto &[doc, count] : list)
			{
				if(doc >= docs.size())continue;
				documentWords[doc].push_back({static_cast<std::uint32_t>(word), count});
				double tfidf = count * idf[word];
				documentNorms[doc] += static_cast<float>(tfidf * tfidf);
			}
		}
		for(float &norm : documentNorms)norm = std::sqrt(norm);
	}

	// Documents most similar to the context (cosine of TF-IDF vectors)
	std::vector<RetrievedDocument> retrieve(const std::vector<WordIndex> &context, const Options &opt) const
	{
		std::vector<RetrievedDocument> result;
		if(!brain || context.empty())return result;

		std::unordered_map<std::size_t, double> query;
		std::size_t used = std::min(context.size(), opt.contextWords);
		for(std::size_t i = 0; i < used; ++i)
		{
			WordIndex w = context[context.size() - 1 - i];
			if(w.id >= idf.size())continue;
			query[w.id] += std::pow(opt.decay, static_cast<double>(i));
		}
		for(std::size_t i = 0; i < std::min(opt.anchorWords, context.size()); ++i)
		{
			if(context[i].id < idf.size())query[context[i].id] += opt.anchorWeight;
		}

		std::unordered_map<std::uint32_t, double> scores;
		const auto &wordDocs = brain->getWordDocuments();
		for(const auto &[w, weight] : query)
		{
			auto it = wordDocs.find(w);
			if(it == wordDocs.end())continue;
			if(it->second.size() > 20 && it->second.size() > opt.maxDocumentFrequency * documentNorms.size())continue;
			double q = weight * idf[w];
			for(const auto &[doc, count] : it->second)scores[doc] += q * count * idf[w];
		}

		std::vector<std::pair<double, std::uint32_t>> ranked;
		ranked.reserve(scores.size());
		for(const auto &[doc, s] : scores)
		{
			if(documentNorms[doc] > 0 && s > 0)ranked.push_back({s / documentNorms[doc], doc});
		}
		std::size_t k = std::min(opt.topDocuments, ranked.size());
		std::partial_sort(ranked.begin(), ranked.begin() + k, ranked.end(), [](const auto &a, const auto &b)
		{
			return a.first > b.first || (a.first == b.first && a.second < b.second);
		});

		double total = 0;
		for(std::size_t i = 0; i < k; ++i)total += std::pow(ranked[i].first, opt.sharpness);
		for(std::size_t i = 0; i < k && total > 0; ++i)result.push_back({ranked[i].second, std::pow(ranked[i].first, opt.sharpness) / total});

		return result;
	}

	// P_topic(w) for all words of the retrieved documents
	std::unordered_map<std::size_t, double> distribution(const std::vector<RetrievedDocument> &docs) const
	{
		std::unordered_map<std::size_t, double> result;
		if(!brain)return result;
		const auto &documents = brain->getDocuments();
		for(const RetrievedDocument &d : docs)
		{
			double length = std::max<double>(1.0, documents[d.document].length);
			for(const auto &[w, count] : documentWords[d.document])result[w] += d.weight * count / length;
		}
		return result;
	}

	std::unordered_map<std::size_t, double> distribution(const std::vector<WordIndex> &context, const Options &opt) const
	{
		return distribution(retrieve(context, opt));
	}

	// Count of a word in a document (0 if absent)
	std::uint32_t count(std::uint32_t document, WordIndex word) const
	{
		if(document >= documentWords.size())return 0;
		for(const auto &[w, c] : documentWords[document])if(w == word.id)return c;
		return 0;
	}

private:
	const Brain *brain;
	std::vector<float> idf;
	std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>> documentWords; // document -> (word, count)
	std::vector<float> documentNorms;

}; //end class TopicModel
