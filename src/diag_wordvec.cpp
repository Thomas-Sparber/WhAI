// Diagnosis of word vectors over clusters (the vectors of demo_brainlevels / README section 1.5).
//
// Usage: ./diag_wordvec <brainfile> <word1> <word2> [<word3> ...] [--neighbors k]
//
// For the first word against every other word:
//   - cosine of the cluster vectors (one dimension per cluster of all levels, value = frequency x percentage of the
//     word in the cluster content) and its decomposition: the clusters that carry the dot product
//   - raw co-occurrence weight in the +-5 window of the exact statistics (Brain::getCooccurrences) and PPMI cosine
// For all words seen at least 3 times: hubness of the cluster vectors and of PPMI: N_k = how often a word is among the
// k nearest neighbours of the other words (k = 5 by default), and the rank of the first word in that list.
// Also prints the share of the first word's vector mass that lies in clusters whose content is dominated by
// function tokens (the 1-character tokens and the 30 most frequent words make up more than half of the content weight).
#include <brain.hpp>
#include <vectorspace.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>

using std::string;
using std::vector;

typedef std::map<std::uint32_t, double> Sparse;

static double norm(const Sparse &v){ double n = 0; for(const auto &e : v)n += e.second * e.second; return std::sqrt(n); }
static double dot(const Sparse &a, const Sparse &b)
{
	double d = 0;
	for(const auto &e : a){ auto it = b.find(e.first); if(it != b.end())d += e.second * it->second; }
	return d;
}

int main(int argc, char *args[])
{
	if(argc < 4){ std::cerr<<"usage: diag_wordvec <brainfile> <word1> <word2> [...] [--neighbors k]"<<std::endl; return 1; }
	Logger::setLogLevel(Logger::Error);
	vector<string> words;
	std::size_t k = 5;
	bool matrix = false;
	for(int i = 2; i < argc; ++i)
	{
		const string a(args[i]);
		if(a == "--neighbors" && i + 1 < argc)k = static_cast<std::size_t>(atoi(args[++i]));
		else if(a == "--matrix")matrix = true;
		else words.push_back(a);
	}
	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in)){ std::cerr<<"Could not load "<<args[1]<<std::endl; return 1; }
	}
	const WordContainer &wc = brain.getWc();
	const ClusterContainer &cc = brain.getCc();

	// cluster dimensions
	struct Dim { std::size_t level; ClusterIndex c; };
	vector<Dim> dims;
	vector<Sparse> vec(wc.getWords().size());
	for(std::size_t l = 0; l < brain.getBrainLevels().size(); ++l)
		for(ClusterIndex c : brain.getBrainLevels()[l].getAllClusters())
		{
			const std::uint32_t d = static_cast<std::uint32_t>(dims.size());
			dims.push_back({l, c});
			for(const ConnectedWord &cw : cc[c]->getContent())if(cw.word.id < vec.size())vec[cw.word.id][d] += cw.frequency * cw.percentage;
		}

	// function tokens: 1-character tokens and the 30 most frequent words
	vector<std::pair<double, std::size_t>> freq;
	for(std::size_t w = 1; w < wc.getWords().size(); ++w)freq.push_back({brain.getWordFrequency(WordIndex(w)), w});
	std::sort(freq.rbegin(), freq.rend());
	std::set<std::size_t> functionTokens;
	for(std::size_t i = 0; i < freq.size() && i < 30; ++i)functionTokens.insert(freq[i].second);
	for(std::size_t w = 1; w < wc.getWords().size(); ++w)if(wc[WordIndex(w)].size() == 1)functionTokens.insert(w);
	vector<double> functionShare(dims.size(), 0.0);
	for(std::size_t d = 0; d < dims.size(); ++d)
	{
		double total = 0, fn = 0;
		for(const ConnectedWord &cw : cc[dims[d].c]->getContent()){ double x = cw.frequency * cw.percentage; total += x; if(functionTokens.count(cw.word.id))fn += x; }
		functionShare[d] = total > 0 ? fn / total : 0;
	}

	VectorSpace space;
	space.build(brain);
	const auto &cooc = brain.getCooccurrences();

	auto id = [&](const string &w){ return wc.getExistingIndex(w); };
	if(matrix)
	{
		// all pairs of the listed words: cluster cosine and PPMI cosine (tab separated)
		std::cout<<"word1\tword2\tcluster_cosine\tppmi_cosine\n";
		for(std::size_t i = 0; i < words.size(); ++i)for(std::size_t j = i + 1; j < words.size(); ++j)
		{
			const WordIndex x = id(words[i]), y = id(words[j]);
			if(x == wc.getEmptyWordIndex() || y == wc.getEmptyWordIndex())continue;
			const double nx = norm(vec[x.id]), ny = norm(vec[y.id]);
			std::cout<<words[i]<<"\t"<<words[j]<<"\t"<<((nx > 0 && ny > 0) ? dot(vec[x.id], vec[y.id]) / (nx * ny) : 0.0)<<"\t"<<space.cosine(x, y)<<"\n";
		}
		return 0;
	}
	const WordIndex a = id(words[0]);
	if(a == wc.getEmptyWordIndex()){ std::cerr<<"unknown word "<<words[0]<<std::endl; return 1; }
	std::cout<<"brain: "<<dims.size()<<" clusters; function tokens: 1-character tokens + 30 most frequent words\n";
	double fnMass = 0, mass = 0;
	for(const auto &e : vec[a.id]){ mass += e.second * e.second; if(functionShare[e.first] > 0.5)fnMass += e.second * e.second; }
	std::cout<<"'"<<words[0]<<"': "<<vec[a.id].size()<<" clusters contain it; share of its squared vector mass in clusters whose content is >50% function tokens: "
		<<std::fixed<<std::setprecision(3)<<(mass > 0 ? fnMass / mass : 0)<<"\n\n";

	for(std::size_t i = 1; i < words.size(); ++i)
	{
		const WordIndex b = id(words[i]);
		if(b == wc.getEmptyWordIndex()){ std::cout<<words[i]<<": unknown\n"; continue; }
		const double na = norm(vec[a.id]), nb = norm(vec[b.id]);
		const double cosC = (na > 0 && nb > 0) ? dot(vec[a.id], vec[b.id]) / (na * nb) : 0;
		double co = 0;
		auto it = cooc.find(a.id);
		if(it != cooc.end()){ auto jt = it->second.find(b.id); if(jt != it->second.end())co = jt->second; }
		std::cout<<"== "<<words[0]<<" ~ "<<words[i]<<": cluster cosine "<<cosC<<", PPMI cosine "<<space.cosine(a, b)
			<<", co-occurrence weight (+-5) "<<co<<", |"<<words[0]<<"| = "<<na<<", |"<<words[i]<<"| = "<<nb
			<<", clusters containing "<<words[i]<<": "<<vec[b.id].size()<<"\n";
		// decomposition of the dot product
		vector<std::pair<double, std::uint32_t>> parts;
		for(const auto &e : vec[a.id]){ auto jt = vec[b.id].find(e.first); if(jt != vec[b.id].end())parts.push_back({e.second * jt->second / (na * nb), e.first}); }
		std::sort(parts.rbegin(), parts.rend());
		for(std::size_t p = 0; p < parts.size() && p < 6; ++p)
		{
			Cluster &c = *cc[dims[parts[p].second].c];
			string sig;
			for(WordIndex w : c.getSignature())sig += wc[w] + " ";
			std::cout<<"   +"<<parts[p].first<<"  L"<<dims[parts[p].second].level<<" ["<<sig<<"] "<<c.getSources().size()<<" sources, "
				<<words[0]<<" "<<vec[a.id][parts[p].second]<<", "<<words[i]<<" "<<vec[b.id][parts[p].second]<<", function share "<<functionShare[parts[p].second]<<"\n";
		}
		// the strongest dimensions of b where a is missing
		vector<std::pair<double, std::uint32_t>> missing;
		for(const auto &e : vec[b.id])if(!vec[a.id].count(e.first))missing.push_back({e.second, e.first});
		std::sort(missing.rbegin(), missing.rend());
		for(std::size_t p = 0; p < missing.size() && p < 3; ++p)
		{
			Cluster &c = *cc[dims[missing[p].second].c];
			string sig;
			for(WordIndex w : c.getSignature())sig += wc[w] + " ";
			std::cout<<"   (only "<<words[i]<<") "<<missing[p].first<<"  L"<<dims[missing[p].second].level<<" ["<<sig<<"]\n";
		}
	}

	// hubness: N_k over all words seen >= 3 times
	vector<std::size_t> vocab;
	for(std::size_t w = 1; w < wc.getWords().size(); ++w)if(brain.getWordFrequency(WordIndex(w)) >= 3)vocab.push_back(w);
	for(const string kind : {"clusters", "ppmi"})
	{
		std::map<std::size_t, std::size_t> nk;
		for(std::size_t x : vocab)
		{
			vector<std::pair<double, std::size_t>> sims;
			const double nx = norm(vec[x]);
			for(std::size_t y : vocab)
			{
				if(y == x)continue;
				double s;
				if(kind == string("clusters")){ const double ny = norm(vec[y]); s = (nx > 0 && ny > 0) ? dot(vec[x], vec[y]) / (nx * ny) : 0; }
				else s = space.cosine(WordIndex(x), WordIndex(y));
				sims.push_back({s, y});
			}
			std::partial_sort(sims.begin(), sims.begin() + std::min(k, sims.size()), sims.end(), [](const auto &p, const auto &q){ return p.first > q.first || (p.first == q.first && p.second < q.second); });
			for(std::size_t i = 0; i < k && i < sims.size(); ++i)if(sims[i].first > 0)nk[sims[i].second]++;
		}
		vector<std::pair<std::size_t, std::size_t>> ranked;
		for(std::size_t x : vocab)ranked.push_back({nk[x], x});
		std::sort(ranked.rbegin(), ranked.rend());
		std::size_t rankA = 0;
		for(std::size_t i = 0; i < ranked.size(); ++i)if(ranked[i].second == a.id)rankA = i + 1;
		double mean = 0, var = 0;
		for(const auto &r : ranked)mean += r.first;
		mean /= ranked.size();
		for(const auto &r : ranked)var += (r.first - mean) * (r.first - mean);
		double skew = 0;
		const double sd = std::sqrt(var / ranked.size());
		for(const auto &r : ranked)skew += std::pow((r.first - mean) / (sd > 0 ? sd : 1), 3);
		skew /= ranked.size();
		std::cout<<"\nhubness ("<<kind<<", N_"<<k<<" over "<<vocab.size()<<" words): skewness "<<skew<<", '"<<words[0]<<"' N_k = "<<nk[a.id]
			<<" (rank "<<rankA<<"); top hubs:";
		for(std::size_t i = 0; i < 8 && i < ranked.size(); ++i)std::cout<<" "<<wc[WordIndex(ranked[i].second)]<<"("<<ranked[i].first<<")";
		std::cout<<"\n";
	}
	return 0;
}
