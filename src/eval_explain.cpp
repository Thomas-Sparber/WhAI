// Explanation benchmark: do cluster concepts make search results easier to judge?
//
// Usage: ./eval_explain <brainfile> <queries.jsonl> <outdir> [queries=60]
//
// For every sampled paraphrase query two paragraphs are explained: the right one and a hard negative (the best BM25
// hit from another article). Three kinds of explanation, all based on the same evidence plus one extra part:
//   words    shared words between query and paragraph (by idf)
//   ppmi     shared words + related word pairs (query word ~ paragraph word, PPMI cosine)
//   cluster  shared words + the strongest concept (cluster) that contains a query word and a paragraph word:
//            its main words, the number of articles it comes from, and the linking words. Concept choice and main words
//            are weighted with content weight x idf (added after a first look at examples, where plain content
//            weights showed only frequent words; the other two explanation kinds were not changed)
// The items are split over 3 judges (Latin square: every judge sees every (query, paragraph) once, the methods
// rotate), shuffled, without the method. Files: <outdir>/judge_<n>.tsv (id, query, evidence) and <outdir>/key.tsv.

#include <retrieval.hpp>
#include <vectorspace.hpp>

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>

using std::string;
using std::vector;

static string jsonField(const string &line, const string &field)
{
	string key = "\"" + field + "\"";
	std::size_t p = line.find(key);
	if(p == string::npos)return "";
	p = line.find('"', line.find(':', p + key.size()));
	string r;
	for(std::size_t i = p + 1; i < line.size(); ++i)
	{
		if(line[i] == '\\' && i + 1 < line.size()){ r += line[++i]; continue; }
		if(line[i] == '"')break;
		r += line[i];
	}
	return r;
}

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
		std::cout<<"Usage: "<<args[0]<<" <brainfile> <queries.jsonl> <outdir> [queries]"<<std::endl;
		return 1;
	}
	const std::size_t wanted = argc > 4 ? atoi(args[4]) : 60;
	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in)){ std::cout<<"Could not load "<<args[1]<<std::endl; return 1; }
	}
	const WordContainer &wc = brain.getWc();
	const auto &docs = brain.getDocuments();
	const auto &tokens = brain.getDocumentTokens();
	const auto &levels = brain.getBrainLevels();

	RetrievalIndex index;
	index.build(brain);
	VectorSpace space;
	space.build(brain);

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

	// word -> clusters (all levels >= 2) with the content weight of the word, and the main words of every cluster
	std::unordered_map<std::size_t, vector<std::pair<ClusterIndex, float>>> clustersOfWord;
	for(std::size_t l = 1; l < levels.size(); ++l)
		for(ClusterIndex c : levels[l].getAllClusters())
			for(const ConnectedWord &cw : brain.getCc()[c]->getContent())clustersOfWord[cw.word.id].push_back({c, cw.frequency * cw.percentage});

	auto content = [&](const string &s){ return RetrievalIndex::isIndexable(s) && index.idf(index.termOf(s)) >= 2.0; }; // content words: in at most ~13% of the paragraphs
	auto wordsOfText = [&](const string &text)
	{
		vector<WordIndex> r;
		std::set<std::uint32_t> seen;
		for(const string &t : tokenizeText(text))
		{
			if(!content(t))continue;
			WordIndex w = wc.getExistingIndex(t);
			if(w == wc.getEmptyWordIndex() || !seen.insert(index.termOf(w)).second)continue;
			r.push_back(w);
		}
		return r;
	};
	auto wordsOfDoc = [&](std::size_t d)
	{
		vector<WordIndex> r;
		std::set<std::uint32_t> seen;
		for(std::uint64_t i = docs[d].offset; i < docs[d].offset + docs[d].length; ++i)
		{
			WordIndex w(tokens[i]);
			if(!content(wc[w]) || !seen.insert(index.termOf(w)).second)continue;
			r.push_back(w);
		}
		return r;
	};
	auto byIdf = [&](vector<WordIndex> v)
	{
		std::sort(v.begin(), v.end(), [&](WordIndex a, WordIndex b){ return index.idf(index.termOf(a)) > index.idf(index.termOf(b)); });
		return v;
	};

	auto sharedWords = [&](const vector<WordIndex> &q, const vector<WordIndex> &p)
	{
		std::set<std::uint32_t> pt;
		for(WordIndex w : p)pt.insert(index.termOf(w));
		vector<WordIndex> shared;
		for(WordIndex w : byIdf(q))if(pt.count(index.termOf(w)))shared.push_back(w);
		string s = "Shared words: ";
		if(shared.empty())return s + "none.";
		for(std::size_t i = 0; i < shared.size() && i < 5; ++i)s += (i ? ", " : "") + wc[shared[i]];
		return s + ".";
	};
	auto ppmiPairs = [&](const vector<WordIndex> &q, const vector<WordIndex> &p)
	{
		vector<std::tuple<double, WordIndex, WordIndex>> pairs;
		std::set<std::uint32_t> qt;
		for(WordIndex w : q)qt.insert(index.termOf(w));
		for(WordIndex a : q)
			for(WordIndex b : p)
			{
				if(qt.count(index.termOf(b)))continue;
				double c = space.cosine(a, b);
				if(c >= 0.15)pairs.push_back({c, a, b});
			}
		std::sort(pairs.begin(), pairs.end(), [](const auto &x, const auto &y){ return std::get<0>(x) > std::get<0>(y); });
		string s = " Related word pairs (query ~ paragraph): ";
		if(pairs.empty())return s + "none.";
		std::set<std::size_t> used;
		std::size_t n = 0;
		for(const auto &pr : pairs)
		{
			if(used.count(std::get<2>(pr).id))continue;
			used.insert(std::get<2>(pr).id);
			std::stringstream ss;
			ss<<std::fixed<<std::setprecision(2)<<wc[std::get<1>(pr)]<<" ~ "<<wc[std::get<2>(pr)]<<" ("<<std::get<0>(pr)<<")";
			s += (n ? ", " : "") + ss.str();
			if(++n == 4)break;
		}
		return s + ".";
	};
	auto concept = [&](const vector<WordIndex> &q, const vector<WordIndex> &p)
	{
		// score every cluster by (best query word weight) * (best paragraph word weight)
		std::unordered_map<std::size_t, std::pair<double, WordIndex>> bestQ, bestP;
		for(WordIndex w : q)
		{
			auto it = clustersOfWord.find(w.id);
			if(it == clustersOfWord.end())continue;
			double idf = index.idf(index.termOf(w));
			for(const auto &e : it->second)if(e.second * idf > bestQ[e.first.id].first)bestQ[e.first.id] = {e.second * idf, w};
		}
		std::set<std::uint32_t> qt;
		for(WordIndex w : q)qt.insert(index.termOf(w));
		for(WordIndex w : p)
		{
			if(qt.count(index.termOf(w)))continue;
			auto it = clustersOfWord.find(w.id);
			if(it == clustersOfWord.end())continue;
			double idf = index.idf(index.termOf(w));
			for(const auto &e : it->second)if(bestQ.count(e.first.id) && e.second * idf > bestP[e.first.id].first)bestP[e.first.id] = {e.second * idf, w};
		}
		double best = 0;
		std::size_t bestCluster = 0;
		for(const auto &kv : bestP)
		{
			double s = kv.second.first * bestQ[kv.first].first;
			if(s > best){ best = s; bestCluster = kv.first; }
		}
		string s = " Shared concept: ";
		if(best <= 0)return s + "none.";
		const auto &cluster = brain.getCc()[ClusterIndex(bestCluster)];
		vector<std::pair<double, WordIndex>> mainWords;
		for(const ConnectedWord &cw : cluster->getContent())if(content(wc[cw.word]))mainWords.push_back({cw.frequency * cw.percentage * index.idf(index.termOf(cw.word)), cw.word});
		std::sort(mainWords.begin(), mainWords.end(), [](const auto &a, const auto &b){ return a.first > b.first; });
		s += "{";
		for(std::size_t i = 0; i < mainWords.size() && i < 8; ++i)s += (i ? ", " : "") + wc[mainWords[i].second];
		s += "} from " + std::to_string(cluster->getSources().size()) + " articles; it links the query word '" + wc[bestQ[bestCluster].second] +
			"' with the paragraph word '" + wc[bestP[bestCluster].second] + "'.";
		return s;
	};

	// sampled paraphrase queries
	struct Item { string query, file, method, evidence; std::uint32_t doc; bool relevant; };
	vector<std::pair<vector<Item>, string>> cases; // per (query, paragraph): the three explanations
	{
		std::ifstream in(args[2]);
		string line;
		vector<std::pair<string, string>> paraphrase;
		while(std::getline(in, line))if(jsonField(line, "type") == "paraphrase")paraphrase.push_back({jsonField(line, "id"), jsonField(line, "query")});
		std::size_t step = std::max<std::size_t>(1, paraphrase.size() / wanted);
		for(std::size_t i = 0; i < paraphrase.size() && cases.size() / 2 < wanted; i += step)
		{
			auto it = documentOfId.find(paraphrase[i].first);
			if(it == documentOfId.end())continue;
			const string &query = paraphrase[i].second;
			std::uint32_t target = it->second;
			std::uint32_t negative = UINT32_MAX;
			for(const auto &h : index.search(index.queryOf(tokenizeText(query)), 50))
				if(h.document != target && docs[h.document].source != docs[target].source){ negative = h.document; break; }
			if(negative == UINT32_MAX)continue;
			for(std::uint32_t d : {target, negative})
			{
				vector<WordIndex> q = wordsOfText(query), p = wordsOfDoc(d);
				string base = sharedWords(q, p);
				vector<Item> three = {
					{query, baseName(brain.getSc()[docs[d].source]), "words", base, d, d == target},
					{query, baseName(brain.getSc()[docs[d].source]), "ppmi", base + ppmiPairs(q, p), d, d == target},
					{query, baseName(brain.getSc()[docs[d].source]), "cluster", base + concept(q, p), d, d == target}};
				cases.push_back({three, paraphrase[i].first});
			}
		}
	}

	// Latin square: judge j gets method (case + j) % 3 of every case; shuffled per judge
	std::mt19937 rng(42);
	std::ofstream key(string(args[3]) + "/key.tsv");
	key<<"item\tjudge\tmethod\trelevant\tparagraph_id\tquery_id\n";
	for(int j = 0; j < 3; ++j)
	{
		vector<std::pair<string, const Item*>> list;
		for(std::size_t c = 0; c < cases.size(); ++c)
		{
			const Item &item = cases[c].first[(c + j) % 3];
			string id = "j" + std::to_string(j) + "_" + std::to_string(c);
			list.push_back({id, &item});
			key<<id<<"\t"<<j<<"\t"<<item.method<<"\t"<<(item.relevant ? 1 : 0)<<"\t"<<item.file<<"#doc"<<item.doc<<"\t"<<cases[c].second<<"\n";
		}
		std::shuffle(list.begin(), list.end(), rng);
		std::ofstream out(string(args[3]) + "/judge_" + std::to_string(j) + ".tsv");
		out<<"item\tquery\tevidence\n";
		for(const auto &e : list)out<<e.first<<"\t"<<e.second->query<<"\t"<<e.second->evidence<<"\n";
	}
	std::cout<<cases.size()<<" (query, paragraph) cases, "<<cases.size()<<" items per judge, files in "<<args[3]<<std::endl;
	return 0;
}
