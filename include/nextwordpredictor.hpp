#pragma once

#include <brain.hpp>
#include <topicmodel.hpp>
#include <vectorspace.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

// Next-word prediction that uses the vector space of the brain, not only the cluster bigrams.
//
// Idea: every word has a sparse vector (one dimension per cluster, per brain level).
// The context (the last words) is summed up to a context vector. Every candidate word is scored by
//   log score = alpha * log P_bigram(w)  +  beta * cos(vec(w), context)  -  gamma * log P_unigram(w)
// so the cluster bigram supplies grammar/local flow and the vector space supplies topical fit.
// Candidates are the bigram successors plus the words closest to the context vector.
class NextWordPredictor
{

public:
	enum VectorSource { CoOccurrence, Clusters };
	// Documents: score *= (P_topic(w) / P_unigram(w))^beta with P_topic from the retrieved training documents (see topicmodel.hpp)
	// How the context is compared with a candidate word: cosine of vectors, or mean PPMI between context words and candidate
	enum TopicMode { Cosine, MeanPmi, Documents };

	struct Options
	{
		Options() :
			name("default"),
			topicMode(Cosine),
			topic(),
			topicSmoothing(0.1),
			order(2),
			trigramWeight(1.0),
			wittenBell(false),
			source(CoOccurrence),
			wRetrieved(0.0),
			wExact(1.0),
			wNeighbors(0.0),
			wClusters(0.0),
			wUnigram(0.02),
			neighborCount(20),
			neighborPower(2.0),
			beta(0.0),
			decay(0.8),
			topM(0),
			contextWords(8),
			levelWeights(),
			bigramLevelWeights(),
			idfPower(1.0)
		{}

		std::string name;
		TopicMode topicMode;
		TopicModel::Options topic; // retrieval options for topicMode == Documents
		double topicSmoothing;     // P_topic is mixed with this share of P_unigram before the ratio is taken
		std::size_t order;         // n-gram order for wittenBell: 2 = bigram, 3 = trigram
		double trigramWeight;      // scales the Witten-Bell trigram weight l(uv): <1 = less copying of long spans, more bigram freedom
		bool wittenBell;           // interpolate trigram -> bigram -> (neighbors, unigram) with Witten-Bell weights
		                           // instead of the fixed mixture weights; wNeighbors is then the neighbor share of the lower order
		VectorSource source;  // which vector space provides similarities: PPMI co-occurrence vectors or the brain's cluster vectors
		double wRetrieved;    // share of the retrieval n-gram distribution: continuations of the last words inside the retrieved documents
		// Mixture of next-word distributions (each normalized to 1 before mixing)
		double wExact;       // exact word bigram counts
		double wNeighbors;   // bigram distributions of the words most similar to the previous word (vector-space smoothing)
		double wClusters;    // legacy cluster bigram votes
		double wUnigram;     // unigram prior
		std::size_t neighborCount;  // K nearest words used for wNeighbors
		double neighborPower;       // neighbors are weighted with cosine^power
		// Topic fit: the mixture is multiplied by exp(beta * cos(vec(w), contextVector))
		double beta;
		double decay;        // weight decay per word of distance in the context vector
		std::size_t topM;    // additionally consider the M words closest to the context vector
		std::size_t contextWords;   // how many of the last words contribute to the context vector
		std::vector<double> levelWeights;        // per brain level: weight in the cosine similarity (empty = all 1)
		std::vector<double> bigramLevelWeights;  // per brain level: weight of cluster bigram votes (empty = 2^level)
		double idfPower;     // exponent of the IDF weighting of context words
	};

	explicit NextWordPredictor(const Brain &brain) :
		brain(brain),
		levelData(),
		bigramCache(),
		neighborCache(),
		space(),
		topicModel(),
		idf()
	{}

	// Builds sparse word vectors and the inverted cluster -> word index for each level
	void buildIndex(const VectorSpace::Options &spaceOptions = VectorSpace::Options())
	{
		space.build(brain, spaceOptions);
		topicModel.build(brain);

		const std::vector<BrainLevel> &levels = brain.getBrainLevels();
		const std::size_t vocabulary = brain.getWc().getWords().size();

		levelData.clear();
		levelData.resize(levels.size());
		bigramCache.clear();
		bigramCache.resize(levels.size());
		neighborCache.clear();
		idf.assign(vocabulary, 0.0f);

		std::vector<double> documentFrequency(vocabulary, 0.0);
		double totalClusters = 0;

		for(std::size_t l = 0; l < levels.size(); ++l)
		{
			LevelData &ld = levelData[l];
			const std::vector<ClusterIndex> &clusters = levels[l].getAllClusters();
			ld.wordVectors.assign(vocabulary, {});
			ld.clusterWords.assign(clusters.size(), {});

			for(std::size_t c = 0; c < clusters.size(); ++c)
			{
				for(const ConnectedWord &cw : brain.getCc()[clusters[c]]->getContent())
				{
					float value = cw.frequency * cw.percentage;
					if(value <= 0 || cw.word.id >= vocabulary)continue;
					ld.wordVectors[cw.word.id].push_back({static_cast<std::uint32_t>(c), value});
				}
			}

			// L2 norm + inverted index
			ld.norms.assign(vocabulary, 0.0f);
			for(std::size_t w = 0; w < vocabulary; ++w)
			{
				double sum = 0;
				for(const Entry &e : ld.wordVectors[w])sum += static_cast<double>(e.value) * e.value;
				ld.norms[w] = static_cast<float>(std::sqrt(sum));
				if(ld.norms[w] > 0)
				{
					for(const Entry &e : ld.wordVectors[w])
					{
						ld.clusterWords[e.cluster].push_back({static_cast<std::uint32_t>(w), e.value / ld.norms[w]});
					}
					documentFrequency[w] += ld.wordVectors[w].size();
				}
			}
			totalClusters += clusters.size();
		}

		for(std::size_t w = 0; w < vocabulary; ++w)
		{
			idf[w] = static_cast<float>(std::log((totalClusters + 1.0) / (documentFrequency[w] + 1.0)));
		}
	}

	// Cosine similarity of every word with the context. Only words that share a cluster get an entry.
	std::unordered_map<std::size_t, double> similarity(const std::vector<WordIndex> &context, const Options &opt) const
	{
		std::unordered_map<std::size_t, double> result;
		if(context.empty())return result;

		if(opt.source == CoOccurrence && opt.topicMode == MeanPmi)return space.pmiSum(context, opt.contextWords, opt.decay);
		if(opt.source == CoOccurrence)return space.similarity(context, opt.contextWords, opt.decay);

		const std::size_t used = std::min(context.size(), opt.contextWords);
		double weightSum = 0; // similarity is the weighted mean over levels, so it stays within [0,1]

		for(std::size_t l = 0; l < levelData.size(); ++l)
		{
			double levelWeight = opt.levelWeights.empty() ? 1.0 : (l < opt.levelWeights.size() ? opt.levelWeights[l] : 0.0);
			if(levelWeight <= 0)continue;

			const LevelData &ld = levelData[l];

			// context vector (sparse, over clusters of this level)
			std::unordered_map<std::uint32_t, double> ctxVec;
			for(std::size_t i = 0; i < used; ++i)
			{
				WordIndex w = context[context.size() - 1 - i];
				if(w.id >= ld.wordVectors.size() || ld.norms[w.id] <= 0)continue;

				double weight = std::pow(opt.decay, static_cast<double>(i)) * std::pow(std::max(0.0f, idf[w.id]), opt.idfPower);
				for(const Entry &e : ld.wordVectors[w.id])ctxVec[e.cluster] += weight * e.value / ld.norms[w.id];
			}

			double ctxNorm = 0;
			for(auto &kv : ctxVec)ctxNorm += kv.second * kv.second;
			ctxNorm = std::sqrt(ctxNorm);
			if(ctxNorm <= 0)continue;

			std::unordered_map<std::size_t, double> dot;
			for(auto &kv : ctxVec)
			{
				for(const Entry &e : ld.clusterWords[kv.first])dot[e.cluster] += kv.second * e.value; // e.cluster holds the word id here
			}
			for(auto &kv : dot)result[kv.first] += levelWeight * kv.second / ctxNorm;
			weightSum += levelWeight;
		}

		if(weightSum > 0)for(auto &kv : result)kv.second /= weightSum;

		return result;
	}

	// The K words most similar to a word (cosine in the cluster vector space)
	const std::vector<std::pair<std::size_t, double>>& neighbors(WordIndex word, const Options &opt) const
	{
		std::string signature = std::to_string(opt.neighborCount) + (opt.source == CoOccurrence ? "p" : "c");
		for(double lw : opt.levelWeights)signature += "," + std::to_string(lw);
		std::pair<std::size_t, std::string> key(word.id, signature);
		auto it = neighborCache.find(key);
		if(it != neighborCache.end())return it->second;

		Options single = opt;
		single.contextWords = 1;
		single.decay = 1.0;
		std::unordered_map<std::size_t, double> sim = similarity({word}, single);
		sim.erase(word.id);
		sim.erase(0);

		std::vector<std::pair<std::size_t, double>> ranked(sim.begin(), sim.end());
		std::size_t k = std::min(opt.neighborCount, ranked.size());
		std::partial_sort(ranked.begin(), ranked.begin() + k, ranked.end(), [](const auto &a, const auto &b)
		{
			return a.second > b.second || (a.second == b.second && a.first < b.first);
		});
		ranked.resize(k);
		return neighborCache.emplace(key, std::move(ranked)).first->second;
	}

	std::map<WordIndex,double> predict(const std::vector<WordIndex> &context, const Options &opt) const
	{
		std::map<WordIndex,double> result;
		if(context.empty())return result;

		const WordIndex prev = context.back();
		std::unordered_map<std::size_t, double> mix;
		if(opt.wittenBell)mix = wittenBellDistribution(context, opt);

		auto addNormalized = [&mix](const std::unordered_map<std::size_t, double> &dist, double weight)
		{
			double total = 0;
			for(auto &kv : dist)total += kv.second;
			if(total <= 0 || weight <= 0)return;
			for(auto &kv : dist)mix[kv.first] += weight * kv.second / total;
		};

		const auto &bigrams = brain.getWordBigrams();

		// exact word bigrams
		if(opt.wExact > 0 && !opt.wittenBell)
		{
			auto it = bigrams.find(prev.id);
			if(it != bigrams.end())
			{
				std::unordered_map<std::size_t, double> dist;
				for(auto &kv : it->second)dist[kv.first] = kv.second;
				addNormalized(dist, opt.wExact);
			}
		}

		// vector-space smoothing: successors of similar words
		if(opt.wNeighbors > 0 && !opt.wittenBell)
		{
			std::unordered_map<std::size_t, double> dist;
			double weightSum = 0;
			for(const auto &nb : neighbors(prev, opt))
			{
				auto it = bigrams.find(nb.first);
				if(it == bigrams.end())continue;
				double weight = std::pow(std::max(0.0, nb.second), opt.neighborPower);
				double total = 0;
				for(auto &kv : it->second)total += kv.second;
				for(auto &kv : it->second)dist[kv.first] += weight * kv.second / total;
				weightSum += weight;
			}
			addNormalized(dist, opt.wNeighbors);
		}

		// legacy cluster bigram
		if(opt.wClusters > 0)addNormalized(bigramVotes(prev, opt), opt.wClusters);

		// retrieval n-grams: how do the last words continue inside the documents that match the context?
		if(opt.wRetrieved > 0)
		{
			std::unordered_map<std::size_t, double> local = retrievedNgramDistribution(context, opt);
			if(!local.empty())
			{
				for(auto &kv : mix)kv.second *= (1.0 - opt.wRetrieved);
				for(auto &kv : local)mix[kv.first] += opt.wRetrieved * kv.second;
			}
		}

		// topic fit
		std::unordered_map<std::size_t, double> sim;
		const bool documentTopic = (opt.topicMode == Documents);
		if(documentTopic && (opt.beta != 0.0 || opt.topM > 0))sim = topicModel.distribution(context, opt.topic);
		else if(opt.beta != 0.0 || opt.topM > 0)sim = similarity(context, opt);

		if(opt.topM > 0 && !sim.empty())
		{
			std::vector<std::pair<double, std::size_t>> ranked;
			ranked.reserve(sim.size());
			for(auto &kv : sim)ranked.push_back({kv.second, kv.first});
			std::size_t m = std::min(opt.topM, ranked.size());
			std::partial_sort(ranked.begin(), ranked.begin() + m, ranked.end(), [](const auto &a, const auto &b)
			{
				return a.first > b.first || (a.first == b.first && a.second < b.second);
			});
			for(std::size_t i = 0; i < m; ++i)mix[ranked[i].second] += 0.0; // make it a candidate
		}

		const double totalWords = std::max(1.0, brain.getTotalWordFrequency());
		const double vocabulary = static_cast<double>(brain.getWc().getWords().size());

		for(auto &kv : mix)
		{
			std::size_t id = kv.first;
			if(id == 0)continue; // the "empty word" marks the end of the text
			double pu = (brain.getWordFrequency(WordIndex(id)) + 1.0) / (totalWords + vocabulary);
			double p = opt.wittenBell ? kv.second : kv.second + opt.wUnigram * pu;
			if(p <= 0)continue;

			double s = 0;
			auto sit = sim.find(id);
			if(sit != sim.end())s = sit->second;

			if(documentTopic)
			{
				double ratio = ((1.0 - opt.topicSmoothing) * s + opt.topicSmoothing * pu) / pu;
				result[WordIndex(id)] = p * std::pow(ratio, opt.beta);
			}
			else
			{
				result[WordIndex(id)] = p * std::exp(opt.beta * s);
			}
		}

		return result;
	}

	// Continuations of the context inside the retrieved documents (document weight * occurrences).
	// Uses the longest matching history (2 words, else 1 word). Empty if the history never occurs in these documents.
	std::unordered_map<std::size_t, double> retrievedNgramDistribution(const std::vector<WordIndex> &context, const Options &opt) const
	{
		std::unordered_map<std::size_t, double> tri, bi;
		const auto &tokens = brain.getDocumentTokens();
		const auto &documents = brain.getDocuments();
		const std::uint32_t last = static_cast<std::uint32_t>(context.back().id);
		const bool hasTwo = context.size() >= 2;
		const std::uint32_t beforeLast = hasTwo ? static_cast<std::uint32_t>(context[context.size() - 2].id) : 0;

		for(const TopicModel::RetrievedDocument &d : topicModel.retrieve(context, opt.topic))
		{
			const Brain::Document &doc = documents[d.document];
			const std::uint64_t begin = doc.offset, end = doc.offset + doc.length;
			for(std::uint64_t i = begin; i + 1 < end; ++i)
			{
				if(tokens[i] != last)continue;
				bi[tokens[i + 1]] += d.weight;
				if(hasTwo && i > begin && tokens[i - 1] == beforeLast)tri[tokens[i + 1]] += d.weight;
			}
		}

		std::unordered_map<std::size_t, double> &chosen = tri.empty() ? bi : tri;
		double total = 0;
		for(auto &kv : chosen)total += kv.second;
		for(auto &kv : chosen)kv.second /= total;
		return chosen;
	}

	// Successors of similar words: sum_n sim(prev, n)^power * P(w | n), normalized
	std::unordered_map<std::size_t, double> neighborDistribution(WordIndex prev, const Options &opt) const
	{
		std::unordered_map<std::size_t, double> dist;
		const auto &bigrams = brain.getWordBigrams();
		double weightSum = 0;
		for(const auto &nb : neighbors(prev, opt))
		{
			auto it = bigrams.find(nb.first);
			if(it == bigrams.end())continue;
			double weight = std::pow(std::max(0.0, nb.second), opt.neighborPower);
			double total = 0;
			for(auto &kv : it->second)total += kv.second;
			for(auto &kv : it->second)dist[kv.first] += weight * kv.second / total;
			weightSum += weight;
		}
		if(weightSum > 0)for(auto &kv : dist)kv.second /= weightSum;
		return dist;
	}

	// Witten-Bell interpolated n-gram distribution:
	//   P3(w|u,v) = l(uv) * ML(w|uv) + (1 - l(uv)) * P2(w|v)
	//   P2(w|v)   = l(v)  * ML(w|v)  + (1 - l(v))  * Plow(w|v)
	//   Plow(w|v) = wNeighbors * Pneighbors(w|v) + (1 - wNeighbors) * Punigram(w)
	// with l(h) = c(h) / (c(h) + distinct successors of h). The unigram part is only added for words that are
	// candidates anyway (exact, neighbor successors), the remaining unigram mass stays implicit.
	std::unordered_map<std::size_t, double> wittenBellDistribution(const std::vector<WordIndex> &context, const Options &opt) const
	{
		std::unordered_map<std::size_t, double> result;
		const WordIndex prev = context.back();
		const double totalWords = std::max(1.0, brain.getTotalWordFrequency());
		const double vocabulary = static_cast<double>(brain.getWc().getWords().size());
		auto unigram = [&](std::size_t id){ return (brain.getWordFrequency(WordIndex(id)) + 1.0) / (totalWords + vocabulary); };

		// lower order
		std::unordered_map<std::size_t, double> low;
		if(opt.wNeighbors > 0)for(auto &kv : neighborDistribution(prev, opt))low[kv.first] = opt.wNeighbors * kv.second;

		auto lambdaOf = [](const std::unordered_map<std::size_t, std::uint32_t> &successors, double &total)
		{
			total = 0;
			for(auto &kv : successors)total += kv.second;
			return total / (total + successors.size());
		};

		// bigram level
		std::unordered_map<std::size_t, double> p2;
		double l2 = 0, c2 = 0;
		const auto &bigrams = brain.getWordBigrams();
		auto bit = bigrams.find(prev.id);
		if(bit != bigrams.end())l2 = lambdaOf(bit->second, c2);
		if(bit != bigrams.end())for(auto &kv : bit->second)p2[kv.first] += l2 * kv.second / c2;
		for(auto &kv : low)p2[kv.first] += 0.0;
		for(auto &kv : p2)
		{
			auto lit = low.find(kv.first);
			double lowP = (lit != low.end() ? lit->second : 0.0) + (1.0 - opt.wNeighbors) * unigram(kv.first);
			kv.second += (1.0 - l2) * lowP;
		}

		if(opt.order < 3 || context.size() < 2)return p2;

		// trigram level
		const auto &trigrams = brain.getWordTrigrams();
		auto tit = trigrams.find(Brain::pairKey(context[context.size() - 2].id, prev.id));
		if(tit == trigrams.end())return p2;

		double c3 = 0;
		double l3 = std::min(1.0, opt.trigramWeight * lambdaOf(tit->second, c3));
		for(auto &kv : tit->second)result[kv.first] += l3 * kv.second / c3;
		for(auto &kv : p2)result[kv.first] += (1.0 - l3) * kv.second;
		for(auto &kv : result)
		{
			if(p2.find(kv.first) == p2.end())kv.second += (1.0 - l3) * (1.0 - l2) * (1.0 - opt.wNeighbors) * unigram(kv.first);
		}
		return result;
	}

	// Raw cluster-bigram votes of one word (sparse version of Brain::getNextVotes, without context smoothing)
	std::unordered_map<std::size_t, double> bigramVotes(WordIndex word, const Options &opt) const
	{
		std::unordered_map<std::size_t, double> votes;
		const std::vector<BrainLevel> &levels = brain.getBrainLevels();

		for(std::size_t l = 0; l < levels.size(); ++l)
		{
			double levelWeight = opt.bigramLevelWeights.empty() ? std::pow(2.0, static_cast<double>(l)) : (l < opt.bigramLevelWeights.size() ? opt.bigramLevelWeights[l] : 0.0);
			if(levelWeight <= 0)continue;

			const std::unordered_map<std::size_t, double> &perLevel = bigramOfLevel(l, word);
			for(auto &kv : perLevel)votes[kv.first] += kv.second * levelWeight;
		}

		return votes;
	}

	static std::vector<Options> presets()
	{
		std::vector<Options> result;

		Options exact;
		exact.name = "exact bigram";
		result.push_back(exact);

		Options clusters;
		clusters.name = "cluster bigram (sparse)";
		clusters.wExact = 0;
		clusters.wClusters = 1;
		result.push_back(clusters);

		Options clusterTopic;
		clusterTopic.name = "exact + topic(cluster vectors) b=2";
		clusterTopic.source = Clusters;
		clusterTopic.beta = 2;
		result.push_back(clusterTopic);

		for(double beta : {1.0, 2.0, 4.0})
		{
			Options o;
			o.name = "exact + topic(PPMI cosine) b=" + std::to_string(static_cast<int>(beta));
			o.beta = beta;
			result.push_back(o);
		}

		for(double beta : {0.25, 0.5, 1.0, 2.0})
		{
			Options o;
			o.name = "exact + topic(mean PMI) b=" + std::to_string(beta).substr(0, 4);
			o.topicMode = MeanPmi;
			o.beta = beta;
			result.push_back(o);
		}

		for(std::size_t words : {3, 20})
		{
			Options o;
			o.name = "exact + topic(mean PMI) b=1 ctx=" + std::to_string(words);
			o.topicMode = MeanPmi;
			o.beta = 1;
			o.contextWords = words;
			result.push_back(o);
		}

		{
			Options o;
			o.name = "exact + topic(mean PMI) b=1 +top50 cands";
			o.topicMode = MeanPmi;
			o.beta = 1;
			o.topM = 50;
			o.wUnigram = 0.1;
			result.push_back(o);
		}

		for(double w : {0.1, 0.3})
		{
			Options o;
			o.name = "exact + neighbors(PPMI) w=" + std::to_string(w).substr(0, 3);
			o.wNeighbors = w;
			result.push_back(o);
		}

		return result;
	}

	// Parses "name:key=value,key=value;name2:..." (used to sweep parameters without recompiling)
	static std::vector<Options> parse(const std::string &spec)
	{
		std::vector<Options> result;
		std::size_t start = 0;
		while(start < spec.size())
		{
			std::size_t end = spec.find(';', start);
			if(end == std::string::npos)end = spec.size();
			std::string item = spec.substr(start, end - start);
			start = end + 1;
			if(item.empty())continue;

			Options o;
			std::size_t colon = item.find(':');
			o.name = colon == std::string::npos ? item : item.substr(0, colon);
			std::string rest = colon == std::string::npos ? "" : item.substr(colon + 1);
			std::size_t p = 0;
			while(p < rest.size())
			{
				std::size_t q = rest.find(',', p);
				if(q == std::string::npos)q = rest.size();
				std::string kv = rest.substr(p, q - p);
				p = q + 1;
				std::size_t eq = kv.find('=');
				if(eq == std::string::npos)continue;
				std::string k = kv.substr(0, eq);
				double v = std::atof(kv.c_str() + eq + 1);
				if(k == "exact")o.wExact = v;
				else if(k == "neighbors")o.wNeighbors = v;
				else if(k == "clusters")o.wClusters = v;
				else if(k == "unigram")o.wUnigram = v;
				else if(k == "k")o.neighborCount = static_cast<std::size_t>(v);
				else if(k == "npow")o.neighborPower = v;
				else if(k == "beta")o.beta = v;
				else if(k == "decay")o.decay = v;
				else if(k == "topM")o.topM = static_cast<std::size_t>(v);
				else if(k == "ctx")o.contextWords = static_cast<std::size_t>(v);
				else if(k == "pmi")o.topicMode = v > 0 ? MeanPmi : Cosine;
				else if(k == "order")o.order = static_cast<std::size_t>(v);
				else if(k == "wb")o.wittenBell = v > 0;
				else if(k == "l3")o.trigramWeight = v;
				else if(k == "docs")o.topicMode = v > 0 ? Documents : Cosine;
				else if(k == "tctx")o.topic.contextWords = static_cast<std::size_t>(v);
				else if(k == "tdecay")o.topic.decay = v;
				else if(k == "tdocs")o.topic.topDocuments = static_cast<std::size_t>(v);
				else if(k == "tsharp")o.topic.sharpness = v;
				else if(k == "tsmooth")o.topicSmoothing = v;
				else if(k == "anchor")o.topic.anchorWeight = v;
				else if(k == "retr")o.wRetrieved = v;
				else if(k == "clustervec")o.source = v > 0 ? Clusters : CoOccurrence;
			}
			result.push_back(o);
		}
		return result;
	}

private:
	struct Entry
	{
		std::uint32_t cluster; // cluster position in the level (or word id in the inverted index)
		float value;
	};

	struct LevelData
	{
		std::vector<std::vector<Entry>> wordVectors;  // word -> sparse vector
		std::vector<std::vector<Entry>> clusterWords; // cluster -> (word, normalized value)
		std::vector<float> norms;
	};

	const std::unordered_map<std::size_t, double>& bigramOfLevel(std::size_t level, WordIndex word) const
	{
		auto &cache = bigramCache[level];
		auto it = cache.find(word.id);
		if(it != cache.end())return it->second;

		std::unordered_map<std::size_t, double> votes;
		const BrainLevel &bl = brain.getBrainLevels()[level];
		const auto &byWord = bl.getClustersByWordId();
		auto cit = byWord.find(word);
		if(cit != byWord.end())
		{
			for(ClusterIndex ci : cit->second)
			{
				const std::shared_ptr<Cluster> &cluster = brain.getCc()[ci];
				auto content = cluster->findContent(word);
				if(content == cluster->getContent().cend())continue;
				double activation = static_cast<double>(content->frequency) * content->percentage;
				if(activation <= 0.001)continue;
				for(const NextWord &nw : cluster->predictNext(word))
				{
					votes[nw.nextWord.id] += static_cast<double>(nw.frequency) * activation;
				}
			}
		}
		return cache.emplace(word.id, std::move(votes)).first->second;
	}

	const Brain &brain;
	std::vector<LevelData> levelData;
public:
	const VectorSpace& getSpace() const
	{
		return space;
	}

	const TopicModel& getTopicModel() const
	{
		return topicModel;
	}

	// Sparse cluster vector of a word on one brain level: (position of the cluster in the level, value)
	std::vector<std::pair<std::uint32_t, float>> clusterVector(std::size_t level, WordIndex word) const
	{
		std::vector<std::pair<std::uint32_t, float>> result;
		if(level >= levelData.size() || word.id >= levelData[level].wordVectors.size())return result;
		const LevelData &ld = levelData[level];
		if(ld.norms[word.id] <= 0)return result;
		for(const Entry &e : ld.wordVectors[word.id])result.push_back({e.cluster, e.value / ld.norms[word.id]});
		return result;
	}

	std::size_t levelCount() const
	{
		return levelData.size();
	}
private:
	mutable std::vector<std::unordered_map<std::size_t, std::unordered_map<std::size_t, double>>> bigramCache;
	mutable std::map<std::pair<std::size_t, std::string>, std::vector<std::pair<std::size_t, double>>> neighborCache;
	VectorSpace space;
	TopicModel topicModel;
	std::vector<float> idf;

}; //end class NextWordPredictor
