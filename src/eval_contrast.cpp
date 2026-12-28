// Contrast test: can WhAI separate opposite statements with overlapping vocabulary ("has fever" / "has no fever",
// "temperature is high" / "low") by statistics and context geometry alone, over several epochs?
//
// Usage: ./eval_contrast <brainfile> <test dir with pairs.tsv [, queries.tsv, labels.tsv]> [--seed N] [--cont A B]
//                       [--perm N] [--max-heads N]
//   --cont A B     continuation window: the tokens at +A..+B (default 3 12)
//   --perm N       permutations of the null distribution of the split test (default 50)
//   --max-occ N    at most N occurrences per head in the split test (deterministic subsample; default all)
//   --max-heads N  split test only for the heads of the test sentences and the N most frequent other heads (default all)
// Without queries.tsv / labels.tsv only the pair AUC is computed.
//
// No word lists, no part-of-speech rules, no language heuristics: every mechanism works on token positions of the
// training documents of the brain.
//
// Representations of a sentence (idf weighted sums of word vectors, normalized):
//   E0 ppmi        symmetric PPMI word vectors (window +-5)                                  epoch 0
//   E0 clusters    WhAI cluster vectors (all levels)                                          epoch 0
//   N1 / N2        null control: symmetric bootstrapping. word vector = mean of the E0 vectors of the documents that
//                  contain the word (N2: of the N1 vectors), pruned to the 300 strongest dimensions. No asymmetry, no residual.
//   E1 asym        asymmetric profiles: PPMI of the left neighbours and of the right neighbours (distance 1-2), separate
//   E1 frame       slot / frame similarity: PPMI over the frames (left token, right token) a token fills
//   E1 cont        continuation profile: PPMI of the tokens at +3..+12 (what follows), without split
//   E1 residual    continuation with residual / surprise split: for every head token, every neighbour m (distance <= 2)
//                  is a split candidate; the Jensen-Shannon divergence of the continuation with / without m is compared
//                  with a permutation null (50 shuffles, 95th percentile; labels are only exchanged within a source /
//                  article, so differences between articles / topics do not count as an effect). The best m above the null splits the head
//                  into two sub-clusters (with m / without m). A sentence uses the sub-cluster that fits it.
//   E1 all         E1 asym + E1 frame + E1 residual (blocks normalized, concatenated)
//   E2 student     E1 asym + E1 frame + student continuation: every token m that split heads in epoch 1 learns a
//                  shift delta_m = mean over the heads it split of (continuation with m - without m), leave-one-head-out
//                  (a head never sees its own data), weighted by the emergent operator strength g_m. The shift is added
//                  to the continuation of every head near m, also of heads m never split (held-out test).
// Artifact baselines: "length" (distance = difference of token counts), "token idf" (distance = idf of the changed token).
//
// Measures:
//   pair AUC   P(distance of a contrast pair > distance of a control pair), ties 0.5. 0.5 = no separation.
//              neg_insert vs ctrl_insert (with "some", the frequency-matched insert, and with "a"), neg_subst vs
//              ctrl_subst, antonym vs ctrl_synonym; negation split into seen and held-out heads.
//   retrieval  every query ranks all training documents by cosine (full ranking, no gate, no sentinel); relevant =
//              same head and same claim polarity. MRR, coverage@10 (a relevant document in the top 10), polarity
//              precision@10 among the documents with the same head.
#include <brain.hpp>
#include <vectorspace.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <functional>
#include <iostream>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <sstream>

using std::string;
using std::vector;

typedef std::map<std::uint64_t, double> Sparse;

static void normalize(Sparse &v)
{
	double n = 0;
	for(const auto &e : v)n += e.second * e.second;
	n = std::sqrt(n);
	if(n > 0)for(auto &e : v)e.second /= n;
}

static double dot(const Sparse &a, const Sparse &b)
{
	const Sparse &s = a.size() < b.size() ? a : b, &l = a.size() < b.size() ? b : a;
	double d = 0;
	for(const auto &e : s){ auto it = l.find(e.first); if(it != l.end())d += e.second * it->second; }
	return d;
}

static void addScaled(Sparse &to, const Sparse &v, double w){ for(const auto &e : v)to[e.first] += w * e.second; }

// keeps the k strongest dimensions and normalizes again (memory bound for large vocabularies; no-op if size <= k)
static void prune(Sparse &v, std::size_t k)
{
	if(v.size() <= k)return;
	vector<std::pair<double, std::uint64_t>> e;
	for(const auto &x : v)e.push_back({std::abs(x.second), x.first});
	std::nth_element(e.begin(), e.begin() + k, e.end(), [](const auto &a, const auto &b){ return a.first > b.first || (a.first == b.first && a.second < b.second); });
	Sparse out;
	for(std::size_t i = 0; i < k; ++i)out[e[i].second] = v[e[i].second];
	v.swap(out);
	normalize(v);
}

// PPMI rows from raw counts rows[w][context]
static vector<Sparse> ppmi(const vector<Sparse> &rows)
{
	std::map<std::uint64_t, double> colSum;
	vector<double> rowSum(rows.size(), 0);
	double total = 0;
	for(std::size_t w = 0; w < rows.size(); ++w)for(const auto &e : rows[w]){ colSum[e.first] += e.second; rowSum[w] += e.second; total += e.second; }
	vector<Sparse> out(rows.size());
	for(std::size_t w = 0; w < rows.size(); ++w)
	{
		for(const auto &e : rows[w])
		{
			const double pmi = std::log(e.second * total / (rowSum[w] * colSum[e.first]));
			if(pmi > 0)out[w][e.first] = pmi;
		}
		normalize(out[w]);
	}
	return out;
}

static double jsDivergence(const Sparse &p, const Sparse &q, double alpha, std::size_t vocabulary)
{
	// smoothed distributions over the vocabulary (additive alpha), JS in nats
	double sp = 0, sq = 0;
	for(const auto &e : p)sp += e.second;
	for(const auto &e : q)sq += e.second;
	const double np = sp + alpha * vocabulary, nq = sq + alpha * vocabulary;
	std::set<std::uint64_t> keys;
	for(const auto &e : p)keys.insert(e.first);
	for(const auto &e : q)keys.insert(e.first);
	double js = 0;
	for(std::uint64_t k : keys)
	{
		auto a = p.find(k), b = q.find(k);
		const double x = ((a == p.end() ? 0 : a->second) + alpha) / np, y = ((b == q.end() ? 0 : b->second) + alpha) / nq, m = (x + y) / 2;
		js += 0.5 * x * std::log(x / m) + 0.5 * y * std::log(y / m);
	}
	// the keys without counts on both sides contribute 0 (x == y == alpha / n only if np == nq; small difference ignored)
	return js;
}

static double auc(const vector<double> &pos, const vector<double> &neg)
{
	if(pos.empty() || neg.empty())return NAN;
	double s = 0;
	for(double a : pos)for(double b : neg)s += a > b + 1e-12 ? 1.0 : (std::abs(a - b) <= 1e-12 ? 0.5 : 0.0);
	return s / (pos.size() * neg.size());
}

static vector<vector<string>> readTsv(const string &path)
{
	vector<vector<string>> rows;
	std::ifstream in(path);
	string line;
	std::getline(in, line);
	while(std::getline(in, line))
	{
		vector<string> f;
		std::stringstream ss(line);
		string x;
		while(std::getline(ss, x, '\t'))f.push_back(x);
		rows.push_back(f);
	}
	return rows;
}

int main(int argc, char *args[])
{
	if(argc < 3){ std::cerr<<"usage: eval_contrast <brainfile> <test dir> [--seed N]"<<std::endl; return 1; }
	Logger::setLogLevel(Logger::Error);
	unsigned seed = 1;
	std::size_t contFrom = 3, contTo = 12, permutations = 50, maxHeads = SIZE_MAX, maxOcc = SIZE_MAX;
	for(int i = 3; i < argc; ++i)
	{
		const string a(args[i]);
		if(a == "--seed" && i + 1 < argc)seed = static_cast<unsigned>(atoi(args[++i]));
		else if(a == "--cont" && i + 2 < argc){ contFrom = static_cast<std::size_t>(atoi(args[++i])); contTo = static_cast<std::size_t>(atoi(args[++i])); }
		else if(a == "--perm" && i + 1 < argc)permutations = static_cast<std::size_t>(atoi(args[++i]));
		else if(a == "--max-heads" && i + 1 < argc)maxHeads = static_cast<std::size_t>(atoi(args[++i]));
		else if(a == "--max-occ" && i + 1 < argc)maxOcc = static_cast<std::size_t>(atoi(args[++i]));
	}
	const string dir(args[2]);

	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in)){ std::cerr<<"Could not load "<<args[1]<<std::endl; return 1; }
	}
	const WordContainer &wc = brain.getWc();
	const auto &docs = brain.getDocuments();
	const auto &tokens = brain.getDocumentTokens();
	const std::size_t V = wc.getWords().size();
	const double nDocs = docs.size();
	vector<double> idf(V, 0.0);
	for(const auto &[w, list] : brain.getWordDocuments())if(w < V)idf[w] = std::log((nDocs + 1) / (list.size() + 0.5));

	auto sentence = [&](const string &text)
	{
		vector<std::uint32_t> ids;
		for(const string &t : tokenizeText(text)){ WordIndex w = wc.getExistingIndex(t); if(w != wc.getEmptyWordIndex())ids.push_back(static_cast<std::uint32_t>(w.id)); }
		return ids;
	};
	auto docTokens = [&](std::size_t d){ return vector<std::uint32_t>(tokens.begin() + docs[d].offset, tokens.begin() + docs[d].offset + docs[d].length); };

	// ---------------------------------------------------------------- epoch 0: symmetric PPMI and WhAI cluster vectors
	VectorSpace space;
	space.build(brain);
	vector<Sparse> ppmiVec(V), clusterVec(V);
	for(std::size_t w = 0; w < V; ++w)for(const auto &e : space.vectorOf(WordIndex(w)))ppmiVec[w][e.dimension] = e.value;
	{
		std::uint64_t dim = 0;
		for(const BrainLevel &level : brain.getBrainLevels())
			for(ClusterIndex c : level.getAllClusters())
			{
				for(const ConnectedWord &cw : brain.getCc()[c]->getContent())if(cw.word.id < V)clusterVec[cw.word.id][dim] += cw.frequency * cw.percentage;
				++dim;
			}
		for(Sparse &v : clusterVec)normalize(v);
	}
	auto bag = [&](const vector<std::uint32_t> &s, const vector<Sparse> &vecs)
	{
		Sparse r;
		for(std::uint32_t w : s)addScaled(r, vecs[w], idf[w]);
		normalize(r);
		return r;
	};

	// ---------------------------------------------------------------- null control: symmetric bootstrapping
	auto bootstrap = [&](const vector<Sparse> &vecs)
	{
		vector<Sparse> next(V);
		for(std::size_t d = 0; d < docs.size(); ++d)
		{
			const auto t = docTokens(d);
			Sparse e = bag(t, vecs);
			prune(e, 300);
			std::set<std::uint32_t> seen(t.begin(), t.end());
			for(std::uint32_t w : seen){ addScaled(next[w], e, 1.0); if(next[w].size() > 3000)prune(next[w], 300); }
		}
		for(Sparse &v : next){ normalize(v); prune(v, 300); }
		return next;
	};
	const vector<Sparse> n1 = bootstrap(ppmiVec);
	const vector<Sparse> n2 = bootstrap(n1);

	// ---------------------------------------------------------------- epoch 1: asymmetric profiles, frames, continuation
	vector<Sparse> leftCounts(V), rightCounts(V), frameCounts(V), contCounts(V);
	// occurrences per head: (document, position)
	vector<vector<std::pair<std::size_t, std::size_t>>> occurrences(V);
	for(std::size_t d = 0; d < docs.size(); ++d)
	{
		const auto t = docTokens(d);
		for(std::size_t i = 0; i < t.size(); ++i)
		{
			occurrences[t[i]].push_back({d, i});
			for(std::size_t k = 1; k <= 2; ++k)
			{
				if(i >= k)leftCounts[t[i]][t[i - k]] += 1.0 / k;
				if(i + k < t.size())rightCounts[t[i]][t[i + k]] += 1.0 / k;
			}
			const std::uint64_t l = i > 0 ? t[i - 1] : V, r = i + 1 < t.size() ? t[i + 1] : V;
			frameCounts[t[i]][l * (V + 1) + r] += 1.0;
			for(std::size_t k = contFrom; k <= contTo && i + k < t.size(); ++k)contCounts[t[i]][t[i + k]] += 1.0;
		}
	}
	const vector<Sparse> leftP = ppmi(leftCounts), rightP = ppmi(rightCounts), frameP = ppmi(frameCounts), contP = ppmi(contCounts);
	vector<Sparse> asym(V);
	for(std::size_t w = 0; w < V; ++w)
	{
		for(const auto &e : leftP[w])asym[w][e.first * 2] = e.second;
		for(const auto &e : rightP[w])asym[w][e.first * 2 + 1] = e.second;
		normalize(asym[w]);
	}
	// PMI column statistics of the continuation, to turn sub-cluster counts into PPMI rows the same way as contP
	std::map<std::uint64_t, double> contCol;
	double contTotal = 0;
	for(const Sparse &row : contCounts)for(const auto &e : row){ contCol[e.first] += e.second; contTotal += e.second; }
	auto contProfile = [&](const Sparse &counts)
	{
		double rs = 0;
		for(const auto &e : counts)rs += e.second;
		Sparse out;
		for(const auto &e : counts){ const double pmi = std::log(e.second * contTotal / (rs * contCol[e.first])); if(pmi > 0)out[e.first] = pmi; }
		normalize(out);
		return out;
	};

	// residual / surprise split
	struct Split { std::uint32_t m; Sparse with, without; double surprise; };
	std::map<std::uint32_t, Split> splits;
	std::map<std::uint32_t, vector<std::pair<std::uint32_t, double>>> operatorHeads; // m -> (head, surprise)
	std::mt19937 rng(seed);
	std::size_t candidatesTested = 0;
	// heads of the split test: all, or the heads of the test sentences plus the most frequent other heads
	std::set<std::uint32_t> selected;
	if(maxHeads != SIZE_MAX)
	{
		for(const auto &r : readTsv(dir + "/pairs.tsv"))for(std::size_t c = 1; c <= 2 && c < r.size(); ++c)
			for(const string &t : tokenizeText(r[c])){ WordIndex w = wc.getExistingIndex(t); if(w != wc.getEmptyWordIndex())selected.insert(static_cast<std::uint32_t>(w.id)); }
		vector<std::pair<std::size_t, std::uint32_t>> byCount;
		for(std::uint32_t h = 1; h < V; ++h)byCount.push_back({occurrences[h].size(), h});
		std::sort(byCount.rbegin(), byCount.rend());
		for(std::size_t i = 0; i < byCount.size() && i < maxHeads; ++i)selected.insert(byCount[i].second);
	}
	for(std::uint32_t h = 1; h < V; ++h)
	{
		const auto &occ = occurrences[h];
		if(occ.size() < 20)continue;
		if(!selected.empty() && selected.count(h) == 0)continue;
		vector<std::pair<std::size_t, std::size_t>> occSample;
		if(occ.size() > maxOcc)
		{
			for(std::size_t o = 0; o < occ.size(); ++o)if((o * maxOcc) / occ.size() != ((o + 1) * maxOcc) / occ.size())occSample.push_back(occ[o]);
		}
		const auto &occUsed = occSample.empty() ? occ : occSample;
		// continuation counts and neighbour sets per occurrence
		vector<Sparse> cont(occUsed.size());
		vector<std::set<std::uint32_t>> neighbours(occUsed.size());
		std::map<std::uint32_t, std::size_t> support;
		for(std::size_t o = 0; o < occUsed.size(); ++o)
		{
			const std::size_t d = occUsed[o].first, i = occUsed[o].second;
			const std::size_t len = docs[d].length, off = docs[d].offset;
			for(std::size_t k = contFrom; k <= contTo && i + k < len; ++k)cont[o][tokens[off + i + k]] += 1.0;
			for(int k = -2; k <= 2; ++k)
			{
				if(k == 0)continue;
				const long j = static_cast<long>(i) + k;
				if(j < 0 || j >= static_cast<long>(len))continue;
				const std::uint32_t m = tokens[off + j];
				if(m != h)neighbours[o].insert(m);
			}
			for(std::uint32_t m : neighbours[o])support[m]++;
		}
		std::map<std::size_t, vector<std::size_t>> byDocument; // strata: the source (article) of the occurrence
		for(std::size_t o = 0; o < occUsed.size(); ++o)byDocument[docs[occUsed[o].first].source.id].push_back(o);
		vector<vector<std::size_t>> groups;
		for(auto &kv : byDocument)if(kv.second.size() > 1)groups.push_back(kv.second);
				Split best{0, {}, {}, 0.0};
		for(const auto &[m, n] : support)
		{
			if(n < 10 || occUsed.size() - n < 10)continue; // both sides need support
			++candidatesTested;
			auto divergence = [&](const vector<bool> &with)
			{
				Sparse p, q;
				for(std::size_t o = 0; o < occUsed.size(); ++o)addScaled(with[o] ? p : q, cont[o], 1.0);
				return jsDivergence(p, q, 0.1, V);
			};
			vector<bool> with(occUsed.size());
			for(std::size_t o = 0; o < occUsed.size(); ++o)with[o] = neighbours[o].count(m) > 0;
			const double js = divergence(with);
			// stratified permutation: labels are only exchanged between occurrences from the same source (article).
			// Occurrences are clustered by article (topic), and a free shuffle would count topic differences as an effect.
			vector<double> nulls;
			vector<bool> perm = with;
			for(std::size_t r = 0; r < permutations; ++r)
			{
				for(const auto &group : groups)
				{
					vector<bool> labels;
					for(std::size_t o : group)labels.push_back(perm[o]);
					std::shuffle(labels.begin(), labels.end(), rng);
					for(std::size_t i = 0; i < group.size(); ++i)perm[group[i]] = labels[i];
				}
				nulls.push_back(divergence(perm));
			}
			std::sort(nulls.begin(), nulls.end());
			const double surprise = js - nulls[static_cast<std::size_t>(0.95 * (nulls.size() - 1))];
			if(surprise > 0)operatorHeads[m].push_back({h, surprise});
			if(surprise > best.surprise)
			{
				Sparse pw, pwo;
				for(std::size_t o = 0; o < occUsed.size(); ++o)addScaled(with[o] ? pw : pwo, cont[o], 1.0);
				best = {m, contProfile(pw), contProfile(pwo), surprise};
			}
		}
		if(best.surprise > 0)splits[h] = best;
	}
	// emergent operator strength g_m: summed surprise over the heads it splits, scaled to [0, 1]
	std::map<std::uint32_t, double> strength;
	double maxStrength = 0;
	for(const auto &[m, heads] : operatorHeads){ double s = 0; for(const auto &hs : heads)s += hs.second; strength[m] = s; maxStrength = std::max(maxStrength, s); }
	for(auto &kv : strength)kv.second /= maxStrength > 0 ? maxStrength : 1;

	auto nearTokens = [](const vector<std::uint32_t> &s, std::size_t i)
	{
		std::set<std::uint32_t> n;
		for(int k = -2; k <= 2; ++k){ const long j = static_cast<long>(i) + k; if(k != 0 && j >= 0 && j < static_cast<long>(s.size()))n.insert(s[j]); }
		return n;
	};
	auto residualBlock = [&](const vector<std::uint32_t> &s, bool useSplit)
	{
		Sparse r;
		for(std::size_t i = 0; i < s.size(); ++i)
		{
			const std::uint32_t h = s[i];
			auto it = splits.find(h);
			if(useSplit && it != splits.end())addScaled(r, nearTokens(s, i).count(it->second.m) ? it->second.with : it->second.without, idf[h]);
			else addScaled(r, contP[h], idf[h]);
		}
		normalize(r);
		return r;
	};

	// ---------------------------------------------------------------- epoch 2: student operators (leave-one-head-out)
	// delta_m(-h): mean over the heads split by m, except h, of (with - without)
	std::map<std::uint32_t, vector<std::pair<std::uint32_t, Sparse>>> deltaParts; // m -> (head, with - without)
	for(const auto &[h, sp] : splits){ Sparse d = sp.with; addScaled(d, sp.without, -1.0); deltaParts[sp.m].push_back({h, d}); }
	auto delta = [&](std::uint32_t m, std::uint32_t excludeHead)
	{
		Sparse d;
		std::size_t n = 0;
		auto it = deltaParts.find(m);
		if(it == deltaParts.end())return d;
		for(const auto &part : it->second)if(part.first != excludeHead){ addScaled(d, part.second, 1.0); ++n; }
		if(n)for(auto &e : d)e.second /= n;
		return d;
	};
	auto studentBlock = [&](const vector<std::uint32_t> &s)
	{
		Sparse r;
		for(std::size_t i = 0; i < s.size(); ++i)
		{
			const std::uint32_t h = s[i];
			// base: the head without operators (its "without" sub-cluster if it was split, else its continuation)
			auto it = splits.find(h);
			Sparse c = it != splits.end() ? it->second.without : contP[h];
			for(std::uint32_t m : nearTokens(s, i))
			{
				auto g = strength.find(m);
				if(g == strength.end() || deltaParts.find(m) == deltaParts.end())continue;
				addScaled(c, delta(m, h), g->second);
			}
			for(auto e = c.begin(); e != c.end();)if(e->second <= 0)e = c.erase(e); else ++e;
			normalize(c);
			addScaled(r, c, idf[h]);
		}
		normalize(r);
		return r;
	};

	auto concat = [](const vector<Sparse> &blocks)
	{
		Sparse r;
		for(std::size_t b = 0; b < blocks.size(); ++b)for(const auto &e : blocks[b])r[(e.first << 3) | b] = e.second / std::sqrt(static_cast<double>(blocks.size()));
		return r;
	};
	typedef std::function<Sparse(const vector<std::uint32_t>&)> Rep;
	vector<std::pair<string, Rep>> reps = {
		{"E0 ppmi", [&](const vector<std::uint32_t> &s){ return bag(s, ppmiVec); }},
		{"E0 clusters", [&](const vector<std::uint32_t> &s){ return bag(s, clusterVec); }},
		{"N1 sym bootstrap", [&](const vector<std::uint32_t> &s){ return bag(s, n1); }},
		{"N2 sym bootstrap", [&](const vector<std::uint32_t> &s){ return bag(s, n2); }},
		{"E1 asym", [&](const vector<std::uint32_t> &s){ return bag(s, asym); }},
		{"E1 frame", [&](const vector<std::uint32_t> &s){ return bag(s, frameP); }},
		{"E1 cont (no split)", [&](const vector<std::uint32_t> &s){ return residualBlock(s, false); }},
		{"E1 residual", [&](const vector<std::uint32_t> &s){ return residualBlock(s, true); }},
		{"E1 all", [&](const vector<std::uint32_t> &s){ return concat({bag(s, asym), bag(s, frameP), residualBlock(s, true)}); }},
		{"E2 student", [&](const vector<std::uint32_t> &s){ return concat({bag(s, asym), bag(s, frameP), studentBlock(s)}); }},
		{"E2 student cont", [&](const vector<std::uint32_t> &s){ return studentBlock(s); }},
	};

	// ---------------------------------------------------------------- report: emergent operators and splits
	std::cout<<"corpus: "<<docs.size()<<" documents, "<<V<<" words; split candidates tested: "<<candidatesTested
		<<", heads split: "<<splits.size()<<"\n\nemergent operators (strength = summed surprise over the heads they split, scaled):\n";
	vector<std::pair<double, std::uint32_t>> ops;
	for(const auto &kv : strength)ops.push_back({kv.second, kv.first});
	std::sort(ops.rbegin(), ops.rend());
	for(std::size_t i = 0; i < ops.size() && i < 12; ++i)
	{
		std::size_t chosen = 0;
		for(const auto &[h, sp] : splits)if(sp.m == ops[i].second)++chosen;
		std::cout<<"  "<<std::setw(12)<<wc[WordIndex(ops[i].second)]<<"  g = "<<std::fixed<<std::setprecision(3)<<ops[i].first
			<<"  significant for "<<operatorHeads[ops[i].second].size()<<" heads, best splitter of "<<chosen<<"\n";
	}
	std::cout<<"\nsplits of the content heads (head: splitter, surprise):\n ";
	for(const auto &[h, sp] : splits)std::cout<<" "<<wc[WordIndex(h)]<<":"<<wc[WordIndex(sp.m)]<<"("<<std::setprecision(3)<<sp.surprise<<")";
	std::cout<<"\n\n";

	// ---------------------------------------------------------------- pair AUC
	const auto pairs = readTsv(dir + "/pairs.tsv");
	struct P { string kind; vector<std::uint32_t> a, b; bool heldout; string changed; };
	vector<P> ps;
	for(const auto &r : pairs)
	{
		P p{r[0], sentence(r[1]), sentence(r[2]), r[4] == "1", ""};
		// the token that differs (insert or substitution), for the artifact baselines
		const auto ta = tokenizeText(r[1]), tb = tokenizeText(r[2]);
		std::multiset<string> sa(ta.begin(), ta.end()), sb(tb.begin(), tb.end());
		for(const string &t : tb)if(sa.count(t) == 0){ p.changed = t; break; }
		ps.push_back(p);
	}
	struct Comparison { string name; string contrast; string control; int heldout; string controlToken; };
	const vector<Comparison> comparisons = {
		{"negation insert vs 'some' (seen heads)", "neg_insert", "ctrl_insert", 0, "some"},
		{"negation insert vs 'a' (seen heads)", "neg_insert", "ctrl_insert", 0, "a"},
		{"negation insert vs 'some' (held-out heads)", "neg_insert", "ctrl_insert", 1, "some"},
		{"negation substitution (seen heads)", "neg_subst", "ctrl_subst", 0, ""},
		{"negation substitution (held-out heads)", "neg_subst", "ctrl_subst", 1, ""},
		{"antonym vs synonym", "antonym", "ctrl_synonym", -1, ""},
		{"negation insert vs any control insert (all heads)", "neg_insert", "ctrl_insert", -1, ""},
	};
	auto distances = [&](const Comparison &c, const std::function<double(const P&)> &dist, bool contrast)
	{
		vector<double> out;
		for(const P &p : ps)
		{
			if(p.kind != (contrast ? c.contrast : c.control))continue;
			if(c.heldout >= 0 && static_cast<int>(p.heldout) != c.heldout)continue;
			if(!contrast && !c.controlToken.empty() && p.changed != c.controlToken)continue;
			out.push_back(dist(p));
		}
		return out;
	};
	std::cout<<"pair AUC: P(distance of contrast pair > distance of control pair), 0.5 = no separation\n";
	std::cout<<std::left<<std::setw(22)<<"representation";
	for(const auto &c : comparisons)std::cout<<std::setw(14)<<c.name.substr(0, 13);
	std::cout<<"\n";
	auto printRow = [&](const string &name, const std::function<double(const P&)> &dist)
	{
		std::cout<<std::left<<std::setw(22)<<name;
		for(const auto &c : comparisons)
		{
			std::ostringstream cell;
			cell<<std::fixed<<std::setprecision(3)<<auc(distances(c, dist, true), distances(c, dist, false));
			std::cout<<std::setw(14)<<cell.str();
		}
		std::cout<<"\n";
	};
	// optional: distance of every pair and representation (PAIR_OUT=<file>), for frequency-matched analyses
	if(const char *pairOut = getenv("PAIR_OUT"))
	{
		std::ofstream out(pairOut);
		out<<"representation\tkind\tchanged\tchanged_count\tdistance\n";
		for(const auto &r : reps)for(const P &p : ps)
		{
			WordIndex w = wc.getExistingIndex(p.changed);
			out<<r.first<<"\t"<<p.kind<<"\t"<<p.changed<<"\t"<<(w == wc.getEmptyWordIndex() ? 0.0 : brain.getWordFrequency(w))<<"\t"<<1.0 - dot(r.second(p.a), r.second(p.b))<<"\n";
		}
	}
	printRow("[length]", [](const P &p){ return std::abs(static_cast<double>(p.a.size()) - static_cast<double>(p.b.size())); });
	printRow("[token idf]", [&](const P &p){ WordIndex w = wc.getExistingIndex(p.changed); return w == wc.getEmptyWordIndex() ? 0.0 : idf[w.id]; });
	for(const auto &r : reps)printRow(r.first, [&](const P &p){ return 1.0 - dot(r.second(p.a), r.second(p.b)); });
	std::cout<<"(columns: "; for(const auto &c : comparisons)std::cout<<c.name<<"; "; std::cout<<")\n\n";

	// ---------------------------------------------------------------- retrieval without gate
	if(!std::ifstream(dir + "/labels.tsv") || !std::ifstream(dir + "/queries.tsv"))return 0;
	const auto labels = readTsv(dir + "/labels.tsv");
	std::map<string, std::pair<string, int>> labelOf; // "file#line" -> (head, polarity)
	for(const auto &r : labels)labelOf[r[0] + "#" + r[1]] = {r[2], std::stoi(r[3])};
	vector<std::pair<string, int>> docLabel(docs.size(), {"", -1});
	{
		std::map<std::size_t, std::size_t> lineOfSource;
		for(std::size_t d = 0; d < docs.size(); ++d)
		{
			string src = brain.getSc()[docs[d].source];
			src = src.substr(src.find_last_of('/') + 1);
			auto it = labelOf.find(src + "#" + std::to_string(lineOfSource[docs[d].source.id]++));
			if(it != labelOf.end())docLabel[d] = it->second;
		}
	}
	const auto queries = readTsv(dir + "/queries.tsv");
	std::size_t negatives = 0, labelled = 0;
	for(const auto &l : docLabel)if(l.second >= 0){ ++labelled; if(l.second == 0)++negatives; }
	std::cout<<"retrieval of training documents (full ranking over all "<<docs.size()<<" documents, no gate, no sentinel)\n"
		<<"  MRR, cover@10: relevant = same head and same polarity (seen heads only: held-out heads have no negated document)\n"
		<<"  polP@10 same head: share of the 10 best documents of the query's head with the query's polarity (seen heads)\n"
		<<"  polP@10 any head: share of the 10 best documents overall with the query's polarity, for negated queries"
		<<" (base rate of negated documents: "<<std::fixed<<std::setprecision(3)<<static_cast<double>(negatives) / labelled<<")\n";
	std::cout<<std::left<<std::setw(22)<<"representation"<<std::setw(9)<<"MRR"<<std::setw(11)<<"cover@10"<<std::setw(20)<<"polP@10 same head"
		<<std::setw(22)<<"neg polP@10 any (seen)"<<std::setw(24)<<"neg polP@10 any (held)"<<"\n";
	for(const auto &r : reps)
	{
		vector<Sparse> docVec(docs.size());
		for(std::size_t d = 0; d < docs.size(); ++d)docVec[d] = r.second(docTokens(d));
		double mrr = 0, cover = 0, pol = 0, anySeen = 0, anyHeld = 0;
		std::size_t nSeen = 0, nNegSeen = 0, nNegHeld = 0;
		for(const auto &q : queries)
		{
			const Sparse qv = r.second(sentence(q[0]));
			const string head = q[1];
			const int polarity = std::stoi(q[2]);
			const bool held = q[3] == "1";
			vector<std::pair<double, std::size_t>> ranked;
			for(std::size_t d = 0; d < docs.size(); ++d)ranked.push_back({dot(qv, docVec[d]), d});
			std::sort(ranked.begin(), ranked.end(), [](const auto &x, const auto &y){ return x.first > y.first || (x.first == y.first && x.second < y.second); });
			std::size_t firstRelevant = 0, sameHead = 0, samePolarity = 0, anyPolarity = 0;
			for(std::size_t i = 0; i < ranked.size(); ++i)
			{
				const auto &lab = docLabel[ranked[i].second];
				if(lab.first == head && lab.second == polarity && firstRelevant == 0)firstRelevant = i + 1;
				if(lab.first == head && sameHead < 10){ ++sameHead; if(lab.second == polarity)++samePolarity; }
				if(i < 10 && lab.second == polarity)++anyPolarity;
			}
			if(!held)
			{
				++nSeen;
				if(firstRelevant)mrr += 1.0 / firstRelevant;
				if(firstRelevant && firstRelevant <= 10)cover += 1;
				pol += sameHead ? static_cast<double>(samePolarity) / sameHead : 0;
			}
			if(polarity == 0){ if(held){ anyHeld += anyPolarity / 10.0; ++nNegHeld; } else { anySeen += anyPolarity / 10.0; ++nNegSeen; } }
		}
		auto f = [](double x){ std::ostringstream o; o<<std::fixed<<std::setprecision(3)<<x; return o.str(); };
		std::cout<<std::left<<std::setw(22)<<r.first<<std::setw(9)<<f(mrr / nSeen)<<std::setw(11)<<f(cover / nSeen)<<std::setw(20)<<f(pol / nSeen)
			<<std::setw(22)<<f(nNegSeen ? anySeen / nNegSeen : 0)<<std::setw(24)<<f(nNegHeld ? anyHeld / nNegHeld : 0)<<"\n";
	}
	return 0;
}
