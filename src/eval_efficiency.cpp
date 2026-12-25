// Efficiency at equal quality: cluster routing vs. PPMI based methods.
//
// Usage: ./eval_efficiency <brainfile> <queries>
//   queries with 4 tab separated fields (id, topic, query, file) = concept mode (tools_gen_retrieval_corpus.py):
//     quality = concept@20 (share of topic paragraphs among the 20 best paragraphs without any query word)
//   queries with 2 fields (file, query) = article mode (benchmark/article_queries.tsv):
//     quality = A@1 / A@3 (rank of the right article)
//
// Every method has its own build phase, measured separately. Reported per method:
//   build ms   time to build everything the method needs (shared parts are counted for every method that needs them)
//   index MB   stored entries x bytes (postings, vectors, centroids, cluster lists), without container overhead
//   q p50/mean query latency in microseconds, single thread, build excluded
//
// Methods:
//   bm25                 BM25 over paragraphs
//   ppmi expansion       BM25 + the 10 nearest PPMI neighbors of every query word (weight 0.3 x cosine)
//   ppmi vectors         cosine of PPMI paragraph vectors (idf weighted sums of word vectors) + BM25 (l=0.3)
//   ppmi routing         cosine of the query vector with one PPMI centroid per article; best R articles
//   word routing         the paragraph counts of the query words vote for their articles (raw statistics, control)
//   cluster routing      the clusters of the query words vote for their sources (articles); best R articles
//   cluster vectors      cosine of cluster paragraph vectors + BM25 (l=0.3)
// Routing ranks articles directly (article mode). In concept mode the paragraphs of the R best articles come first
// (BM25 order, then the remaining paragraphs of these articles), then all others in a fixed pseudo-random order.

#include <brain.hpp>
#include <retrieval.hpp>
#include <vectorspace.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

using std::cout;
using std::endl;
using std::string;
using std::vector;

typedef std::chrono::steady_clock Clock;
typedef vector<std::pair<std::uint32_t, float>> Sparse;

static double msSince(Clock::time_point t)
{
	return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

static string baseName(const string &path)
{
	std::size_t p = path.find_last_of('/');
	return p == string::npos ? path : path.substr(p + 1);
}

static void normalize(std::unordered_map<std::uint32_t, double> &v)
{
	double n = 0;
	for(auto &kv : v)n += kv.second * kv.second;
	n = std::sqrt(n);
	if(n > 0)for(auto &kv : v)kv.second /= n;
}

struct Query
{
	string id, topic, text, file;
};

int main(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Error);
	if(argc < 3)
	{
		cout<<"Usage: "<<args[0]<<" <brainfile> <queries>"<<endl;
		return 1;
	}
	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in)){ cout<<"Could not load "<<args[1]<<endl; return 1; }
	}
	const WordContainer &wc = brain.getWc();
	const auto &docs = brain.getDocuments();
	const auto &tokens = brain.getDocumentTokens();
	const auto &levels = brain.getBrainLevels();

	// queries
	vector<Query> queries;
	bool conceptMode = false;
	{
		std::ifstream in(args[2]);
		string line;
		while(std::getline(in, line))
		{
			vector<string> f;
			std::stringstream ss(line);
			string part;
			while(std::getline(ss, part, '\t'))f.push_back(part);
			Query q;
			if(f.size() >= 4){ conceptMode = true; q.id = f[0]; q.topic = f[1]; q.text = f[2]; q.file = f[3]; }
			else if(f.size() == 2){ q.id = f[0] + "#" + std::to_string(queries.size()); q.file = f[0]; q.text = f[1]; }
			else continue;
			queries.push_back(q);
		}
	}

	// articles = sources
	std::map<std::size_t, std::size_t> articleOfSource;
	vector<string> articleFile;
	vector<std::uint32_t> articleOfDoc(docs.size());
	for(std::size_t d = 0; d < docs.size(); ++d)
	{
		auto it = articleOfSource.find(docs[d].source.id);
		if(it == articleOfSource.end())
		{
			it = articleOfSource.emplace(docs[d].source.id, articleFile.size()).first;
			articleFile.push_back(baseName(brain.getSc()[docs[d].source]));
		}
		articleOfDoc[d] = static_cast<std::uint32_t>(it->second);
	}
	std::map<string, std::uint32_t> articleByFile;
	for(std::size_t a = 0; a < articleFile.size(); ++a)articleByFile[articleFile[a]] = static_cast<std::uint32_t>(a);
	if(!conceptMode)
	{
		vector<Query> known;
		for(const Query &q : queries)if(articleByFile.count(q.file))known.push_back(q);
		queries.swap(known);
	}

	cout<<"Brain: "<<docs.size()<<" paragraphs, "<<articleFile.size()<<" articles, "<<queries.size()<<(conceptMode ? " concept" : " article")<<" queries"<<endl<<endl;

	// ---- build phases ----
	auto t = Clock::now();
	RetrievalIndex index;
	index.build(brain);
	const double bm25Ms = msSince(t);
	std::size_t postings = 0;
	for(std::size_t d = 0; d < docs.size(); ++d)postings += docs[d].length; // upper bound of the posting entries

	t = Clock::now();
	VectorSpace space;
	space.build(brain);
	const double spaceMs = msSince(t);
	const std::size_t spaceEntries = space.entryCount();

	auto queryWords = [&](const string &text)
	{
		vector<WordIndex> r;
		for(const string &tok : tokenizeText(text))
		{
			if(!RetrievalIndex::isIndexable(tok))continue;
			std::uint32_t term = index.termOf(tok);
			if(term == UINT32_MAX)continue;
			for(std::size_t w = 1; w < wc.getWords().size(); ++w)if(index.termOf(WordIndex(w)) == term)r.push_back(WordIndex(w));
		}
		return r;
	};
	// precompute term -> word ids once (the query word lookup above is only used through this cache)
	std::unordered_map<std::uint32_t, vector<WordIndex>> wordsOfTerm;
	for(std::size_t w = 1; w < wc.getWords().size(); ++w)
	{
		std::uint32_t term = index.termOf(WordIndex(w));
		if(term != UINT32_MAX)wordsOfTerm[term].push_back(WordIndex(w));
	}
	auto qwords = [&](const string &text)
	{
		vector<WordIndex> r;
		for(const string &tok : tokenizeText(text))
		{
			if(!RetrievalIndex::isIndexable(tok))continue;
			auto it = wordsOfTerm.find(index.termOf(tok));
			if(it != wordsOfTerm.end())for(WordIndex w : it->second)r.push_back(w);
		}
		return r;
	};
	(void)queryWords;

	// text vector from word vectors (idf weighted, words with idf < 1 skipped, as in eval_retrieval)
	auto textVector = [&](const vector<WordIndex> &words, const std::function<void(WordIndex, std::unordered_map<std::uint32_t, double>&, double)> &add)
	{
		std::unordered_map<std::uint32_t, double> v;
		for(WordIndex w : words)
		{
			double weight = index.idf(index.termOf(w));
			if(weight < 1.0)continue;
			add(w, v, weight);
		}
		normalize(v);
		return v;
	};
	auto addPpmi = [&](WordIndex w, std::unordered_map<std::uint32_t, double> &v, double weight)
	{
		for(const auto &e : space.vectorOf(w))v[e.dimension] += weight * e.value;
	};
	auto docWords = [&](std::size_t d)
	{
		vector<WordIndex> words;
		for(std::uint64_t i = docs[d].offset; i < docs[d].offset + docs[d].length; ++i)
			if(RetrievalIndex::isIndexable(wc[WordIndex(tokens[i])]))words.push_back(WordIndex(tokens[i]));
		return words;
	};

	// PPMI paragraph vectors (inverted) and article centroids
	t = Clock::now();
	std::unordered_map<std::uint32_t, vector<std::pair<std::uint32_t, float>>> ppmiInverted;
	vector<std::unordered_map<std::uint32_t, double>> centroidMaps(articleFile.size());
	std::size_t ppmiDocEntries = 0;
	for(std::size_t d = 0; d < docs.size(); ++d)
	{
		auto v = textVector(docWords(d), addPpmi);
		for(const auto &kv : v)
		{
			ppmiInverted[kv.first].push_back({static_cast<std::uint32_t>(d), static_cast<float>(kv.second)});
			centroidMaps[articleOfDoc[d]][kv.first] += kv.second;
		}
		ppmiDocEntries += v.size();
	}
	const double ppmiDocMs = msSince(t);
	t = Clock::now();
	vector<Sparse> centroids(articleFile.size());
	std::size_t centroidEntries = 0;
	for(std::size_t a = 0; a < articleFile.size(); ++a)
	{
		normalize(centroidMaps[a]);
		for(const auto &kv : centroidMaps[a])centroids[a].push_back({kv.first, static_cast<float>(kv.second)});
		std::sort(centroids[a].begin(), centroids[a].end());
		centroidEntries += centroids[a].size();
	}
	centroidMaps.clear();
	const double centroidMs = msSince(t) ;

	// cluster index: per level and word the L2 normalized weights over the clusters of that level, cluster -> article shares
	t = Clock::now();
	std::unordered_map<std::size_t, Sparse> wordClusters; // word -> (global cluster slot, weight)
	vector<Sparse> clusterArticles;                        // slot -> (article, share)
	std::size_t clusterEntries = 0;
	for(std::size_t l = 0; l < levels.size(); ++l)
	{
		std::unordered_map<std::size_t, Sparse> perLevel;
		for(ClusterIndex c : levels[l].getAllClusters())
		{
			const std::uint32_t slot = static_cast<std::uint32_t>(clusterArticles.size());
			const auto &cluster = brain.getCc()[c];
			for(const ConnectedWord &cw : cluster->getContent())
			{
				float value = cw.frequency * cw.percentage;
				if(value > 0)perLevel[cw.word.id].push_back({slot, value});
			}
			Sparse shares;
			double total = 0;
			for(const Source &s : cluster->getSources())total += s.frequency;
			std::map<std::uint32_t, double> byArticle;
			for(const Source &s : cluster->getSources())
			{
				auto it = articleOfSource.find(s.source.id);
				if(it != articleOfSource.end())byArticle[static_cast<std::uint32_t>(it->second)] += s.frequency / total;
			}
			for(auto &kv : byArticle)shares.push_back({kv.first, static_cast<float>(kv.second)});
			clusterEntries += shares.size();
			clusterArticles.push_back(shares);
		}
		for(auto &[w, list] : perLevel)
		{
			double n = 0;
			for(auto &e : list)n += static_cast<double>(e.second) * e.second;
			n = std::sqrt(n);
			for(auto &e : list)wordClusters[w].push_back({e.first, static_cast<float>(e.second / n)});
			clusterEntries += list.size();
		}
	}
	const double clusterMs = msSince(t);

	// cluster paragraph vectors
	t = Clock::now();
	auto addCluster = [&](WordIndex w, std::unordered_map<std::uint32_t, double> &v, double weight)
	{
		auto it = wordClusters.find(w.id);
		if(it != wordClusters.end())for(const auto &e : it->second)v[e.first] += weight * e.second;
	};
	std::unordered_map<std::uint32_t, vector<std::pair<std::uint32_t, float>>> clusterInverted;
	std::size_t clusterDocEntries = 0;
	for(std::size_t d = 0; d < docs.size(); ++d)
	{
		auto v = textVector(docWords(d), addCluster);
		for(const auto &kv : v)clusterInverted[kv.first].push_back({static_cast<std::uint32_t>(d), static_cast<float>(kv.second)});
		clusterDocEntries += v.size();
	}
	const double clusterDocMs = msSince(t);

	// ---- query functions: return a paragraph ranking and (for routing) an article ranking ----
	struct Result { vector<RetrievalIndex::Hit> paragraphs; vector<std::uint32_t> articles; };
	auto bm25 = [&](const Query &q){ Result r; r.paragraphs = index.search(index.queryOf(tokenizeText(q.text)), 1000); return r; };
	auto ppmiExpansion = [&](const Query &q)
	{
		auto query = index.queryOf(tokenizeText(q.text));
		auto original = query;
		for(WordIndex w : qwords(q.text))
		{
			if(index.idf(index.termOf(w)) < 1.0)continue;
			for(const auto &nb : space.neighbors(w, 10))
			{
				std::uint32_t term = index.termOf(WordIndex(nb.first));
				if(term == UINT32_MAX || original.count(term) || !RetrievalIndex::isIndexable(wc[WordIndex(nb.first)]))continue;
				query[term] = std::max(query[term], 0.3 * nb.second);
			}
		}
		Result r;
		r.paragraphs = index.search(query, 1000);
		return r;
	};
	auto hybrid = [&](const Query &q, const std::unordered_map<std::uint32_t, vector<std::pair<std::uint32_t, float>>> &inverted,
		const std::function<void(WordIndex, std::unordered_map<std::uint32_t, double>&, double)> &add)
	{
		std::unordered_map<std::uint32_t, double> scores;
		auto bm = index.search(index.queryOf(tokenizeText(q.text)), 1000);
		double best = bm.empty() ? 1.0 : bm[0].score;
		for(const auto &h : bm)scores[h.document] += h.score / best;
		for(const auto &kv : textVector(qwords(q.text), add))
		{
			auto it = inverted.find(kv.first);
			if(it == inverted.end())continue;
			for(const auto &e : it->second)scores[e.first] += 0.3 * kv.second * e.second;
		}
		Result r;
		r.paragraphs = RetrievalIndex::topK(scores, 1000);
		return r;
	};
	auto routed = [&](const Query &q, const vector<std::pair<double, std::uint32_t>> &articleScores, std::size_t routes)
	{
		Result r;
		for(const auto &s : articleScores)r.articles.push_back(s.second);
		if(conceptMode)
		{
			vector<bool> allowed(docs.size(), false);
			std::set<std::uint32_t> chosen(r.articles.begin(), r.articles.begin() + std::min(routes, r.articles.size()));
			for(std::size_t d = 0; d < docs.size(); ++d)allowed[d] = chosen.count(articleOfDoc[d]) > 0;
			r.paragraphs = index.search(index.queryOf(tokenizeText(q.text)), 1000, allowed);
			std::set<std::uint32_t> seen;
			for(const auto &h : r.paragraphs)seen.insert(h.document);
			for(std::size_t d = 0; d < docs.size(); ++d)if(allowed[d] && !seen.count(static_cast<std::uint32_t>(d)))r.paragraphs.push_back({static_cast<std::uint32_t>(d), 0.0});
		}
		return r;
	};
	auto sortArticles = [](std::unordered_map<std::uint32_t, double> &scores)
	{
		vector<std::pair<double, std::uint32_t>> ranked;
		for(auto &kv : scores)ranked.push_back({kv.second, kv.first});
		std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b){ return a.first > b.first || (a.first == b.first && a.second < b.second); });
		return ranked;
	};
	auto ppmiRouting = [&](const Query &q)
	{
		auto qv = textVector(qwords(q.text), addPpmi);
		Sparse query(qv.begin(), qv.end());
		std::sort(query.begin(), query.end());
		std::unordered_map<std::uint32_t, double> scores;
		for(std::size_t a = 0; a < centroids.size(); ++a)
		{
			double dot = 0;
			auto i = query.begin();
			auto j = centroids[a].begin();
			while(i != query.end() && j != centroids[a].end())
			{
				if(i->first == j->first){ dot += static_cast<double>(i->second) * j->second; ++i; ++j; }
				else if(i->first < j->first)++i;
				else ++j;
			}
			if(dot > 0)scores[static_cast<std::uint32_t>(a)] = dot;
		}
		return routed(q, sortArticles(scores), 3);
	};
	auto clusterRouting = [&](const Query &q)
	{
		std::unordered_map<std::uint32_t, double> scores;
		for(WordIndex w : qwords(q.text))
		{
			double weight = index.idf(index.termOf(w));
			auto it = wordClusters.find(w.id);
			if(it == wordClusters.end())continue;
			for(const auto &e : it->second)
				for(const auto &share : clusterArticles[e.first])scores[share.first] += weight * e.second * share.second;
		}
		return routed(q, sortArticles(scores), 3);
	};

	// routing by raw word counts: the paragraph counts of every query word vote for their articles (no extra index:
	// the word -> (paragraph, count) lists are part of the brain statistics)
	std::size_t wordDocEntries = 0;
	for(const auto &kv : brain.getWordDocuments())wordDocEntries += kv.second.size();
	auto wordRouting = [&](const Query &q)
	{
		std::unordered_map<std::uint32_t, double> scores;
		const auto &wordDocs = brain.getWordDocuments();
		for(WordIndex w : qwords(q.text))
		{
			double weight = index.idf(index.termOf(w));
			auto it = wordDocs.find(w.id);
			if(it == wordDocs.end())continue;
			double total = 0;
			for(const auto &dc : it->second)total += dc.second;
			for(const auto &dc : it->second)scores[articleOfDoc[dc.first]] += weight * dc.second / total;
		}
		return routed(q, sortArticles(scores), 3);
	};

	struct Method { string name; double buildMs; double indexMB; std::function<Result(const Query&)> run; };
	const double MB = 1024.0 * 1024.0;
	vector<Method> methods = {
		{"bm25", bm25Ms, postings * 8 / MB, bm25},
		{"ppmi expansion (k=10)", bm25Ms + spaceMs, (postings + spaceEntries) * 8 / MB, ppmiExpansion},
		{"ppmi vectors + bm25", bm25Ms + spaceMs + ppmiDocMs, (postings + spaceEntries + ppmiDocEntries) * 8 / MB,
			[&](const Query &q){ return hybrid(q, ppmiInverted, addPpmi); }},
		{"ppmi routing (centroids)", bm25Ms + spaceMs + ppmiDocMs + centroidMs, (postings + spaceEntries + centroidEntries) * 8 / MB, ppmiRouting},
		{"word routing (raw counts)", bm25Ms, (postings + wordDocEntries) * 8 / MB, wordRouting},
		{"cluster routing", bm25Ms + clusterMs, (postings + clusterEntries) * 8 / MB, clusterRouting},
		{"cluster vectors + bm25", bm25Ms + clusterMs + clusterDocMs, (postings + clusterEntries + clusterDocEntries) * 8 / MB,
			[&](const Query &q){ return hybrid(q, clusterInverted, addCluster); }},
	};

	// ---- evaluation ----
	auto containsQueryWord = [&](std::size_t d, const std::set<std::uint32_t> &terms)
	{
		for(std::uint64_t i = docs[d].offset; i < docs[d].offset + docs[d].length; ++i)if(terms.count(index.termOf(WordIndex(tokens[i]))))return true;
		return false;
	};

	cout<<std::left<<std::setw(28)<<"method"<<std::right<<std::setw(10)<<"build ms"<<std::setw(10)<<"index MB"<<std::setw(10)<<"q p50 us"<<std::setw(11)<<"q mean us";
	if(conceptMode)cout<<std::setw(11)<<"concept@20"<<std::setw(10)<<"topic@20"<<endl;
	else cout<<std::setw(7)<<"A@1"<<std::setw(7)<<"A@3"<<endl;

	for(const Method &m : methods)
	{
		vector<double> latencies;
		double quality1 = 0, quality2 = 0;
		for(const Query &q : queries)
		{
			auto start = Clock::now();
			Result r = m.run(q);
			latencies.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());

			if(conceptMode)
			{
				std::set<std::uint32_t> terms;
				for(WordIndex w : qwords(q.text))terms.insert(index.termOf(w));
				std::set<std::uint32_t> ranked;
				for(const auto &h : r.paragraphs)ranked.insert(h.document);
				vector<std::pair<std::uint64_t, std::uint32_t>> rest;
				std::uint64_t seed = std::hash<string>()(q.id);
				for(std::size_t d = 0; d < docs.size(); ++d)
				{
					if(ranked.count(static_cast<std::uint32_t>(d)))continue;
					std::uint64_t key = (d + 1) * 0x9E3779B97F4A7C15ULL ^ seed;
					key ^= key >> 31; key *= 0xBF58476D1CE4E5B9ULL; key ^= key >> 29;
					rest.push_back({key, static_cast<std::uint32_t>(d)});
				}
				std::sort(rest.begin(), rest.end());
				for(const auto &x : rest)r.paragraphs.push_back({x.second, 0.0});
				double topic = 0, conceptHits = 0, taken = 0;
				for(std::size_t i = 0; i < r.paragraphs.size(); ++i)
				{
					bool isTopic = articleFile[articleOfDoc[r.paragraphs[i].document]].rfind(q.topic + "_", 0) == 0;
					if(i < 20 && isTopic)topic += 1;
					if(taken < 20 && !containsQueryWord(r.paragraphs[i].document, terms)){ taken += 1; if(isTopic)conceptHits += 1; }
				}
				quality1 += taken > 0 ? conceptHits / taken : 0.0;
				quality2 += topic / 20.0;
			}
			else
			{
				vector<std::uint32_t> articles = r.articles;
				if(articles.empty())
				{
					std::set<std::uint32_t> seen;
					for(const auto &h : r.paragraphs)if(seen.insert(articleOfDoc[h.document]).second)articles.push_back(articleOfDoc[h.document]);
				}
				std::uint32_t target = articleByFile[q.file];
				std::size_t rank = 1000;
				for(std::size_t i = 0; i < articles.size(); ++i)if(articles[i] == target){ rank = i + 1; break; }
				if(rank <= 1)quality1 += 1;
				if(rank <= 3)quality2 += 1;
			}
		}
		std::sort(latencies.begin(), latencies.end());
		double mean = 0;
		for(double l : latencies)mean += l;
		mean /= std::max<std::size_t>(1, latencies.size());
		cout<<std::left<<std::setw(28)<<m.name<<std::right<<std::fixed<<std::setprecision(0)<<std::setw(10)<<m.buildMs
			<<std::setprecision(1)<<std::setw(10)<<m.indexMB<<std::setprecision(0)<<std::setw(10)<<latencies[latencies.size() / 2]<<std::setw(11)<<mean
			<<std::setprecision(3);
		if(conceptMode)cout<<std::setw(11)<<quality1 / queries.size()<<std::setw(10)<<quality2 / queries.size()<<endl;
		else cout<<std::setw(7)<<quality1 / queries.size()<<std::setw(7)<<quality2 / queries.size()<<endl;
	}
	return 0;
}
