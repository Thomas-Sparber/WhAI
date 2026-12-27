// Search with provenance: a text in, the best matching sources (e.g. diseases) and the exact passages out.
//
// Usage: ./whai_search <brainfile> "<text>" [--sources sources.tsv] [--method clusters|words|bm25] [--routes R]
//                      [--passages N] [--group]
//
//   --method clusters  the clusters of all brain levels vote for their sources (default; "route cluster" of eval_retrieval)
//            words     control without clusters: the paragraph counts of the query words vote for their sources
//            bm25      plain BM25 over all paragraphs, sources ranked by their best paragraph
//   --routes R         passages are searched (BM25) inside the R best sources (default 3)
//   --passages N       number of passages shown (default 15)
//   --sources file     sources.tsv of "whai crawl-list": shows the URL and the title of every source
//   --group            sources named <group>__<x>.txt are grouped (e.g. asthma__wikipedia + asthma__medlineplus)
//
// Every passage is shown with its source file, its paragraph number in the source and the URL.
#include <nextwordpredictor.hpp>
#include <retrieval.hpp>

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

using std::string;
using std::vector;

static string baseName(const string &path)
{
	std::size_t s = path.find_last_of('/');
	return s == string::npos ? path : path.substr(s + 1);
}

int main(int argc, char *args[])
{
	if(argc < 3)
	{
		std::cout<<"Usage: "<<args[0]<<" <brainfile> \"<text>\" [--sources sources.tsv] [--method clusters|words|bm25] [--routes R] [--passages N] [--group]"<<std::endl;
		return 1;
	}
	Logger::setLogLevel(Logger::Error);
	const string text(args[2]);
	string method = "clusters", sourcesFile;
	std::size_t routes = 3, passages = 15;
	bool group = false;
	for(int i = 3; i < argc; ++i)
	{
		const string a(args[i]);
		if(a == "--sources" && i + 1 < argc)sourcesFile = args[++i];
		else if(a == "--method" && i + 1 < argc)method = args[++i];
		else if(a == "--routes" && i + 1 < argc)routes = static_cast<std::size_t>(atoi(args[++i]));
		else if(a == "--passages" && i + 1 < argc)passages = static_cast<std::size_t>(atoi(args[++i]));
		else if(a == "--group")group = true;
		else { std::cout<<"Unknown option "<<a<<std::endl; return 1; }
	}
	if(method != "clusters" && method != "words" && method != "bm25"){ std::cout<<"Unknown method "<<method<<std::endl; return 1; }

	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in)){ std::cout<<"Could not load "<<args[1]<<std::endl; return 1; }
	}
	// file -> (url, title) from crawl-list
	std::map<string, std::pair<string, string>> info;
	if(!sourcesFile.empty())
	{
		std::ifstream in(sourcesFile);
		string line;
		std::getline(in, line);
		while(std::getline(in, line))
		{
			vector<string> f;
			std::stringstream ss(line);
			string x;
			while(std::getline(ss, x, '\t'))f.push_back(x);
			if(f.size() >= 7)info[f[0]] = {f[1], f[6]};
		}
	}

	RetrievalIndex index;
	index.build(brain);
	NextWordPredictor predictor(brain);
	if(method == "clusters")predictor.buildIndex();
	const auto &docs = brain.getDocuments();
	const auto &wc = brain.getWc();

	// the same query words as eval_retrieval (indexable tokens, all case variants of a term)
	std::unordered_map<std::uint32_t, vector<WordIndex>> wordsOfTerm;
	for(std::size_t w = 1; w < wc.getWords().size(); ++w)
	{
		std::uint32_t t = index.termOf(WordIndex(w));
		if(t != UINT32_MAX)wordsOfTerm[t].push_back(WordIndex(w));
	}
	vector<WordIndex> queryWords;
	for(const string &tok : tokenizeText(text))
	{
		if(!RetrievalIndex::isIndexable(tok))continue;
		std::uint32_t t = index.termOf(tok);
		if(t != UINT32_MAX)for(WordIndex w : wordsOfTerm[t])queryWords.push_back(w);
	}

	std::unordered_map<std::size_t, double> sourceScores;
	if(method == "clusters")
	{
		const auto &levels = brain.getBrainLevels();
		for(WordIndex w : queryWords)
		{
			const double weight = index.idf(index.termOf(w));
			for(std::size_t l = 0; l < predictor.levelCount(); ++l)
			{
				const auto &clusters = levels[l].getAllClusters();
				for(const auto &e : predictor.clusterVector(l, w))
				{
					auto &sources = brain.getCc()[clusters[e.first]]->getSources();
					double total = 0;
					for(const Source &s : sources)total += s.frequency;
					for(const Source &s : sources)sourceScores[s.source.id] += weight * e.second * s.frequency / total;
				}
			}
		}
	}
	else if(method == "words")
	{
		const auto &wordDocs = brain.getWordDocuments();
		for(WordIndex w : queryWords)
		{
			const double weight = index.idf(index.termOf(w));
			auto it = wordDocs.find(w.id);
			if(it == wordDocs.end())continue;
			double total = 0;
			for(const auto &dc : it->second)total += dc.second;
			for(const auto &dc : it->second)sourceScores[docs[dc.first].source.id] += weight * dc.second / total;
		}
	}

	const auto query = index.queryOf(tokenizeText(text));
	vector<RetrievalIndex::Hit> hits;
	vector<std::pair<double, std::size_t>> ranked; // (score, source id)
	if(method == "bm25")
	{
		hits = index.search(query, 1000);
		std::map<std::size_t, double> best;
		for(const auto &h : hits)
		{
			const std::size_t s = docs[h.document].source.id;
			if(best.count(s) == 0)best[s] = h.score;
		}
		for(const auto &kv : best)ranked.push_back({kv.second, kv.first});
	}
	else for(const auto &kv : sourceScores)ranked.push_back({kv.second, kv.first});
	std::sort(ranked.begin(), ranked.end(), [](const auto &x, const auto &y){ return x.first > y.first || (x.first == y.first && x.second < y.second); });
	if(method != "bm25")
	{
		std::set<std::size_t> allowedSources;
		for(std::size_t i = 0; i < std::min(routes, ranked.size()); ++i)allowedSources.insert(ranked[i].second);
		vector<bool> allowed(docs.size(), false);
		for(std::size_t d = 0; d < docs.size(); ++d)allowed[d] = allowedSources.count(docs[d].source.id) > 0;
		hits = index.search(query, passages, allowed);
	}

	auto label = [&](std::size_t source)
	{
		const string file = baseName(brain.getSc()[SourceIndex(source)]);
		return file;
	};
	auto groupOf = [](const string &file)
	{
		const std::size_t p = file.find("__");
		return p == string::npos ? file : file.substr(0, p);
	};

	std::cout<<"Query: "<<text<<"\nMethod: "<<method<<(method != "bm25" ? ", passages from the " + std::to_string(routes) + " best sources" : string())<<"\n\n";
	std::cout<<(group ? "Best matches (grouped):\n" : "Best sources:\n");
	std::vector<string> shownGroups;
	for(std::size_t i = 0; i < ranked.size() && shownGroups.size() < 10; ++i)
	{
		const string file = label(ranked[i].second);
		const string key = group ? groupOf(file) : file;
		if(std::find(shownGroups.begin(), shownGroups.end(), key) != shownGroups.end())continue;
		shownGroups.push_back(key);
		std::cout<<std::setw(3)<<shownGroups.size()<<". "<<key;
		if(!group && info.count(file))std::cout<<"  "<<info[file].first;
		std::cout<<"\n";
	}

	// paragraph number of a document inside its source
	std::map<std::size_t, std::size_t> paragraphNumber;
	{
		std::map<std::size_t, std::size_t> counter;
		for(std::size_t d = 0; d < docs.size(); ++d)paragraphNumber[d] = ++counter[docs[d].source.id];
	}
	// the original text of a passage: the n-th paragraph of the source file that "whai train-corpus" trained
	// (same filter: longer than 100 characters and containing a '.'); token reconstruction is the fallback
	std::map<string, vector<string>> fileParagraphs;
	auto originalText = [&](const string &path, std::size_t number) -> string
	{
		auto it = fileParagraphs.find(path);
		if(it == fileParagraphs.end())
		{
			vector<string> kept;
			std::ifstream in(path);
			string line;
			while(std::getline(in, line))if(line.length() > 100 && line.find('.') != string::npos)kept.push_back(line);
			it = fileParagraphs.emplace(path, kept).first;
		}
		return number >= 1 && number <= it->second.size() ? it->second[number - 1] : string();
	};

	std::cout<<"\nPassages:\n";
	const auto &tokens = brain.getDocumentTokens();
	for(std::size_t i = 0; i < hits.size() && i < passages; ++i)
	{
		const auto &d = docs[hits[i].document];
		const string path = brain.getSc()[d.source];
		const string file = label(d.source.id);
		const std::size_t number = paragraphNumber[hits[i].document];
		string passage = originalText(path, number);
		if(passage.empty())
		{
			for(std::uint64_t t = d.offset; t < d.offset + d.length; ++t)
			{
				if(!passage.empty())passage += ' ';
				passage += wc[WordIndex(tokens[t])];
			}
		}
		if(passage.size() > 400)passage = passage.substr(0, 397) + "...";
		std::cout<<"\n["<<i + 1<<"] "<<file<<", paragraph "<<number;
		if(info.count(file))std::cout<<"  "<<info[file].first;
		std::cout<<"\n    "<<passage<<"\n";
	}
	return 0;
}
