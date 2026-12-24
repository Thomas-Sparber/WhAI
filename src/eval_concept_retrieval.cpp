// Retrieval test with known concepts and a known vocabulary mismatch (tools_gen_retrieval_corpus.py).
//
// Usage: ./eval_concept_retrieval <brainfile> <queries.tsv> <groundtruth.tsv>
//
// For every query (3 words of synonym set A or B of a topic):
//  topic@20    share of the 20 best paragraphs that belong to the query topic
//  concept@20  the same, but only among the paragraphs that contain none of the query words: a word search cannot
//              rank them (score 0), only concept knowledge can. Unscored paragraphs are appended in a fixed
//              pseudo-random order per query. Chance level = share of the topic among these paragraphs (~1/8).
//  cross@20    share of paragraphs of the article that uses the other synonym set among the 20 best paragraphs
//              without a query word
// Methods: BM25, query expansion with PPMI neighbors / cluster neighbors / the true topic words (oracle),
// vector search (PPMI / cluster vectors), hybrid, and routing to the R best articles (clusters / raw words).
// "vs bm25" counts the queries with a higher / lower concept@20 than BM25.

#include <nextwordpredictor.hpp>
#include <retrieval.hpp>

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

typedef std::unordered_map<std::uint32_t, double> Query;
typedef std::unordered_map<std::uint64_t, double> SparseVector;

struct TestQuery
{
	string id, topic, text, crossFile;
};

static string baseName(const string &path)
{
	std::size_t p = path.find_last_of('/');
	return p == string::npos ? path : path.substr(p + 1);
}

int main(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Error);
	if(argc < 4)
	{
		cout<<"Usage: "<<args[0]<<" <brainfile> <queries.tsv> <groundtruth.tsv>"<<endl;
		return 1;
	}

	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in))
		{
			cout<<"Could not load "<<args[1]<<endl;
			return 1;
		}
	}
	const WordContainer &wc = brain.getWc();
	const auto &docs = brain.getDocuments();

	RetrievalIndex index;
	index.build(brain);
	NextWordPredictor predictor(brain);
	predictor.buildIndex();
	const VectorSpace &space = predictor.getSpace();
	const std::size_t levels = predictor.levelCount();

	vector<string> fileOf(docs.size());
	for(std::size_t d = 0; d < docs.size(); ++d)fileOf[d] = baseName(brain.getSc()[docs[d].source]);

	vector<TestQuery> queries;
	{
		std::ifstream in(args[2]);
		string line;
		while(std::getline(in, line))
		{
			std::stringstream ss(line);
			TestQuery q;
			std::getline(ss, q.id, '\t');
			std::getline(ss, q.topic, '\t');
			std::getline(ss, q.text, '\t');
			std::getline(ss, q.crossFile, '\t');
			if(!q.text.empty())queries.push_back(q);
		}
	}

	std::map<string, vector<WordIndex>> topicWords;
	{
		std::ifstream in(args[3]);
		string line;
		while(std::getline(in, line))
		{
			std::size_t tab = line.find('\t');
			if(tab == string::npos)continue;
			WordIndex w = wc.getExistingIndex(line.substr(0, tab));
			if(w == wc.getEmptyWordIndex())continue;
			std::stringstream ss(line.substr(tab + 1));
			string t;
			while(std::getline(ss, t, ','))topicWords[t].push_back(w);
		}
	}

	cout<<"Brain: "<<docs.size()<<" paragraphs, levels:";
	for(std::size_t l = 0; l < levels; ++l)cout<<" L"<<(l + 1)<<"="<<brain.getBrainLevels()[l].getAllClusters().size();
	cout<<"; "<<queries.size()<<" queries"<<endl<<endl;

	auto queryWords = [&](const string &text)
	{
		vector<WordIndex> r;
		for(const string &t : tokenizeText(text))
		{
			WordIndex w = wc.getExistingIndex(t);
			if(w != wc.getEmptyWordIndex() && RetrievalIndex::isIndexable(t))r.push_back(w);
		}
		return r;
	};

	typedef std::function<vector<std::pair<std::size_t,double>>(WordIndex, std::size_t)> NeighborFn;
	auto expand = [&](const TestQuery &q, std::size_t k, double a, const NeighborFn &neighbors)
	{
		Query query = index.queryOf(tokenizeText(q.text));
		Query original = query;
		for(WordIndex w : queryWords(q.text))
		{
			if(index.idf(index.termOf(w)) < 1.0)continue;
			for(const auto &nb : neighbors(w, k))
			{
				std::uint32_t t = index.termOf(WordIndex(nb.first));
				if(t == UINT32_MAX || original.count(t) || !RetrievalIndex::isIndexable(wc[WordIndex(nb.first)]))continue;
				query[t] = std::max(query[t], a * nb.second);
			}
		}
		return query;
	};
	NeighborFn ppmiNeighbors = [&](WordIndex w, std::size_t k){ return space.neighbors(w, k); };
	auto clusterNeighbors = [&](int level) -> NeighborFn
	{
		return [&, level](WordIndex w, std::size_t k)
		{
			NextWordPredictor::Options o;
			o.source = NextWordPredictor::Clusters;
			o.neighborCount = k;
			if(level >= 0){ o.levelWeights.assign(levels, 0.0); o.levelWeights[level] = 1.0; }
			return predictor.neighbors(w, o);
		};
	};

	auto textVector = [&](const vector<WordIndex> &words, const std::function<SparseVector(WordIndex)> &vec)
	{
		SparseVector v;
		for(WordIndex w : words)
		{
			double weight = index.idf(index.termOf(w));
			if(weight < 1.0)continue;
			for(const auto &kv : vec(w))v[kv.first] += weight * kv.second;
		}
		double n = 0;
		for(auto &kv : v)n += kv.second * kv.second;
		n = std::sqrt(n);
		if(n > 0)for(auto &kv : v)kv.second /= n;
		return v;
	};
	auto ppmiVector = [&](WordIndex w){ SparseVector v; for(const auto &e : space.vectorOf(w))v[e.dimension] = e.value; return v; };
	auto clusterVector = [&](WordIndex w)
	{
		SparseVector v;
		for(std::size_t l = 0; l < levels; ++l)for(const auto &e : predictor.clusterVector(l, w))v[(static_cast<std::uint64_t>(l) << 40) | e.first] += e.second;
		return v;
	};
	auto buildVectorIndex = [&](const std::function<SparseVector(WordIndex)> &vec)
	{
		std::unordered_map<std::uint64_t, vector<std::pair<std::uint32_t, float>>> inverted;
		const auto &tokens = brain.getDocumentTokens();
		for(std::size_t d = 0; d < docs.size(); ++d)
		{
			vector<WordIndex> words;
			for(std::uint64_t i = docs[d].offset; i < docs[d].offset + docs[d].length; ++i)
				if(RetrievalIndex::isIndexable(wc[WordIndex(tokens[i])]))words.push_back(WordIndex(tokens[i]));
			for(const auto &kv : textVector(words, vec))inverted[kv.first].push_back({static_cast<std::uint32_t>(d), static_cast<float>(kv.second)});
		}
		return inverted;
	};
	auto ppmiIndex = buildVectorIndex(ppmiVector);
	auto clusterIndex = buildVectorIndex(clusterVector);
	auto vectorScores = [&](const std::unordered_map<std::uint64_t, vector<std::pair<std::uint32_t, float>>> &vi, const SparseVector &q)
	{
		std::unordered_map<std::uint32_t, double> scores;
		for(const auto &kv : q)
		{
			auto it = vi.find(kv.first);
			if(it == vi.end())continue;
			for(const auto &e : it->second)scores[e.first] += kv.second * e.second;
		}
		return scores;
	};
	auto hybrid = [&](const TestQuery &q, const std::unordered_map<std::uint64_t, vector<std::pair<std::uint32_t, float>>> &vi,
		const std::function<SparseVector(WordIndex)> &vec, double lambda)
	{
		std::unordered_map<std::uint32_t, double> scores;
		if(lambda < 1000)
		{
			vector<RetrievalIndex::Hit> bm = index.search(index.queryOf(tokenizeText(q.text)), 1000);
			double best = bm.empty() ? 1.0 : bm[0].score;
			for(const auto &h : bm)scores[h.document] += h.score / best;
		}
		for(const auto &s : vectorScores(vi, textVector(queryWords(q.text), vec)))scores[s.first] += std::min(lambda, 1.0) * s.second;
		return RetrievalIndex::topK(scores, 1000);
	};

	// routing: articles scored by clusters (sources of the clusters of the query words) or raw word counts
	auto route = [&](const TestQuery &q, bool clusters, std::size_t r)
	{
		std::unordered_map<std::size_t, double> sourceScores;
		for(WordIndex w : queryWords(q.text))
		{
			double weight = index.idf(index.termOf(w));
			if(clusters)
			{
				for(std::size_t l = 0; l < levels; ++l)
				{
					const auto &cl = brain.getBrainLevels()[l].getAllClusters();
					for(const auto &e : predictor.clusterVector(l, w))
					{
						auto &sources = brain.getCc()[cl[e.first]]->getSources();
						double total = 0;
						for(const Source &s : sources)total += s.frequency;
						for(const Source &s : sources)sourceScores[s.source.id] += weight * e.second * s.frequency / total;
					}
				}
			}
			else
			{
				auto it = brain.getWordDocuments().find(w.id);
				if(it == brain.getWordDocuments().end())continue;
				double total = 0;
				for(const auto &dc : it->second)total += dc.second;
				for(const auto &dc : it->second)sourceScores[docs[dc.first].source.id] += weight * dc.second / total;
			}
		}
		vector<std::pair<double, std::size_t>> ranked;
		for(auto &kv : sourceScores)ranked.push_back({kv.second, kv.first});
		std::sort(ranked.begin(), ranked.end(), [](const auto &x, const auto &y){ return x.first > y.first || (x.first == y.first && x.second < y.second); });
		std::set<std::size_t> allowedSources;
		for(std::size_t i = 0; i < std::min(r, ranked.size()); ++i)allowedSources.insert(ranked[i].second);
		vector<bool> allowed(docs.size(), false);
		for(std::size_t d = 0; d < docs.size(); ++d)allowed[d] = allowedSources.count(docs[d].source.id) > 0;
		// inside the chosen articles: BM25 first, then fill with the remaining paragraphs of these articles
		// inside the chosen articles: BM25 first, then the remaining paragraphs of these articles, then nothing (random order)
		vector<RetrievalIndex::Hit> hits = index.search(index.queryOf(tokenizeText(q.text)), 1000, allowed);
		std::set<std::uint32_t> seen;
		for(const auto &h : hits)seen.insert(h.document);
		for(std::size_t d = 0; d < docs.size(); ++d)
			if(allowed[d] && !seen.count(static_cast<std::uint32_t>(d)))hits.push_back({static_cast<std::uint32_t>(d), 0.0});
		return hits;
	};

	typedef std::function<vector<RetrievalIndex::Hit>(const TestQuery&)> Method;
	vector<std::pair<string, Method>> methods;
	methods.push_back({"bm25", [&](const TestQuery &q){ return index.search(index.queryOf(tokenizeText(q.text)), 1000); }});
	for(double a : {0.1, 0.3})
	{
		std::stringstream name;
		name<<"ORACLE expansion(a="<<a<<")";
		methods.push_back({name.str(), [&, a](const TestQuery &q)
		{
			Query query = index.queryOf(tokenizeText(q.text));
			Query original = query;
			for(WordIndex w : topicWords[q.topic])
			{
				std::uint32_t t = index.termOf(w);
				if(t != UINT32_MAX && !original.count(t))query[t] = std::max(query[t], a);
			}
			return index.search(query, 1000);
		}});
	}
	for(std::size_t k : {3, 10, 30})
	{
		std::stringstream name;
		name<<"bm25+ppmi(k="<<k<<",a=0.3)";
		methods.push_back({name.str(), [&, k](const TestQuery &q){ return index.search(expand(q, k, 0.3, ppmiNeighbors), 1000); }});
	}
	for(int level = -1; level < static_cast<int>(levels); ++level)
	{
		if(level >= 0 && brain.getBrainLevels()[level].getAllClusters().empty())continue;
		for(std::size_t k : {3, 10, 30})
		{
			std::stringstream name;
			name<<"bm25+cluster "<<(level < 0 ? string("all") : "L" + std::to_string(level + 1))<<"(k="<<k<<",a=0.3)";
			NeighborFn nb = clusterNeighbors(level);
			methods.push_back({name.str(), [&, k, nb](const TestQuery &q){ return index.search(expand(q, k, 0.3, nb), 1000); }});
		}
	}
	for(double lambda : {0.3, 1.0, 1e9})
	{
		string suffix = lambda > 1000 ? "only" : (lambda < 0.5 ? "+bm25(l=0.3)" : "+bm25(l=1)");
		methods.push_back({"vec ppmi " + suffix, [&, lambda](const TestQuery &q){ return hybrid(q, ppmiIndex, ppmiVector, lambda); }});
		methods.push_back({"vec cluster " + suffix, [&, lambda](const TestQuery &q){ return hybrid(q, clusterIndex, clusterVector, lambda); }});
	}
	for(std::size_t r : {2, 3})
	{
		methods.push_back({"route cluster(R=" + std::to_string(r) + ")", [&, r](const TestQuery &q){ return route(q, true, r); }});
		methods.push_back({"route words(R=" + std::to_string(r) + ")", [&, r](const TestQuery &q){ return route(q, false, r); }});
	}

	// paragraphs that contain a query word
	const auto &tokens = brain.getDocumentTokens();
	auto containsQueryWord = [&](std::size_t d, const std::set<std::uint32_t> &terms)
	{
		for(std::uint64_t i = docs[d].offset; i < docs[d].offset + docs[d].length; ++i)
			if(terms.count(index.termOf(WordIndex(tokens[i]))))return true;
		return false;
	};

	cout<<std::left<<std::setw(36)<<"method"<<std::right<<std::setw(10)<<"topic@20"<<std::setw(12)<<"concept@20"<<std::setw(9)<<"chance"<<std::setw(10)<<"cross@20"<<std::setw(12)<<"vs bm25"<<endl;
	vector<double> bm25Cross;
	for(auto &m : methods)
	{
		double topic = 0, concept = 0, chance = 0, cross = 0;
		vector<double> crossPerQuery;
		for(const TestQuery &q : queries)
		{
			std::set<std::uint32_t> terms;
			for(WordIndex w : queryWords(q.text))terms.insert(index.termOf(w));

			vector<RetrievalIndex::Hit> hits = m.second(q);
			// complete the ranking with the unscored paragraphs in a fixed pseudo-random order
			std::set<std::uint32_t> ranked;
			for(const auto &h : hits)ranked.insert(h.document);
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
			for(const auto &r : rest)hits.push_back({r.second, 0.0});

			double t = 0, c = 0, x = 0, taken = 0, disjointTotal = 0, disjointTopic = 0;
			for(std::size_t i = 0; i < hits.size(); ++i)
			{
				const string &file = fileOf[hits[i].document];
				bool isTopic = file.rfind(q.topic + "_", 0) == 0;
				if(i < 20 && isTopic)t += 1;
				if(containsQueryWord(hits[i].document, terms))continue;
				disjointTotal += 1;
				if(isTopic)disjointTopic += 1;
				if(taken < 20)
				{
					taken += 1;
					if(isTopic)c += 1;
					if(file == q.crossFile)x += 1;
				}
			}
			topic += t / 20.0;
			concept += taken > 0 ? c / taken : 0.0;
			chance += disjointTotal > 0 ? disjointTopic / disjointTotal : 0.0;
			cross += taken > 0 ? x / taken : 0.0;
			crossPerQuery.push_back(c);
		}
		if(m.first == "bm25")bm25Cross = crossPerQuery;
		std::size_t better = 0, worse = 0;
		for(std::size_t i = 0; i < crossPerQuery.size() && i < bm25Cross.size(); ++i)
		{
			if(crossPerQuery[i] > bm25Cross[i])++better;
			else if(crossPerQuery[i] < bm25Cross[i])++worse;
		}
		cout<<std::left<<std::setw(36)<<m.first<<std::right<<std::fixed<<std::setprecision(3)
			<<std::setw(10)<<topic / queries.size()<<std::setw(12)<<concept / queries.size()<<std::setw(9)<<chance / queries.size()<<std::setw(10)<<cross / queries.size()
			<<std::setw(7)<<better<<"/"<<std::left<<worse<<std::right<<endl;
	}
	return 0;
}
