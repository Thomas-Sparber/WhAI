#pragma once

#include <brain.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// Paragraph retrieval over the documents of a brain (one document = one training call, usually a paragraph).
//
// The index works on lower-cased terms so that "Heart" and "heart" match. A query is a set of weighted terms,
// which allows query expansion (by vector space neighbors or by clusters) with smaller weights than the original
// query words. Scoring is Okapi BM25.
class RetrievalIndex
{

public:
	struct Hit
	{
		std::uint32_t document;
		double score;
	};

	RetrievalIndex() :
		terms(),
		termOfWord(),
		postings(),
		documentLengths(),
		averageLength(0.0)
	{}

	static std::string lower(const std::string &s)
	{
		std::string r = s;
		for(char &c : r)c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return r;
	}

	void build(const Brain &brain)
	{
		const WordContainer &wc = brain.getWc();
		const auto &docs = brain.getDocuments();
		const auto &tokens = brain.getDocumentTokens();

		terms.clear();
		termOfWord.assign(wc.getWords().size(), UINT32_MAX);
		for(std::size_t w = 0; w < wc.getWords().size(); ++w)
		{
			std::string t = lower(wc[WordIndex(w)]);
			auto it = terms.find(t);
			if(it == terms.end())it = terms.emplace(t, static_cast<std::uint32_t>(terms.size())).first;
			termOfWord[w] = it->second;
		}

		postings.assign(terms.size(), {});
		documentLengths.assign(docs.size(), 0);
		double totalLength = 0;
		for(std::size_t d = 0; d < docs.size(); ++d)
		{
			std::unordered_map<std::uint32_t, std::uint32_t> counts;
			for(std::uint64_t i = docs[d].offset; i < docs[d].offset + docs[d].length; ++i)
			{
				if(!isIndexable(wc[WordIndex(tokens[i])]))continue;
				++counts[termOfWord[tokens[i]]];
				++documentLengths[d];
			}
			totalLength += documentLengths[d];
			for(const auto &[t, c] : counts)postings[t].push_back({static_cast<std::uint32_t>(d), c});
		}
		averageLength = docs.empty() ? 0.0 : totalLength / docs.size();
	}

	// Punctuation is not indexed
	static bool isIndexable(const std::string &s)
	{
		for(char c : s)if(std::isalnum(static_cast<unsigned char>(c)))return true;
		return false;
	}

	std::uint32_t termOf(WordIndex word) const
	{
		return word.id < termOfWord.size() ? termOfWord[word.id] : UINT32_MAX;
	}

	std::uint32_t termOf(const std::string &s) const
	{
		auto it = terms.find(lower(s));
		return it == terms.end() ? UINT32_MAX : it->second;
	}

	double idf(std::uint32_t term) const
	{
		if(term >= postings.size())return 0.0;
		double n = static_cast<double>(documentLengths.size());
		double df = static_cast<double>(postings[term].size());
		return std::log(1.0 + (n - df + 0.5) / (df + 0.5));
	}

	std::size_t size() const
	{
		return documentLengths.size();
	}

	// BM25 for weighted query terms (term id -> weight). allowedDocuments: optional filter (empty = all).
	std::vector<Hit> search(const std::unordered_map<std::uint32_t, double> &query, std::size_t k, const std::vector<bool> &allowedDocuments = {}) const
	{
		const double k1 = 1.2, b = 0.75;
		std::unordered_map<std::uint32_t, double> scores;
		for(const auto &[term, weight] : query)
		{
			if(term >= postings.size() || weight <= 0)continue;
			double termIdf = idf(term);
			for(const auto &[doc, tf] : postings[term])
			{
				if(!allowedDocuments.empty() && !allowedDocuments[doc])continue;
				double norm = tf + k1 * (1.0 - b + b * documentLengths[doc] / averageLength);
				scores[doc] += weight * termIdf * tf * (k1 + 1.0) / norm;
			}
		}
		return topK(scores, k);
	}

	static std::vector<Hit> topK(const std::unordered_map<std::uint32_t, double> &scores, std::size_t k)
	{
		std::vector<Hit> hits;
		hits.reserve(scores.size());
		for(const auto &[doc, s] : scores)hits.push_back({doc, s});
		k = std::min(k, hits.size());
		std::partial_sort(hits.begin(), hits.begin() + k, hits.end(), [](const Hit &a, const Hit &b)
		{
			return a.score > b.score || (a.score == b.score && a.document < b.document);
		});
		hits.resize(k);
		return hits;
	}

	// Plain query: every indexable token with weight 1
	std::unordered_map<std::uint32_t, double> queryOf(const std::vector<std::string> &tokens) const
	{
		std::unordered_map<std::uint32_t, double> q;
		for(const std::string &t : tokens)
		{
			if(!isIndexable(t))continue;
			std::uint32_t term = termOf(t);
			if(term != UINT32_MAX)q[term] += 1.0;
		}
		return q;
	}

private:
	std::unordered_map<std::string, std::uint32_t> terms;
	std::vector<std::uint32_t> termOfWord;
	std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>> postings; // term -> (document, term frequency)
	std::vector<std::uint32_t> documentLengths;
	double averageLength;

}; //end class RetrievalIndex
