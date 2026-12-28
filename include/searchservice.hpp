#pragma once

// Search with provenance as a reusable service: load a brain once, answer many queries.
//
// The logic is the one of whai_search (query words, source routing by raw words or by clusters, BM25 over the
// paragraphs of the routed sources), plus:
//   - an adaptive routing gate (the number of routed sources is chosen from the vote distribution),
//   - exact provenance for every passage: source file, paragraph number, original text, SHA-256 of the text, and a
//     flag whether the text was verified against the trained tokens,
//   - lookup of single paragraphs and of the source list.
//
// This header knows nothing about MCP or JSON; the MCP server (mcp/) is a separate layer on top of it.
#include <nextwordpredictor.hpp>
#include <retrieval.hpp>
#include <sha256.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

// Parameters of the adaptive gate
struct AdaptiveGate
{
	double tau = 0.5;         // routed sources = the smallest number whose cumulative vote share reaches tau
	double hMax = 0.9;        // normalized vote entropy above hMax: no gate (BM25 over all paragraphs)
	std::size_t rMax = 20;    // upper bound of routed sources
};

struct GateDecision
{
	GateDecision() :
		gated(false),
		routes(0),
		entropyNorm(0.0),
		topShare(0.0),
		reason()
	{}

	bool gated;               // false: BM25 over all paragraphs
	std::size_t routes;       // number of routed sources if gated
	double entropyNorm;       // normalized entropy of the routing votes (0 = one source, 1 = uniform)
	double topShare;          // vote share of the best source
	std::string reason;       // human-readable explanation of the decision
};

// Entropy (natural log) of the votes, normalized by log(number of voted sources); 0 for fewer than 2 sources
inline double normalizedVoteEntropy(const std::vector<double> &scores)
{
	double mass = 0;
	std::size_t positive = 0;
	for(double s : scores)if(s > 0){ mass += s; ++positive; }
	if(positive < 2 || mass <= 0)return 0.0;
	double entropy = 0;
	for(double s : scores)if(s > 0){ const double p = s / mass; entropy -= p * std::log(p); }
	return entropy / std::log(static_cast<double>(positive));
}

// The adaptive gate as a pure function of the routing scores (sorted descending)
inline GateDecision decideAdaptiveGate(const std::vector<double> &sortedScores, const AdaptiveGate &gate)
{
	GateDecision d;
	double mass = 0;
	for(double s : sortedScores)if(s > 0)mass += s;
	if(mass <= 0)
	{
		d.reason = "no routing votes, no gate";
		return d;
	}
	d.entropyNorm = normalizedVoteEntropy(sortedScores);
	d.topShare = sortedScores[0] / mass;
	std::ostringstream why;
	why.precision(3);
	if(d.entropyNorm > gate.hMax)
	{
		why<<"votes spread (entropy "<<d.entropyNorm<<" > "<<gate.hMax<<"), no gate";
		d.reason = why.str();
		return d;
	}
	double cumulative = 0;
	std::size_t r = 0;
	while(r < sortedScores.size() && sortedScores[r] > 0)
	{
		cumulative += sortedScores[r];
		++r;
		if(cumulative / mass >= gate.tau - 1e-12)break;
	}
	d.gated = true;
	d.routes = std::max<std::size_t>(1, std::min(r, gate.rMax));
	why<<d.routes<<" source(s) hold "<<std::min(1.0, cumulative / mass)<<" of the votes (target "<<gate.tau<<", entropy "<<d.entropyNorm<<")";
	if(r > gate.rMax)why<<", capped at "<<gate.rMax;
	d.reason = why.str();
	return d;
}

class SearchService
{

public:
	enum class Routing { Words, Clusters };

	struct GateSpec
	{
		enum class Mode { None, Fixed, Adaptive };
		Mode mode = Mode::Adaptive;
		std::size_t routes = 3;   // for Fixed
		AdaptiveGate adaptive{};    // for Adaptive
	};

	struct Options
	{
		Routing routing = Routing::Words;
		GateSpec gate{};
		std::size_t passages = 10;
		std::size_t sources = 10;
	};

	struct SourceHit
	{
		std::string file{};
		std::string title{};
		std::string url{};
		double score{};
		bool routed{};              // inside the gate
	};

	struct Passage
	{
		std::string file{};
		std::size_t paragraph{};    // 1-based number of the paragraph in its source file (after the training filter)
		std::string text{};
		bool verified{};            // text read from the file and identical in tokens to the trained paragraph
		std::string sha256{};       // of text
		double score{};             // BM25 (0 for get_passage)
		std::string url{};
	};

	struct Result
	{
		std::vector<SourceHit> sources{};
		std::vector<Passage> passages{};
		GateDecision gate{};
		std::size_t candidateParagraphs = 0;  // paragraphs BM25 was allowed to score
		std::size_t totalParagraphs = 0;
	};

	struct SourceInfo
	{
		std::string file{};
		std::string title{};
		std::string url{};
		std::size_t paragraphs{};
	};

	struct Info
	{
		std::size_t sources = 0;
		std::size_t paragraphs = 0;
		std::size_t tokens = 0;
		std::size_t levels = 0;
		std::size_t clusters = 0;
		bool clusterRouting = false;
	};

	// Takes ownership of a trained or loaded brain. withClusters: also build the index for cluster routing.
	SearchService(std::unique_ptr<Brain> b, bool withClusters) :
		brain(std::move(b)),
		index(),
		predictor(),
		wordsOfTerm(),
		sourceOfFile(),
		sourceDocuments(),
		paragraphOfDocument(),
		titles(),
		urls(),
		corpusDir(),
		fileCache(),
		cacheMutex()
	{
		index.build(*brain);
		if(withClusters)
		{
			predictor = std::make_unique<NextWordPredictor>(*brain);
			predictor->buildIndex();
		}
		const WordContainer &wc = brain->getWc();
		for(std::size_t w = 1; w < wc.getWords().size(); ++w)
		{
			const std::uint32_t t = index.termOf(WordIndex(w));
			if(t != UINT32_MAX)wordsOfTerm[t].push_back(WordIndex(w));
		}
		const auto &docs = brain->getDocuments();
		const std::size_t sourceCount = brain->getSc().getSources().size();
		sourceDocuments.assign(sourceCount, {});
		paragraphOfDocument.assign(docs.size(), 0);
		for(std::size_t d = 0; d < docs.size(); ++d)
		{
			auto &list = sourceDocuments[docs[d].source.id];
			list.push_back(d);
			paragraphOfDocument[d] = list.size();
		}
		for(std::size_t s = 0; s < sourceCount; ++s)
		{
			if(sourceDocuments[s].empty())continue;
			const std::string file = baseName(brain->getSc()[SourceIndex(s)]);
			if(!sourceOfFile.count(file))sourceOfFile[file] = s;
		}
	}

	SearchService(const SearchService&) = delete;
	SearchService& operator=(const SearchService&) = delete;

	static std::unique_ptr<SearchService> fromBrainfile(const std::string &path, bool withClusters, std::string &error)
	{
		auto b = std::make_unique<Brain>(5);
		std::ifstream in(path, std::ios::binary);
		if(!in || !b->load(in))
		{
			error = "could not load brainfile " + path;
			return nullptr;
		}
		return std::make_unique<SearchService>(std::move(b), withClusters);
	}

	// Directory with the original source files. Without it, the paths stored in the brain are used.
	void setCorpusDir(const std::string &dir)
	{
		corpusDir = dir;
		std::lock_guard<std::mutex> lock(cacheMutex);
		fileCache.clear();
	}

	// Titles and URLs of the sources: "whai crawl-list" sources.tsv (file, url, ..., title in column 7) or a plain
	// table file<TAB>url[<TAB>title]. A first line starting with "file" is a header.
	bool loadSources(const std::string &path, std::string &error)
	{
		std::ifstream in(path);
		if(!in){ error = "could not read " + path; return false; }
		std::string line;
		while(std::getline(in, line))
		{
			if(!line.empty() && line.back() == '\r')line.pop_back();
			std::vector<std::string> f;
			std::stringstream ss(line);
			std::string x;
			while(std::getline(ss, x, '\t'))f.push_back(x);
			if(f.size() < 2 || f[0] == "file")continue;
			urls[f[0]] = f[1];
			if(f.size() >= 7)titles[f[0]] = f[6];
			else if(f.size() >= 3)titles[f[0]] = f[2];
		}
		return true;
	}

	// Ranked sources (score, source id) of the routing votes, best first
	std::vector<std::pair<double, std::size_t>> route(const std::string &query, Routing routing) const
	{
		std::unordered_map<std::size_t, double> score;
		const auto &docs = brain->getDocuments();
		for(WordIndex w : queryWords(query))
		{
			const double weight = index.idf(index.termOf(w));
			if(routing == Routing::Clusters && predictor)
			{
				const auto &levels = brain->getBrainLevels();
				for(std::size_t l = 0; l < predictor->levelCount(); ++l)
				{
					const auto &clusters = levels[l].getAllClusters();
					for(const auto &e : predictor->clusterVector(l, w))
					{
						auto &sources = brain->getCc()[clusters[e.first]]->getSources();
						double total = 0;
						for(const Source &s : sources)total += s.frequency;
						for(const Source &s : sources)score[s.source.id] += weight * e.second * s.frequency / total;
					}
				}
			}
			else if(routing == Routing::Words)
			{
				auto it = brain->getWordDocuments().find(w.id);
				if(it == brain->getWordDocuments().end())continue;
				double total = 0;
				for(const auto &dc : it->second)total += dc.second;
				for(const auto &dc : it->second)score[docs[dc.first].source.id] += weight * dc.second / total;
			}
		}
		std::vector<std::pair<double, std::size_t>> ranked;
		for(const auto &kv : score)ranked.push_back({kv.second, kv.first});
		std::sort(ranked.begin(), ranked.end(), [](const auto &x, const auto &y){ return x.first > y.first || (x.first == y.first && x.second < y.second); });
		return ranked;
	}

	bool hasClusterRouting() const
	{
		return predictor != nullptr;
	}

	Result search(const std::string &query, const Options &options) const
	{
		Result result;
		const auto &docs = brain->getDocuments();
		result.totalParagraphs = docs.size();
		const auto ranked = route(query, options.routing);

		GateDecision &gate = result.gate;
		std::vector<double> scores;
		for(const auto &r : ranked)scores.push_back(r.first);
		if(options.gate.mode == GateSpec::Mode::Adaptive)gate = decideAdaptiveGate(scores, options.gate.adaptive);
		else
		{
			gate.entropyNorm = normalizedVoteEntropy(scores);
			double mass = 0;
			for(double s : scores)mass += s;
			gate.topShare = mass > 0 ? scores[0] / mass : 0.0;
			if(options.gate.mode == GateSpec::Mode::Fixed && !ranked.empty())
			{
				gate.gated = true;
				gate.routes = std::max<std::size_t>(1, options.gate.routes);
				gate.reason = "fixed gate of " + std::to_string(gate.routes) + " source(s)";
			}
			else gate.reason = ranked.empty() ? "no routing votes, no gate" : "no gate requested";
		}

		std::set<std::size_t> allowedSources;
		if(gate.gated)for(std::size_t i = 0; i < std::min(gate.routes, ranked.size()); ++i)allowedSources.insert(ranked[i].second);
		for(std::size_t i = 0; i < ranked.size() && result.sources.size() < options.sources; ++i)
		{
			const std::string file = fileOf(ranked[i].second);
			result.sources.push_back({file, lookup(titles, file), lookup(urls, file), ranked[i].first, gate.gated && allowedSources.count(ranked[i].second) > 0});
		}

		const auto q = index.queryOf(tokenizeText(query));
		std::vector<RetrievalIndex::Hit> hits;
		if(gate.gated)
		{
			std::vector<bool> allowed(docs.size(), false);
			for(std::size_t s : allowedSources)for(std::size_t d : sourceDocuments[s]){ allowed[d] = true; ++result.candidateParagraphs; }
			hits = index.search(q, options.passages, allowed);
		}
		else
		{
			result.candidateParagraphs = docs.size();
			hits = index.search(q, options.passages);
		}
		for(const auto &h : hits)
		{
			Passage p = passageOf(h.document);
			p.score = h.score;
			result.passages.push_back(p);
		}
		return result;
	}

	// The paragraph `paragraph` (1-based) of `file` and up to `context` neighbors on each side
	bool passages(const std::string &file, std::size_t paragraph, std::size_t context, std::vector<Passage> &out, std::string &error) const
	{
		auto it = sourceOfFile.find(file);
		if(it == sourceOfFile.end()){ error = "unknown source file: " + file; return false; }
		const auto &list = sourceDocuments[it->second];
		if(paragraph < 1 || paragraph > list.size())
		{
			error = "paragraph " + std::to_string(paragraph) + " out of range 1.." + std::to_string(list.size()) + " for " + file;
			return false;
		}
		const std::size_t first = paragraph > context ? paragraph - context : 1;
		const std::size_t last = std::min(list.size(), paragraph + context);
		for(std::size_t n = first; n <= last; ++n)out.push_back(passageOf(list[n - 1]));
		return true;
	}

	std::size_t sourceCount() const
	{
		return sourceOfFile.size();
	}

	// Sources with at least one paragraph, in training order
	std::vector<SourceInfo> listSources(std::size_t offset, std::size_t limit) const
	{
		std::vector<SourceInfo> out;
		std::size_t seen = 0;
		for(std::size_t s = 0; s < sourceDocuments.size() && out.size() < limit; ++s)
		{
			if(sourceDocuments[s].empty())continue;
			if(seen++ < offset)continue;
			const std::string file = fileOf(s);
			out.push_back({file, lookup(titles, file), lookup(urls, file), sourceDocuments[s].size()});
		}
		return out;
	}

	Info info() const
	{
		Info i;
		i.sources = sourceCount();
		i.paragraphs = brain->getDocuments().size();
		i.tokens = brain->getDocumentTokens().size();
		i.levels = brain->getBrainLevels().size();
		for(const auto &l : brain->getBrainLevels())i.clusters += l.getAllClusters().size();
		i.clusterRouting = hasClusterRouting();
		return i;
	}

	static std::string baseName(const std::string &path)
	{
		const std::size_t s = path.find_last_of('/');
		return s == std::string::npos ? path : path.substr(s + 1);
	}

private:
	static std::string lookup(const std::map<std::string, std::string> &m, const std::string &key)
	{
		auto it = m.find(key);
		return it == m.end() ? std::string() : it->second;
	}

	std::string fileOf(std::size_t source) const
	{
		return baseName(brain->getSc()[SourceIndex(source)]);
	}

	// Query words as in whai_search / eval_retrieval: indexable tokens, all case variants of a term
	std::vector<WordIndex> queryWords(const std::string &text) const
	{
		std::vector<WordIndex> words;
		for(const std::string &tok : tokenizeText(text))
		{
			if(!RetrievalIndex::isIndexable(tok))continue;
			const std::uint32_t t = index.termOf(tok);
			if(t == UINT32_MAX)continue;
			auto it = wordsOfTerm.find(t);
			if(it != wordsOfTerm.end())for(WordIndex w : it->second)words.push_back(w);
		}
		return words;
	}

	// The paragraphs of a source file under the filter of "whai train-corpus" (longer than 100 characters, with a '.')
	const std::vector<std::string>& fileParagraphs(const std::string &storedPath) const
	{
		std::lock_guard<std::mutex> lock(cacheMutex);
		auto it = fileCache.find(storedPath);
		if(it != fileCache.end())return it->second;
		const std::string path = corpusDir.empty() ? storedPath : corpusDir + "/" + baseName(storedPath);
		std::vector<std::string> kept;
		std::ifstream in(path);
		std::string line;
		while(std::getline(in, line))if(line.length() > 100 && line.find('.') != std::string::npos)kept.push_back(line);
		return fileCache.emplace(storedPath, std::move(kept)).first->second;
	}

	Passage passageOf(std::size_t document) const
	{
		const auto &d = brain->getDocuments()[document];
		const WordContainer &wc = brain->getWc();
		const auto &tokens = brain->getDocumentTokens();
		Passage p;
		p.file = fileOf(d.source.id);
		p.paragraph = paragraphOfDocument[document];
		p.score = 0;
		p.url = lookup(urls, p.file);

		std::vector<std::string> trained;
		for(std::uint64_t t = d.offset; t < d.offset + d.length; ++t)trained.push_back(wc[WordIndex(tokens[t])]);
		const auto &paragraphs = fileParagraphs(brain->getSc()[d.source]);
		p.verified = false;
		if(p.paragraph >= 1 && p.paragraph <= paragraphs.size())
		{
			const std::string &original = paragraphs[p.paragraph - 1];
			if(tokenizeText(original) == trained)
			{
				p.text = original;
				if(!p.text.empty() && p.text.back() == '\r')p.text.pop_back();
				p.verified = true;
			}
		}
		if(!p.verified)
		{
			// fallback: the trained tokens, joined by spaces (the file is missing or has changed)
			for(const std::string &t : trained){ if(!p.text.empty())p.text += ' '; p.text += t; }
		}
		p.sha256 = sha256Hex(p.text);
		return p;
	}

	std::unique_ptr<Brain> brain;
	RetrievalIndex index;
	std::unique_ptr<NextWordPredictor> predictor;
	std::unordered_map<std::uint32_t, std::vector<WordIndex>> wordsOfTerm;
	std::map<std::string, std::size_t> sourceOfFile;
	std::vector<std::vector<std::size_t>> sourceDocuments;   // source id -> documents in training order
	std::vector<std::size_t> paragraphOfDocument;            // document -> 1-based paragraph number in its source
	std::map<std::string, std::string> titles;
	std::map<std::string, std::string> urls;
	std::string corpusDir;
	mutable std::map<std::string, std::vector<std::string>> fileCache;
	mutable std::mutex cacheMutex;
}; //end class SearchService
