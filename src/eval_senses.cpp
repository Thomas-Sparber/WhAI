// Word sense induction: can the brain tell the senses of an ambiguous word apart?
//
// Usage: ./eval_senses <brainfile> <senses.tsv> [window=7] [maxOccurrences=400]
//
// senses.tsv: word <tab> sense <tab> article1,article2,...   (article = source file name without directory and .txt)
// Every occurrence of the word in a paragraph of one of the listed articles gets that sense as ground truth.
// Context = the words within +-window positions in the same paragraph (the target word itself excluded).
//
// Methods (all see exactly the same contexts):
//   one sense          every occurrence gets the same label (baseline)
//   bow k-means        idf weighted bag of context words, spherical k-means with k = true number of senses
//   ppmi k-means       sum of the PPMI vectors of the context words (idf weighted), k-means, k = true number
//   cluster k-means    sum of the cluster vectors of the context words (one dimension per cluster of all levels,
//                      value = frequency x percentage of the word in the cluster), k-means, k = true number
//   doc k-means        control: sum of the paragraph vectors of the context words (one dimension per paragraph,
//                      value = log(1 + count)). Tests whether the cluster vectors only act like "in which paragraphs
//                      does the word occur" (the original clusters are mostly paragraph fragments)
//   cluster assign Lx  the brain decides: every cluster (of level x, or all) that contains the target word is a
//                      sense candidate; an occurrence goes to the candidate with the highest idf weighted cosine
//                      between its content and the context. The number of senses is NOT given.
// The k-means methods get the true number of senses, which is an advantage over "cluster assign".
// Metrics: B-cubed F1 (precision/recall), adjusted Rand index, number of induced senses.
#include <brain.hpp>
#include <vectorspace.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>

using std::string;
using std::vector;

typedef std::map<std::uint32_t, double> Sparse;

static void normalize(Sparse &v)
{
	double n = 0;
	for(const auto &e : v)n += e.second * e.second;
	n = std::sqrt(n);
	if(n > 0)for(auto &e : v)e.second /= n;
}

static double dot(const Sparse &a, const Sparse &b)
{
	const Sparse &s = a.size() < b.size() ? a : b;
	const Sparse &l = a.size() < b.size() ? b : a;
	double d = 0;
	for(const auto &e : s)
	{
		auto it = l.find(e.first);
		if(it != l.end())d += e.second * it->second;
	}
	return d;
}

// spherical k-means, k-means++ initialization, best of several restarts (deterministic).
// Points are sparse, centers dense: a dot product costs only the non-zero entries of the point.
static vector<int> kmeans(const vector<Sparse> &input, int k, int restarts = 20)
{
	vector<int> best(input.size(), 0);
	if(k <= 1 || input.size() <= static_cast<std::size_t>(k))return best;
	typedef vector<std::pair<std::uint32_t, double>> Point;
	vector<Point> x;
	std::uint32_t dim = 0;
	for(const Sparse &v : input){ x.emplace_back(v.begin(), v.end()); if(!v.empty())dim = std::max(dim, v.rbegin()->first + 1); }
	auto dotDense = [](const Point &p, const vector<double> &c){ double d = 0; for(const auto &e : p)d += e.second * c[e.first]; return d; };
	auto toDense = [dim](const Point &p){ vector<double> c(dim, 0.0); for(const auto &e : p)c[e.first] = e.second; return c; };
	double bestScore = -1;
	std::mt19937 rng(getenv("SEED") ? static_cast<unsigned>(atoi(getenv("SEED"))) : 12345u);
	for(int r = 0; r < restarts; ++r)
	{
		vector<vector<double>> centers;
		centers.push_back(toDense(x[rng() % x.size()]));
		vector<double> closest(x.size(), -1.0);
		while(static_cast<int>(centers.size()) < k)
		{
			double total = 0;
			vector<double> d(x.size());
			for(std::size_t i = 0; i < x.size(); ++i)
			{
				closest[i] = std::max(closest[i], dotDense(x[i], centers.back()));
				d[i] = std::max(0.0, 1.0 - closest[i]);
				total += d[i];
			}
			if(total <= 0)break;
			double t = std::uniform_real_distribution<double>(0, total)(rng);
			std::size_t pick = 0;
			for(; pick + 1 < x.size() && t > d[pick]; ++pick)t -= d[pick];
			centers.push_back(toDense(x[pick]));
		}
		vector<int> label(x.size(), 0);
		for(int iter = 0; iter < 30; ++iter)
		{
			bool changed = false;
			for(std::size_t i = 0; i < x.size(); ++i)
			{
				int arg = 0;
				double m = -1;
				for(std::size_t c = 0; c < centers.size(); ++c)
				{
					double s = dotDense(x[i], centers[c]);
					if(s > m){ m = s; arg = static_cast<int>(c); }
				}
				if(label[i] != arg){ label[i] = arg; changed = true; }
			}
			for(std::size_t c = 0; c < centers.size(); ++c)
			{
				vector<double> sum(dim, 0.0);
				bool any = false;
				for(std::size_t i = 0; i < x.size(); ++i)if(label[i] == static_cast<int>(c)){ any = true; for(const auto &e : x[i])sum[e.first] += e.second; }
				if(!any)continue;
				double n = 0;
				for(double v : sum)n += v * v;
				n = std::sqrt(n);
				if(n > 0)for(double &v : sum)v /= n;
				centers[c].swap(sum);
			}
			if(!changed && iter > 0)break;
		}
		double score = 0;
		for(std::size_t i = 0; i < x.size(); ++i)score += dotDense(x[i], centers[label[i]]);
		if(score > bestScore){ bestScore = score; best = label; }
	}
	return best;
}

struct Scores { double precision, recall, f1, ari; std::size_t senses; double mapped; };

static Scores evaluate(const vector<int> &gold, const vector<int> &pred)
{
	const std::size_t n = gold.size();
	std::map<std::pair<int,int>, double> joint;
	std::map<int, double> g, p;
	for(std::size_t i = 0; i < n; ++i){ joint[{gold[i], pred[i]}] += 1; g[gold[i]] += 1; p[pred[i]] += 1; }
	// B-cubed: for every item, precision = share of its predicted cluster with the same gold label, recall analogous
	double prec = 0, rec = 0;
	for(const auto &[key, c] : joint){ prec += c * c / p[key.second]; rec += c * c / g[key.first]; }
	prec /= n; rec /= n;
	auto comb = [](double a){ return a * (a - 1) / 2; };
	double index = 0, sg = 0, sp = 0;
	for(const auto &kv : joint)index += comb(kv.second);
	for(const auto &kv : g)sg += comb(kv.second);
	for(const auto &kv : p)sp += comb(kv.second);
	double expected = sg * sp / comb(static_cast<double>(n));
	double maxIndex = (sg + sp) / 2;
	double ari = maxIndex - expected != 0 ? (index - expected) / (maxIndex - expected) : 0;
	// supervised mapping (SemEval WSI style), 2-fold: every induced sense is mapped to its most frequent gold sense
	// on one half of the occurrences (even / odd positions) and the accuracy is measured on the other half.
	// Unknown induced senses fall back to the most frequent gold sense of the mapping half.
	double correct = 0;
	for(int fold = 0; fold < 2; ++fold)
	{
		std::map<int, std::map<int, int>> counts;
		std::map<int, int> goldCounts;
		for(std::size_t i = fold; i < n; i += 2){ counts[pred[i]][gold[i]]++; goldCounts[gold[i]]++; }
		int fallback = 0, fallbackCount = -1;
		for(const auto &kv : goldCounts)if(kv.second > fallbackCount){ fallback = kv.first; fallbackCount = kv.second; }
		for(std::size_t i = 1 - fold; i < n; i += 2)
		{
			int mapped = fallback;
			auto it = counts.find(pred[i]);
			if(it != counts.end())
			{
				int best = -1;
				for(const auto &kv : it->second)if(kv.second > best){ best = kv.second; mapped = kv.first; }
			}
			if(mapped == gold[i])correct += 1;
		}
	}
	return {prec, rec, prec + rec > 0 ? 2 * prec * rec / (prec + rec) : 0, ari, p.size(), n > 0 ? correct / n : 0};
}

static string baseName(const string &path)
{
	std::size_t s = path.find_last_of('/');
	string b = s == string::npos ? path : path.substr(s + 1);
	if(b.size() > 4 && b.substr(b.size() - 4) == ".txt")b = b.substr(0, b.size() - 4);
	return b;
}

int main(int argc, char *args[])
{
	if(argc < 3)
	{
		std::cout<<"Usage: "<<args[0]<<" <brainfile> <senses.tsv> [window=7] [maxOccurrences=400]"<<std::endl;
		return 1;
	}
	Logger::setLogLevel(Logger::Error);
	const int window = argc > 3 ? atoi(args[3]) : 7;
	const std::size_t maxOcc = argc > 4 ? atoi(args[4]) : 400;

	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in)){ std::cout<<"Could not load "<<args[1]<<std::endl; return 1; }
	}
	const WordContainer &wc = brain.getWc();
	const ClusterContainer &cc = brain.getCc();
	const auto &docs = brain.getDocuments();
	const auto &tokens = brain.getDocumentTokens();

	// idf over the paragraphs
	const double nDocs = static_cast<double>(docs.size());
	vector<double> idf(wc.getWords().size(), 0.0);
	for(const auto &[w, list] : brain.getWordDocuments())if(w < idf.size())idf[w] = std::log((nDocs + 1) / (list.size() + 0.5));

	VectorSpace space;
	space.build(brain);

	// cluster vectors of the words: one dimension per cluster of all levels
	vector<Sparse> clusterVec(wc.getWords().size());
	vector<std::pair<std::size_t, ClusterIndex>> allClusters; // (level, cluster)
	for(std::size_t l = 0; l < brain.getBrainLevels().size(); ++l)
	{
		for(ClusterIndex c : brain.getBrainLevels()[l].getAllClusters())
		{
			const std::uint32_t dim = static_cast<std::uint32_t>(allClusters.size());
			allClusters.push_back({l, c});
			for(const ConnectedWord &cw : cc[c]->getContent())
			{
				if(cw.word.id < clusterVec.size())clusterVec[cw.word.id][dim] += cw.frequency * cw.percentage;
			}
		}
	}
	for(Sparse &v : clusterVec)normalize(v);

	// paragraph vectors of the words (control)
	vector<Sparse> docVec(wc.getWords().size());
	for(const auto &[w, list] : brain.getWordDocuments())
	{
		if(w >= docVec.size())continue;
		for(const auto &dc : list)docVec[w][dc.first] = std::log(1.0 + dc.second);
		normalize(docVec[w]);
	}

	// read the task
	struct Sense { string word, name; std::set<string> articles; };
	vector<Sense> task;
	{
		std::ifstream in(args[2]);
		string line;
		while(std::getline(in, line))
		{
			if(line.empty() || line[0] == '#')continue;
			std::stringstream ss(line);
			Sense s;
			string list;
			std::getline(ss, s.word, '\t');
			std::getline(ss, s.name, '\t');
			std::getline(ss, list, '\t');
			std::stringstream ls(list);
			string a;
			while(std::getline(ls, a, ','))s.articles.insert(a);
			task.push_back(s);
		}
	}
	vector<string> words;
	for(const Sense &s : task)if(std::find(words.begin(), words.end(), s.word) == words.end())words.push_back(s.word);

	vector<string> methods = {"one sense", "bow k-means", "ppmi k-means", "doc k-means", "cluster k-means", "cluster assign all"};
	for(std::size_t l = 1; l < brain.getBrainLevels().size(); ++l)methods.push_back("cluster assign L" + std::to_string(l));
	std::map<string, vector<Scores>> results;

	std::cout<<"Brain: "<<docs.size()<<" paragraphs, "<<allClusters.size()<<" clusters; window +-"<<window<<"\n\n";
	std::cout<<std::left<<std::setw(12)<<"word"<<std::setw(8)<<"occ"<<std::setw(8)<<"senses";
	for(const string &m : methods)std::cout<<std::setw(22)<<m;
	std::cout<<"\n"<<std::setw(28)<<""<<"(mapped accuracy / B-cubed F1 / induced senses)\n";

	for(const string &word : words)
	{
		WordIndex target = wc.getExistingIndex(word);
		if(target == wc.getEmptyWordIndex()){ std::cout<<word<<": unknown\n"; continue; }
		std::map<string, int> senseOfArticle;
		vector<string> senseNames;
		for(const Sense &s : task)
		{
			if(s.word != word)continue;
			for(const string &a : s.articles)senseOfArticle[a] = static_cast<int>(senseNames.size());
			senseNames.push_back(s.name);
		}

		// occurrences: (gold, context words)
		vector<int> gold;
		vector<vector<std::uint32_t>> contexts;
		for(const auto &d : docs)
		{
			auto it = senseOfArticle.find(baseName(brain.getSc()[d.source]));
			if(it == senseOfArticle.end())continue;
			for(std::uint64_t i = d.offset; i < d.offset + d.length; ++i)
			{
				if(tokens[i] != target.id)continue;
				vector<std::uint32_t> ctx;
				for(std::int64_t j = static_cast<std::int64_t>(i) - window; j <= static_cast<std::int64_t>(i) + window; ++j)
				{
					if(j < static_cast<std::int64_t>(d.offset) || j >= static_cast<std::int64_t>(d.offset + d.length) || j == static_cast<std::int64_t>(i))continue;
					if(tokens[j] == target.id)continue;
					ctx.push_back(tokens[j]);
				}
				gold.push_back(it->second);
				contexts.push_back(ctx);
			}
		}
		// deterministic subsample if there are too many occurrences
		if(gold.size() > maxOcc)
		{
			vector<int> g2; vector<vector<std::uint32_t>> c2;
			for(std::size_t i = 0; i < gold.size(); ++i)if((i * maxOcc) / gold.size() != ((i + 1) * maxOcc) / gold.size()){ g2.push_back(gold[i]); c2.push_back(contexts[i]); }
			gold.swap(g2); contexts.swap(c2);
		}
		const int k = static_cast<int>(senseNames.size());

		vector<Sparse> bow(gold.size()), ppmi(gold.size()), cvec(gold.size()), dvec(gold.size());
		for(std::size_t i = 0; i < gold.size(); ++i)
		{
			for(std::uint32_t w : contexts[i])
			{
				const double weight = w < idf.size() ? idf[w] : 0.0;
				bow[i][w] += weight;
				for(const auto &e : space.vectorOf(WordIndex(w)))ppmi[i][static_cast<std::uint32_t>(e.dimension)] += weight * e.value;
				if(w < clusterVec.size())for(const auto &e : clusterVec[w])cvec[i][e.first] += weight * e.second;
				if(w < docVec.size())for(const auto &e : docVec[w])dvec[i][e.first] += weight * e.second;
			}
			normalize(bow[i]); normalize(ppmi[i]); normalize(cvec[i]); normalize(dvec[i]);
		}

		std::map<string, vector<int>> pred;
		pred["one sense"] = vector<int>(gold.size(), 0);
		pred["bow k-means"] = kmeans(bow, k);
		pred["ppmi k-means"] = kmeans(ppmi, k);
		pred["cluster k-means"] = kmeans(cvec, k);
		pred["doc k-means"] = kmeans(dvec, k);
		// cluster assignment: candidates = clusters that contain the target word
		for(std::size_t lv = 0; lv < brain.getBrainLevels().size(); ++lv)
		{
			const bool all = (lv == 0);
			vector<std::pair<std::uint32_t, Sparse>> candidates; // (dimension, idf weighted content without the target)
			for(std::uint32_t dim = 0; dim < allClusters.size(); ++dim)
			{
				if(!all && allClusters[dim].first != lv)continue;
				Cluster &c = *cc[allClusters[dim].second];
				if(c.findContent(target) == c.getContent().cend())continue;
				Sparse v;
				for(const ConnectedWord &cw : c.getContent())
				{
					if(cw.word == target || cw.word.id >= idf.size())continue;
					v[static_cast<std::uint32_t>(cw.word.id)] += cw.frequency * cw.percentage * idf[cw.word.id];
				}
				normalize(v);
				candidates.push_back({dim, v});
			}
			vector<int> labels(gold.size(), -1);
			for(std::size_t i = 0; i < gold.size(); ++i)
			{
				double m = 0;
				for(const auto &cand : candidates)
				{
					double s = dot(bow[i], cand.second);
					if(s > m){ m = s; labels[i] = static_cast<int>(cand.first); }
				}
			}
			pred[all ? string("cluster assign all") : "cluster assign L" + std::to_string(lv)] = labels; // -1 = no candidate: one extra "sense"
		}

		std::cout<<std::setw(12)<<word<<std::setw(8)<<gold.size()<<std::setw(8)<<k;
		for(const string &m : methods)
		{
			Scores s = evaluate(gold, pred[m]);
			results[m].push_back(s);
			std::ostringstream cell;
			cell<<std::fixed<<std::setprecision(2)<<s.mapped<<" / "<<s.f1<<" / "<<s.senses;
			std::cout<<std::setw(22)<<cell.str();
		}
		std::cout<<std::endl;
	}

	std::cout<<"\nmean over words: mapped accuracy, B-cubed F1, ARI, induced senses\n";
	for(const string &m : methods)
	{
		double f = 0, a = 0, mp = 0, ns = 0;
		for(const Scores &s : results[m]){ f += s.f1; a += s.ari; mp += s.mapped; ns += s.senses; }
		const double n = results[m].empty() ? 1 : results[m].size();
		std::cout<<std::setw(22)<<m<<std::fixed<<std::setprecision(3)<<mp / n<<"  "<<f / n<<"  "<<a / n<<"  "<<std::setprecision(1)<<ns / n<<"\n";
	}
	return 0;
}
