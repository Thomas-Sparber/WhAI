// Retrieval benchmark: does the dreaming hierarchy help to find knowledge?
//
// Usage: ./eval_retrieval <brainfile> <queries.jsonl> [split: tune|test|all]
//        ./eval_retrieval <brainfile> <article_queries.tsv>     (article mode: A@1, A@3 = rank of the right article)
//
// The brain must have been trained with `whai train-corpus <dir>` (one document per paragraph).
// queries.jsonl lines: {"id": "<file>.txt#<paragraph index>", "type": "keyword"|"paraphrase", "query": "..."}
// Queries of paragraphs with an even position in the sample are the tuning split, odd ones the test split.
//
// Methods (all return a ranking of paragraphs):
//  bm25                        plain BM25 (lower-cased terms, no punctuation)
//  bm25+ppmi(k,a)              query expansion with the k nearest PPMI neighbors of every query word, weight a*cos
//  bm25+cluster L(k,a)         query expansion with the k nearest neighbors in the cluster space of brain level L
//  bm25+cluster all(k,a)       same with all levels combined
//  vec ppmi / vec cluster L    pure vector search: cosine of idf weighted sums of word vectors (paragraph vs query)
//  bm25+vec ...(l)             BM25 (normalized to the best hit) + l * cosine
//  route cluster(R)            the clusters vote for sources (articles), BM25 only inside the R best articles
//
// Metrics: R@1, R@10 (correct paragraph among the first 1/10), MRR@100, article@1 (first hit from the right article),
// and a paired comparison with bm25 (queries better / worse, two-sided sign test).

#include <nextwordpredictor.hpp>
#include <retrieval.hpp>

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

typedef std::unordered_map<std::uint32_t, double> Query;

struct BenchQuery
{
	string id;
	string type;
	string text;
	std::uint32_t target;    // target paragraph (paragraph mode)
	std::size_t targetSource; // target article (article mode)
	std::size_t sampleIndex;
};

// Minimal extraction of a string field from one JSON line (the benchmark files are flat objects)
static string jsonField(const string &line, const string &field)
{
	string key = "\"" + field + "\"";
	std::size_t p = line.find(key);
	if(p == string::npos)return "";
	p = line.find(':', p + key.size());
	p = line.find('"', p);
	string result;
	for(std::size_t i = p + 1; i < line.size(); ++i)
	{
		if(line[i] == '\\' && i + 1 < line.size())
		{
			char c = line[++i];
			if(c == 'n')result += '\n';
			else if(c == 'u' && i + 4 < line.size()){ result += '?'; i += 4; }
			else result += c;
		}
		else if(line[i] == '"')break;
		else result += line[i];
	}
	return result;
}

static string baseName(const string &path)
{
	std::size_t p = path.find_last_of('/');
	return p == string::npos ? path : path.substr(p + 1);
}

// Sparse vector helpers
typedef std::unordered_map<std::uint64_t, double> SparseVector;

static double normalize(SparseVector &v)
{
	double n = 0;
	for(auto &kv : v)n += kv.second * kv.second;
	n = std::sqrt(n);
	if(n > 0)for(auto &kv : v)kv.second /= n;
	return n;
}

int main(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Error);
	if(argc < 3)
	{
		cout<<"Usage: "<<args[0]<<" <brainfile> <queries.jsonl> [tune|test|all]"<<endl;
		return 1;
	}
	string split = argc > 3 ? args[3] : "test";

	auto t0 = std::chrono::steady_clock::now();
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

	cout<<"Brain: "<<docs.size()<<" paragraphs, "<<wc.getWords().size()<<" words, levels:";
	for(std::size_t l = 0; l < levels; ++l)cout<<" L"<<(l+1)<<"="<<brain.getBrainLevels()[l].getAllClusters().size();
	cout<<" clusters; index built in "<<std::fixed<<std::setprecision(1)<<std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()<<"s"<<endl;

	// paragraph id -> document
	std::map<string, std::uint32_t> documentOfId;
	{
		std::map<string, std::size_t> counter;
		for(std::size_t d = 0; d < docs.size(); ++d)
		{
			string file = baseName(brain.getSc()[docs[d].source]);
			documentOfId[file + "#" + std::to_string(counter[file]++)] = static_cast<std::uint32_t>(d);
		}
	}

	// queries: *.jsonl = paragraph mode (see above), *.tsv = article mode: <file name><TAB><query>, the target is the article
	vector<BenchQuery> queries;
	const bool articleMode = string(args[2]).size() > 4 && string(args[2]).substr(string(args[2]).size() - 4) == ".tsv";
	if(articleMode)
	{
		std::map<string, std::size_t> sourceOfFile;
		for(std::size_t d = 0; d < docs.size(); ++d)sourceOfFile[baseName(brain.getSc()[docs[d].source])] = docs[d].source.id;
		std::ifstream in(args[2]);
		string line;
		std::size_t n = 0;
		while(std::getline(in, line))
		{
			std::size_t tab = line.find('\t');
			if(tab == string::npos)continue;
			auto it = sourceOfFile.find(line.substr(0, tab));
			if(it == sourceOfFile.end())continue; // article not in this brain
			BenchQuery q;
			q.id = line.substr(0, tab) + "#q" + std::to_string(n);
			q.type = "article";
			q.text = line.substr(tab + 1);
			q.target = UINT32_MAX;
			q.targetSource = it->second;
			q.sampleIndex = n++;
			queries.push_back(q);
		}
	}
	else
	{
		std::ifstream in(args[2]);
		string line;
		std::map<string, std::size_t> sampleIndex;
		while(std::getline(in, line))
		{
			if(line.find('{') == string::npos)continue;
			BenchQuery q;
			q.id = jsonField(line, "id");
			q.type = jsonField(line, "type");
			q.text = jsonField(line, "query");
			auto it = documentOfId.find(q.id);
			if(it == documentOfId.end())
			{
				cout<<"Unknown paragraph id "<<q.id<<endl;
				continue;
			}
			q.target = it->second;
			q.targetSource = docs[q.target].source.id;
			if(sampleIndex.find(q.id) == sampleIndex.end()){ std::size_t n = sampleIndex.size(); sampleIndex[q.id] = n; }
			q.sampleIndex = sampleIndex[q.id];
			bool tune = (q.sampleIndex % 2 == 0);
			if(split == "all" || (split == "tune") == tune)queries.push_back(q);
		}
	}
	if(articleMode)cout<<queries.size()<<" article queries (all are used)"<<endl<<endl;
	else cout<<queries.size()<<" queries ("<<split<<" split)"<<endl<<endl;

	// word ids of the query tokens (all case variants of a term)
	std::unordered_map<std::uint32_t, vector<WordIndex>> wordsOfTerm;
	for(std::size_t w = 1; w < wc.getWords().size(); ++w)
	{
		std::uint32_t t = index.termOf(WordIndex(w));
		if(t != UINT32_MAX)wordsOfTerm[t].push_back(WordIndex(w));
	}
	auto queryWords = [&](const string &text)
	{
		vector<WordIndex> result;
		for(const string &tok : tokenizeText(text))
		{
			if(!RetrievalIndex::isIndexable(tok))continue;
			std::uint32_t t = index.termOf(tok);
			if(t == UINT32_MAX)continue;
			for(WordIndex w : wordsOfTerm[t])result.push_back(w);
		}
		return result;
	};

	// expansion with a neighbor function
	auto expand = [&](const string &text, std::size_t k, double a, const std::function<vector<std::pair<std::size_t,double>>(WordIndex, std::size_t)> &neighbors)
	{
		Query q = index.queryOf(tokenizeText(text));
		Query original = q;
		for(WordIndex w : queryWords(text))
		{
			double queryIdf = index.idf(index.termOf(w));
			if(queryIdf < 1.0)continue; // do not expand very common words
			for(const auto &nb : neighbors(w, k))
			{
				std::uint32_t t = index.termOf(WordIndex(nb.first));
				if(t == UINT32_MAX || original.count(t) || !RetrievalIndex::isIndexable(wc[WordIndex(nb.first)]))continue;
				q[t] = std::max(q[t], a * nb.second);
			}
		}
		return q;
	};

	auto ppmiNeighbors = [&](WordIndex w, std::size_t k){ return space.neighbors(w, k); };
	auto clusterNeighbors = [&](int level)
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

	// pure vector search: paragraph vectors as idf weighted sums of normalized word vectors
	typedef std::function<SparseVector(WordIndex)> WordVectorFn;
	auto textVector = [&](const vector<WordIndex> &words, const WordVectorFn &vec)
	{
		SparseVector v;
		for(WordIndex w : words)
		{
			double weight = index.idf(index.termOf(w));
			if(weight < 1.0)continue; // very common words (in more than ~1/3 of the paragraphs) carry no topic, same rule as for expansion
			for(const auto &kv : vec(w))v[kv.first] += weight * kv.second;
		}
		normalize(v);
		return v;
	};
	auto ppmiVector = [&](WordIndex w)
	{
		SparseVector v;
		for(const auto &e : space.vectorOf(w))v[e.dimension] = e.value;
		return v;
	};
	auto clusterVectorFn = [&](int level)
	{
		return [&, level](WordIndex w)
		{
			SparseVector v;
			for(std::size_t l = 0; l < levels; ++l)
			{
				if(level >= 0 && static_cast<int>(l) != level)continue;
				for(const auto &e : predictor.clusterVector(l, w))v[(static_cast<std::uint64_t>(l) << 40) | e.first] += e.second;
			}
			return v;
		};
	};

	struct VectorIndex
	{
		std::unordered_map<std::uint64_t, vector<std::pair<std::uint32_t, float>>> inverted; // dimension -> (paragraph, value)
	};
	auto buildVectorIndex = [&](const WordVectorFn &vec)
	{
		VectorIndex vi;
		const auto &tokens = brain.getDocumentTokens();
		for(std::size_t d = 0; d < docs.size(); ++d)
		{
			vector<WordIndex> words;
			for(std::uint64_t i = docs[d].offset; i < docs[d].offset + docs[d].length; ++i)
			{
				if(RetrievalIndex::isIndexable(wc[WordIndex(tokens[i])]))words.push_back(WordIndex(tokens[i]));
			}
			SparseVector dv = textVector(words, vec);
			for(const auto &kv : dv)vi.inverted[kv.first].push_back({static_cast<std::uint32_t>(d), static_cast<float>(kv.second)});
		}
		return vi;
	};
	auto vectorScores = [&](const VectorIndex &vi, const SparseVector &q)
	{
		std::unordered_map<std::uint32_t, double> scores;
		for(const auto &kv : q)
		{
			auto it = vi.inverted.find(kv.first);
			if(it == vi.inverted.end())continue;
			for(const auto &e : it->second)scores[e.first] += kv.second * e.second;
		}
		return scores;
	};

	// methods
	typedef std::function<vector<RetrievalIndex::Hit>(const BenchQuery&)> Method;
	vector<std::pair<string, Method>> methods;

	methods.push_back({"bm25", [&](const BenchQuery &q){ return index.search(index.queryOf(tokenizeText(q.text)), 100); }});

	vector<std::pair<std::size_t, double>> expansionGrid = {{3, 0.3}, {10, 0.3}, {10, 0.6}};
	for(auto [k, a] : expansionGrid)
	{
		std::stringstream name;
		name<<"bm25+ppmi(k="<<k<<",a="<<a<<")";
		methods.push_back({name.str(), [&, k, a](const BenchQuery &q){ return index.search(expand(q.text, k, a, ppmiNeighbors), 100); }});
	}
	for(int level = -1; level < static_cast<int>(levels); ++level)
	{
		if(level >= 0 && brain.getBrainLevels()[level].getAllClusters().empty())continue;
		for(auto [k, a] : expansionGrid)
		{
			std::stringstream name;
			name<<"bm25+cluster "<<(level < 0 ? string("all") : "L" + std::to_string(level + 1))<<"(k="<<k<<",a="<<a<<")";
			auto nb = clusterNeighbors(level);
			methods.push_back({name.str(), [&, k, a, nb](const BenchQuery &q){ return index.search(expand(q.text, k, a, nb), 100); }});
		}
	}

	// vector indices: built on demand, only one is kept in memory at a time
	std::map<string, WordVectorFn> vectorFns;
	string currentVectorIndex;
	VectorIndex vectorIndex;
	auto vectorIndexFor = [&](const string &name) -> const VectorIndex&
	{
		if(currentVectorIndex != name)
		{
			vectorIndex = VectorIndex();
			auto tVec = std::chrono::steady_clock::now();
			vectorIndex = buildVectorIndex(vectorFns[name]);
			currentVectorIndex = name;
			std::size_t entries = 0;
			for(const auto &kv : vectorIndex.inverted)entries += kv.second.size();
			std::cerr<<"vector index "<<name<<": "<<entries<<" entries, "<<std::chrono::duration<double>(std::chrono::steady_clock::now() - tVec).count()<<"s"<<std::endl;
		}
		return vectorIndex;
	};
	vectorFns["ppmi"] = ppmiVector;
	vectorFns["cluster all"] = clusterVectorFn(-1);
	for(std::size_t l = 0; l < levels; ++l)
	{
		if(!brain.getBrainLevels()[l].getAllClusters().empty())vectorFns["cluster L" + std::to_string(l + 1)] = clusterVectorFn(static_cast<int>(l));
	}

	for(auto &kv : vectorFns)
	{
		const string name = kv.first;
		methods.push_back({"vec " + name, [&, name](const BenchQuery &q)
		{
			SparseVector qv = textVector(queryWords(q.text), vectorFns[name]);
			return RetrievalIndex::topK(vectorScores(vectorIndexFor(name), qv), 100);
		}});
		for(double lambda : {0.3, 1.0})
		{
			std::stringstream mname;
			mname<<"bm25+vec "<<name<<"(l="<<lambda<<")";
			methods.push_back({mname.str(), [&, name, lambda](const BenchQuery &q)
			{
				vector<RetrievalIndex::Hit> bm = index.search(index.queryOf(tokenizeText(q.text)), 1000);
				std::unordered_map<std::uint32_t, double> scores;
				double best = bm.empty() ? 1.0 : bm[0].score;
				for(const auto &h : bm)scores[h.document] += h.score / best;
				SparseVector qv = textVector(queryWords(q.text), vectorFns[name]);
				for(const auto &s : vectorScores(vectorIndexFor(name), qv))scores[s.first] += lambda * s.second;
				return RetrievalIndex::topK(scores, 100);
			}});
		}
	}

	// routing: the clusters of all levels vote for sources, BM25 only inside the best R sources
	auto routeScores = [&](const BenchQuery &q)
	{
		std::unordered_map<std::size_t, double> sourceScores;
		const auto &brainLevels = brain.getBrainLevels();
		for(WordIndex w : queryWords(q.text))
		{
			double weight = index.idf(index.termOf(w));
			for(std::size_t l = 0; l < levels; ++l)
			{
				const auto &clusters = brainLevels[l].getAllClusters();
				for(const auto &e : predictor.clusterVector(l, w))
				{
					auto &sources = brain.getCc()[clusters[e.first]]->getSources();
					double total = 0;
					for(const Source &s : sources)total += s.frequency;
					for(const Source &s : sources)sourceScores[s.source.id] += weight * e.second * s.frequency / total;
				}
			}
		}
		return sourceScores;
	};
	// routing by sources: "cluster" = the clusters of the chosen levels vote (dreaming hierarchy),
	// "words" = control without clusters: every query word votes with its raw paragraph counts per source.
	auto routeScoresLevel = [&](const BenchQuery &q, int onlyLevel)
	{
		std::unordered_map<std::size_t, double> sourceScores;
		const auto &brainLevels = brain.getBrainLevels();
		for(WordIndex w : queryWords(q.text))
		{
			double weight = index.idf(index.termOf(w));
			for(std::size_t l = 0; l < levels; ++l)
			{
				if(onlyLevel >= 0 && static_cast<int>(l) != onlyLevel)continue;
				const auto &clusters = brainLevels[l].getAllClusters();
				for(const auto &e : predictor.clusterVector(l, w))
				{
					auto &sources = brain.getCc()[clusters[e.first]]->getSources();
					double total = 0;
					for(const Source &s : sources)total += s.frequency;
					for(const Source &s : sources)sourceScores[s.source.id] += weight * e.second * s.frequency / total;
				}
			}
		}
		return sourceScores;
	};
	auto routeScoresWords = [&](const BenchQuery &q)
	{
		std::unordered_map<std::size_t, double> sourceScores;
		const auto &wordDocs = brain.getWordDocuments();
		for(WordIndex w : queryWords(q.text))
		{
			double weight = index.idf(index.termOf(w));
			auto it = wordDocs.find(w.id);
			if(it == wordDocs.end())continue;
			double total = 0;
			for(const auto &dc : it->second)total += dc.second;
			for(const auto &dc : it->second)sourceScores[docs[dc.first].source.id] += weight * dc.second / total;
		}
		return sourceScores;
	};
	auto routed = [&](const BenchQuery &q, const std::unordered_map<std::size_t, double> &sourceScores, std::size_t r)
	{
		vector<std::pair<double, std::size_t>> ranked;
		for(auto &kv : sourceScores)ranked.push_back({kv.second, kv.first});
		std::sort(ranked.begin(), ranked.end(), [](const auto &x, const auto &y){ return x.first > y.first || (x.first == y.first && x.second < y.second); });
		std::set<std::size_t> allowedSources;
		for(std::size_t i = 0; i < std::min(r, ranked.size()); ++i)allowedSources.insert(ranked[i].second);
		vector<bool> allowed(docs.size(), false);
		for(std::size_t d = 0; d < docs.size(); ++d)allowed[d] = allowedSources.count(docs[d].source.id) > 0;
		return index.search(index.queryOf(tokenizeText(q.text)), 100, allowed);
	};
	for(std::size_t r : {1, 3, 5, 10, 20})
	{
		methods.push_back({"route cluster(R=" + std::to_string(r) + ")", [&, r](const BenchQuery &q){ return routed(q, routeScoresLevel(q, -1), r); }});
		methods.push_back({"route words(R=" + std::to_string(r) + ")", [&, r](const BenchQuery &q){ return routed(q, routeScoresWords(q), r); }});
	}
	for(std::size_t l = 0; l < levels; ++l)
	{
		if(brain.getBrainLevels()[l].getAllClusters().empty())continue;
		methods.push_back({"route cluster L" + std::to_string(l + 1) + "(R=10)", [&, l](const BenchQuery &q){ return routed(q, routeScoresLevel(q, static_cast<int>(l)), 10); }});
	}

	// optional filter: METHODS="substring1,substring2" (bm25 is always kept as reference)
	if(const char *filter = getenv("METHODS"))
	{
		vector<string> parts;
		std::stringstream ss(filter);
		string part;
		while(std::getline(ss, part, ','))parts.push_back(part);
		vector<std::pair<string, Method>> kept;
		for(auto &m : methods)
		{
			bool keep = (m.first == "bm25");
			for(const string &p : parts)if(m.first.find(p) != string::npos)keep = true;
			if(keep)kept.push_back(m);
		}
		methods.swap(kept);
	}

	// evaluation: methods outer (so that every vector index is built once), output per query type afterwards
	const vector<string> types = articleMode ? vector<string>{"article"} : vector<string>{"keyword", "paraphrase"};
	struct Result { double r1, r10, mrr, art, n, ms; vector<double> ranks; };
	vector<std::map<string, Result>> results(methods.size());
	for(std::size_t mi = 0; mi < methods.size(); ++mi)
	{
		for(const string &type : types)
		{
			Result r{0, 0, 0, 0, 0, 0, {}};
			auto start = std::chrono::steady_clock::now();
			for(const BenchQuery &q : queries)
			{
				if(q.type != type)continue;
				vector<RetrievalIndex::Hit> hits = methods[mi].second(q);
				double rank = 1000;
				if(articleMode)
				{
					// rank of the target article in the order of first appearance in the paragraph ranking
					std::set<std::size_t> seenSources;
					for(const auto &h : hits)
					{
						std::size_t s = docs[h.document].source.id;
						if(seenSources.insert(s).second && s == q.targetSource){ rank = seenSources.size(); break; }
					}
				}
				else for(std::size_t i = 0; i < hits.size(); ++i)if(hits[i].document == q.target){ rank = i + 1; break; }
				r.n += 1;
				if(rank <= 1)r.r1 += 1;
				if(rank <= (articleMode ? 3 : 10))r.r10 += 1;
				if(rank <= 100)r.mrr += 1.0 / rank;
				if(!hits.empty() && docs[hits[0].document].source.id == q.targetSource)r.art += 1;
				r.ranks.push_back(rank);
			}
			r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / std::max(1.0, r.n);
			results[mi][type] = r;
		}
	}

	// optional per query output for further analysis: PER_QUERY_OUT=<file> (method, type, query id, rank)
	if(const char *perQuery = getenv("PER_QUERY_OUT"))
	{
		std::ofstream out(perQuery);
		out<<"method\ttype\tquery\trank\n";
		for(std::size_t mi = 0; mi < methods.size(); ++mi)
			for(const string &type : types)
			{
				std::size_t n = 0;
				for(const BenchQuery &q : queries)
				{
					if(q.type != type)continue;
					out<<methods[mi].first<<"\t"<<type<<"\t"<<q.id<<"\t"<<results[mi][type].ranks[n++]<<"\n";
				}
			}
	}

	for(const string &type : types)
	{
		cout<<"=== "<<type<<" queries ==="<<endl;
		cout<<std::left<<std::setw(36)<<"method"<<std::right<<std::setw(7)<<(articleMode ? "A@1" : "R@1")<<std::setw(7)<<(articleMode ? "A@3" : "R@10")<<std::setw(7)<<"MRR"<<std::setw(8)<<"art@1"
			<<std::setw(11)<<"vs bm25"<<std::setw(8)<<"p"<<std::setw(9)<<"ms/q"<<endl;
		const vector<double> &bm25Ranks = results[0][type].ranks;
		for(std::size_t mi = 0; mi < methods.size(); ++mi)
		{
			const Result &r = results[mi][type];
			std::size_t better = 0, worse = 0;
			for(std::size_t i = 0; i < r.ranks.size() && i < bm25Ranks.size(); ++i)
			{
				if(r.ranks[i] < bm25Ranks[i])++better;
				else if(r.ranks[i] > bm25Ranks[i])++worse;
			}
			double p = 1.0;
			std::size_t trials = better + worse;
			if(trials > 0)
			{
				std::size_t extreme = std::min(better, worse);
				double sum = 0;
				for(std::size_t i = 0; i <= extreme; ++i)sum += std::exp(std::lgamma(trials + 1.0) - std::lgamma(i + 1.0) - std::lgamma(trials - i + 1.0) - trials * std::log(2.0));
				p = std::min(1.0, 2.0 * sum);
			}
			cout<<std::left<<std::setw(36)<<methods[mi].first<<std::right<<std::fixed<<std::setprecision(3)
				<<std::setw(7)<<r.r1/r.n<<std::setw(7)<<r.r10/r.n<<std::setw(7)<<r.mrr/r.n<<std::setw(8)<<r.art/r.n
				<<std::setw(5)<<better<<"/"<<std::left<<std::setw(5)<<worse<<std::right<<std::setprecision(3)<<std::setw(8)<<p
				<<std::setprecision(1)<<std::setw(9)<<r.ms<<endl;
		}
		cout<<endl;
	}

	return 0;
}
