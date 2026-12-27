// Diagnosis of source routing (the "route cluster" / "route words" methods of eval_retrieval), per query.
//
// Usage: ./diag_routing <brainfile> <queries.tsv> [--pair A.txt,B.txt] [--exact-case] [--level L] > out.tsv
//
// queries.tsv: <target file><TAB><text> (the article query format of eval_retrieval).
// For every query and both routing methods (clusters of all levels, raw words) it reports the UNGATED routing rank of
// the target source (the gate "R best sources" is applied later in the analysis), the rank of the other article of
// --pair, the BM25 rank of the target among all paragraphs and inside the R best routed sources (R = 1, 3, 5, 10, 20),
// and features of the vote: query words, words with clusters, clusters hit, sources voted, normalized entropy of the
// vote, share of the vote on the target, mean sources per hit cluster.
//   --exact-case  query tokens only match the identical word (no case variants), to test case folding
//   --level L     only clusters of level L (0-based) vote
//   --min-cluster-sources K  only clusters with at least K sources vote (simulates --min-pair-sources on any brain)
//   --source-idf  a cluster's vote is multiplied by log(N / number of its sources): broad clusters vote less
#include <nextwordpredictor.hpp>
#include <retrieval.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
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
	if(argc < 3){ std::cerr<<"usage: diag_routing <brainfile> <queries.tsv> [--pair A.txt,B.txt] [--exact-case] [--level L]"<<std::endl; return 1; }
	Logger::setLogLevel(Logger::Error);
	string pairA, pairB;
	bool exactCase = false, sourceIdf = false;
	int onlyLevel = -1;
	std::size_t minClusterSources = 0;
	for(int i = 3; i < argc; ++i)
	{
		const string a(args[i]);
		if(a == "--pair" && i + 1 < argc){ string p(args[++i]); pairA = p.substr(0, p.find(',')); pairB = p.substr(p.find(',') + 1); }
		else if(a == "--exact-case")exactCase = true;
		else if(a == "--level" && i + 1 < argc)onlyLevel = atoi(args[++i]);
		else if(a == "--source-idf")sourceIdf = true;
		else if(a == "--min-cluster-sources" && i + 1 < argc)minClusterSources = static_cast<std::size_t>(atoi(args[++i]));
	}

	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in)){ std::cerr<<"Could not load "<<args[1]<<std::endl; return 1; }
	}
	RetrievalIndex index;
	index.build(brain);
	NextWordPredictor predictor(brain);
	predictor.buildIndex();
	const auto &docs = brain.getDocuments();
	const auto &wc = brain.getWc();
	const auto &levels = brain.getBrainLevels();

	std::map<string, std::size_t> sourceOfFile;
	for(std::size_t s = 0; s < brain.getSc().getSources().size(); ++s)sourceOfFile[baseName(brain.getSc()[SourceIndex(s)])] = s;
	std::unordered_map<std::uint32_t, vector<WordIndex>> wordsOfTerm;
	for(std::size_t w = 1; w < wc.getWords().size(); ++w)
	{
		std::uint32_t t = index.termOf(WordIndex(w));
		if(t != UINT32_MAX)wordsOfTerm[t].push_back(WordIndex(w));
	}

	std::cout<<"query\ttarget\tmethod\tquery_tokens\twords_indexed\twords_with_votes\tclusters_hit\tmean_sources_per_cluster\tsources_voted\tentropy_norm\ttarget_share\troute_rank\tother_route_rank\tbm25_rank\tbm25_rank_R1\tbm25_rank_R3\tbm25_rank_R5\tbm25_rank_R10\tbm25_rank_R20\n";
	std::ifstream in(args[2]);
	string line;
	std::size_t qn = 0;
	while(std::getline(in, line))
	{
		const std::size_t tab = line.find('\t');
		if(tab == string::npos)continue;
		const string targetFile = line.substr(0, tab), text = line.substr(tab + 1);
		if(!sourceOfFile.count(targetFile))continue;
		const std::size_t target = sourceOfFile[targetFile];
		const string otherFile = targetFile == pairA ? pairB : (targetFile == pairB ? pairA : string());
		const std::size_t other = (!otherFile.empty() && sourceOfFile.count(otherFile)) ? sourceOfFile[otherFile] : SIZE_MAX;

		// query words (as eval_retrieval: indexable tokens, all case variants of the term unless --exact-case)
		vector<WordIndex> words;
		std::size_t tokens = 0, indexed = 0;
		for(const string &tok : tokenizeText(text))
		{
			++tokens;
			if(!RetrievalIndex::isIndexable(tok))continue;
			std::uint32_t t = index.termOf(tok);
			if(t == UINT32_MAX)continue;
			++indexed;
			if(exactCase){ WordIndex w = wc.getExistingIndex(tok); if(w != wc.getEmptyWordIndex())words.push_back(w); }
			else for(WordIndex w : wordsOfTerm[t])words.push_back(w);
		}
		const auto query = index.queryOf(tokenizeText(text));
		const vector<RetrievalIndex::Hit> all = index.search(query, 1000);
		auto articleRank = [&](const vector<RetrievalIndex::Hit> &hits, std::size_t source)
		{
			std::set<std::size_t> seen;
			for(const auto &h : hits){ std::size_t s = docs[h.document].source.id; if(seen.insert(s).second && s == source)return seen.size(); }
			return static_cast<std::size_t>(1000);
		};
		const std::size_t bm25Rank = articleRank(all, target);

		for(const string method : {"clusters", "words"})
		{
			std::unordered_map<std::size_t, double> score;
			std::size_t withVotes = 0, clustersHit = 0;
			double sourcesPerCluster = 0;
			for(WordIndex w : words)
			{
				const double weight = index.idf(index.termOf(w));
				bool voted = false;
				if(method == string("clusters"))
				{
					for(std::size_t l = 0; l < predictor.levelCount(); ++l)
					{
						if(onlyLevel >= 0 && static_cast<int>(l) != onlyLevel)continue;
						const auto &clusters = levels[l].getAllClusters();
						for(const auto &e : predictor.clusterVector(l, w))
						{
							auto &sources = brain.getCc()[clusters[e.first]]->getSources();
							if(sources.size() < minClusterSources)continue;
							double total = 0;
							for(const Source &s : sources)total += s.frequency;
							const double damp = sourceIdf ? std::log(static_cast<double>(brain.getSc().getSources().size()) / sources.size()) : 1.0;
							for(const Source &s : sources)score[s.source.id] += damp * weight * e.second * s.frequency / total;
							++clustersHit;
							sourcesPerCluster += sources.size();
							voted = true;
						}
					}
				}
				else
				{
					auto it = brain.getWordDocuments().find(w.id);
					if(it != brain.getWordDocuments().end())
					{
						double total = 0;
						for(const auto &dc : it->second)total += dc.second;
						for(const auto &dc : it->second)score[docs[dc.first].source.id] += weight * dc.second / total;
						voted = true;
					}
				}
				if(voted)++withVotes;
			}
			vector<std::pair<double, std::size_t>> ranked;
			double mass = 0;
			for(const auto &kv : score){ ranked.push_back({kv.second, kv.first}); mass += kv.second; }
			std::sort(ranked.begin(), ranked.end(), [](const auto &x, const auto &y){ return x.first > y.first || (x.first == y.first && x.second < y.second); });
			double entropy = 0;
			for(const auto &r : ranked)if(r.first > 0){ double p = r.first / mass; entropy -= p * std::log(p); }
			const double entropyNorm = ranked.size() > 1 ? entropy / std::log(static_cast<double>(ranked.size())) : 0.0;
			auto routeRank = [&](std::size_t source) -> std::size_t
			{
				for(std::size_t i = 0; i < ranked.size(); ++i)if(ranked[i].second == source)return i + 1;
				return 1000; // no vote at all for this source
			};
			const std::size_t rr = routeRank(target);
			const std::size_t orr = other == SIZE_MAX ? 0 : routeRank(other);
			std::cout<<qn<<"\t"<<targetFile<<"\t"<<method<<"\t"<<tokens<<"\t"<<indexed<<"\t"<<withVotes<<"\t"<<clustersHit<<"\t"
				<<(clustersHit ? sourcesPerCluster / clustersHit : 0.0)<<"\t"<<ranked.size()<<"\t"<<entropyNorm<<"\t"
				<<(mass > 0 && score.count(target) ? score[target] / mass : 0.0)<<"\t"<<rr<<"\t"<<orr<<"\t"<<bm25Rank;
			for(std::size_t R : {1, 3, 5, 10, 20})
			{
				std::set<std::size_t> allowedSources;
				for(std::size_t i = 0; i < std::min(R, ranked.size()); ++i)allowedSources.insert(ranked[i].second);
				vector<bool> allowed(docs.size(), false);
				for(std::size_t d = 0; d < docs.size(); ++d)allowed[d] = allowedSources.count(docs[d].source.id) > 0;
				std::cout<<"\t"<<articleRank(index.search(query, 100, allowed), target);
			}
			std::cout<<"\n";
		}
		++qn;
	}
	return 0;
}
