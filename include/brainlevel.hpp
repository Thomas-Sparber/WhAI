#pragma once

#include <cluster.hpp>
#include <clustercombination.hpp>
#include <logger.hpp>
#include <mergecandidate.hpp>
#include <pair_hasher.hpp>
#include <vector_hasher.hpp>
#include <vector_pair_hasher.hpp>
#include <wordcontainer.hpp>
#include <wordvectorcomponent.hpp>

#include <algorithm>
#include <cstdio>
#include <functional>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#include <atomic>
#include <future>
#include <iomanip>
#include <list>
#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct DefaultGetter {
    template<typename T>
    auto operator()(const T& t) const { return t; }
};

class BrainLevel
{

public:
	BrainLevel() :
		clusters(),
		clusterIndicesBySignature(),
		clustersByWordId(),
		wordClusterWeight()
	{}

	// pairFilter (optional): only word pairs for which it returns true get a cluster.
	// storeSuccessors: false = do not fill the successor table of the clusters (only the old generation uses it)
	std::vector<ClusterIndex> createClusters(const std::vector<WordIndex> &wordIndices, SourceIndex source, std::size_t attentionWindowSize, ClusterContainer &cc, WordContainer &wc,
		const std::function<bool(WordIndex, WordIndex)> *pairFilter = nullptr, bool storeSuccessors = true)
	{
		std::vector<ClusterIndex> newClusters;
		newClusters.reserve(wordIndices.size() * attentionWindowSize);

		std::size_t amountNewClusters = 0;
		std::size_t amountReusedClusters = 0;

		for(std::size_t i = 0; i < wordIndices.size(); ++i)
		{
			std::size_t attentionWindowStart = (i >= attentionWindowSize/2) ? i - attentionWindowSize/2 : 0;
			std::size_t attentionWindowEnd = (i + attentionWindowSize/2 + 1 < wordIndices.size()) ? i + attentionWindowSize/2 + 1 : wordIndices.size();

			for(std::size_t j = i+1; j < attentionWindowEnd; ++j)
			{
				WordIndex wordIndex1 = wordIndices[i];
				WordIndex wordIndex2 = wordIndices[j];
				if(pairFilter && !(*pairFilter)(wordIndex1, wordIndex2))continue;

				const std::vector<WordIndex> signature = Cluster::createSignature(wordIndex1, wordIndex2);

				ClusterIndex cluster;
				auto it = clusterIndicesBySignature.find(signature);
				if(it == clusterIndicesBySignature.end())
				{
					cluster = cc.create(std::make_shared<Cluster>(wordIndex1, wordIndex2));
					cc[cluster]->addSource(source, 1);
					clusterIndicesBySignature[signature] = cluster;
					clusters.push_back(cluster);
					newClusters.push_back(cluster);

					amountNewClusters++;

					//Logger::WRITE_TO_LOG(Logger::Debug, "Created new cluster ",cc[cluster]->to_short_string(wc));
				}
				else
				{
					cluster = it->second;
					cc[cluster]->addSource(source, 1);
					newClusters.push_back(cluster);

					amountReusedClusters++;
				}

				for(std::size_t k = attentionWindowStart; k < attentionWindowEnd; ++k)
				{
					WordIndex nextCluster = wc.getEmptyWordIndex();
					if(k+1 < wordIndices.size())nextCluster = wordIndices[k+1];
					cc[cluster]->addContent(wordIndices[k], 1, 1);
					if(storeSuccessors)cc[cluster]->addNextWord(wordIndices[k], nextCluster, 1);
					storeClusterByWord(cluster, wordIndices[k], 1, 1);
				}
			}
		}

		for(size_t i = 0; i < newClusters.size(); ++i)
		{
			cc[newClusters[i]]->calculatePercentages();
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "Finished creating clusters: ",std::setw(10),newClusters.size(),", ",std::setw(10),amountNewClusters," new, ",std::setw(10),amountReusedClusters," reused");

		return newClusters;
	}

	void insertClusters(const std::vector<ClusterIndex> &newClusters, ClusterContainer &cc)
	{
		std::size_t merged = 0;
		std::size_t newCreated = 0;
		std::size_t skipped = 0;

		for(ClusterIndex cluster : newClusters)
		{
			const std::vector<WordIndex> &signature = cc[cluster]->getSignature();

			const std::vector<ConnectedWord> &newContent = cc[cluster]->getContent();
				
			auto it = clusterIndicesBySignature.find(signature);

			if(it == clusterIndicesBySignature.end())
			{
				newCreated++;
				ClusterIndex newCluster = cc.create(std::make_shared<Cluster>(*cc[cluster]));

				clusterIndicesBySignature[signature] = newCluster;
				clusters.push_back(newCluster);

				storeClusterByWord(newCluster, newContent);
			}
			else
			{
				ClusterIndex existingClusterId = it->second;
				if(existingClusterId == cluster)
				{
					skipped++;
					continue;
				}

				merged++;

				std::shared_ptr<Cluster> existingCluster = cc[existingClusterId];

				existingCluster->addContent(newContent);
				existingCluster->addNextWords(cc[cluster]->getNextWords());
				existingCluster->addSources(cc[cluster]->getSources());
				storeClusterByWord(existingClusterId, newContent);
				
				existingCluster->calculatePercentages();
			}
		}

		rebuildIndices(cc);

		Logger::WRITE_TO_LOG(Logger::Debug, "Clusters inserted: ",newCreated," new, ",merged," merged, ",skipped," skipped");
	}

	const std::vector<ClusterIndex>& getAllClusters() const
	{
		return clusters;
	}

	void setClusters(const std::vector<ClusterIndex> &newClusters, const ClusterContainer &cc)
	{
		clusters = newClusters;
		rebuildIndices(cc);
	}

	void clearClusters(const ClusterContainer &cc)
	{
		Logger::WRITE_TO_LOG(Logger::Debug, "Cleaning up clusters: ",clusters.size());

		clusters.clear();

		rebuildIndices(cc);
	}

	void cleanup(std::unordered_map<ClusterIndex,ClusterIndex> replacements, const ClusterContainer &cc)
	{
		for(ClusterIndex &cluster : clusters)
		{
			auto it = replacements.find(cluster);
			if(it != replacements.end())
			{
				cluster = it->second;
			}
		}

		rebuildIndices(cc);
	}

	template <typename Container, typename Getter = DefaultGetter>
	float computeMean(const Container& values, Getter getValue = Getter())
	{
		double sum = 0;
		for(const auto& item : values)
		{
			sum += getValue(item);
		}
		return static_cast<float>(sum / values.size());
	}

	template <typename Container, typename Getter = DefaultGetter>
	float computeVariance(const Container& values, float mean, Getter getValue = Getter())
	{
		double sqDiff = 0;
		for(const auto& item : values)
		{
			float value = static_cast<float>(getValue(item));
			sqDiff += (value - mean) * (value - mean);
		}
		return static_cast<float>(sqDiff / values.size());
	}

	template <typename Container, typename Getter = DefaultGetter>
	float computeStdDev(const Container& values, float mean, Getter getValue = Getter())
	{
		return std::sqrt(computeVariance(values, mean, getValue));
	}

	std::size_t findElbowCutoffForFrequencies(const std::vector<std::pair<WordIndex, size_t>> &wordFrequencies) const
	{
		if(wordFrequencies.size() < 3)return 0;

		double x1 = 0;
		double y1 = wordFrequencies.front().second;
		double x2 = wordFrequencies.size() - 1;
		double y2 = wordFrequencies.back().second;

		double maxDistance = -1.0;
		size_t bestIndex = 0;

		for(size_t i = 0; i < wordFrequencies.size(); ++i)
		{
			double x0 = i;
			double y0 = wordFrequencies[i].second;

			double numerator = std::abs((y2 - y1) * x0 - (x2 - x1) * y0 + x2 * y1 - y2 * x1);
			double denominator = std::sqrt(std::pow(y2 - y1, 2) + std::pow(x2 - x1, 2));
			double distance = numerator / denominator;

			if(distance > maxDistance)
			{
				maxDistance = distance;
				bestIndex = i;
			}
		}
		
		Logger::WRITE_TO_LOG(Logger::Debug, "Geometric elbow found at: ",wordFrequencies[bestIndex].first," index: ",bestIndex);
		return bestIndex;
	}

	// resident memory of the process in MB (Linux), for debug logs
	static std::size_t residentMB()
	{
		std::size_t pages = 0, resident = 0;
		std::FILE *f = std::fopen("/proc/self/statm", "r");
		if(f){ if(std::fscanf(f, "%zu %zu", &pages, &resident) != 2)resident = 0; std::fclose(f); }
		return resident * 4096 / (1024 * 1024);
	}

	// Options of one dreaming pass. The defaults reproduce the original behavior.
	struct DreamPassOptions
	{
		DreamPassOptions() :
			crossSourceOnly(false),
			requireNewSources(false),
			candidatesPerWord(0),
			skipFrequentWords(true),
			useElbow(true),
			cosineSimilarity(false),
			minScore(0.15f),
			prefilterCandidates(false),
			stopwords(),
			stripContentStopwords(false),
			maxSignature(0),
			wordVectors(),
			avoidSingleSourceMerge(false),
			cleanCandidateIndex(false),
			maxEpochs(0),
			releaseIntermediateClusters(false),
			syntacticTokens(),
			syntacticWeight(1.0f)
		{}

		bool crossSourceOnly;          // never merge clusters that share a source
		bool requireNewSources;        // a merge must add sources: neither source set may contain the other
		std::size_t candidatesPerWord; // how many of the strongest clusters per word are compared pairwise (0 = max(mean - std, 5))
		bool skipFrequentWords;        // skip words that occur in more than mean + std clusters
		bool useElbow;                 // stop each epoch at the "natural cut-off"; false = merge all candidates >= min score
		bool cosineSimilarity;         // compare clusters by the cosine of their idf weighted content instead of Cluster::compare
		float minScore;                // candidates below this similarity are never merged
		bool prefilterCandidates;      // filter excluded clusters out before the best X clusters per word are chosen
		std::shared_ptr<const std::unordered_set<WordIndex>> stopwords; // replaces the elbow stopwords (level 0) if set
		bool stripContentStopwords;    // stopwords do not count in the content similarity (cosine and vector similarity)
		std::size_t maxSignature;      // 0 = unlimited; never create a cluster with a larger signature
		// word -> sparse vector (dimension, value). If set, clusters are compared by the cosine of their content
		// vectors sum(weight * idf * vector(word)) instead of their words (e.g. PPMI vectors or concept vectors)
		std::shared_ptr<const std::vector<std::vector<std::pair<std::uint32_t, float>>>> wordVectors;
		bool avoidSingleSourceMerge;   // never merge two clusters that both come from the same single source
		// rebuild the word -> cluster index before the pass. createClusters() adds one entry with weight 1 per occurrence
		// of a word pair, so the "best X clusters per word" were duplicates and arbitrary ties until the next rebuild
		bool cleanCandidateIndex;
		// 0 = merge until nothing changes; 1 = one merge epoch per level, so that level n means "merged n-1 times"
		std::size_t maxEpochs;
		// free content, successors and sources of clusters that were created and merged again in the same pass.
		// Saves memory, but is not identical to the original: if a later epoch creates the same signature again,
		// the original adds to the full old cluster, with this option to an emptied one. Off = original behavior.
		bool releaseIntermediateClusters;
		// syntactic tokens (punctuation and closed-class function words, see Brain::syntacticTokenSet): their idf in the
		// content similarity is multiplied by syntacticWeight (0 = they do not count). Separate from the stopwords,
		// which also contain frequent topic words (e.g. "apple" in a corpus about apples).
		std::shared_ptr<const std::unordered_set<WordIndex>> syntacticTokens;
		float syntacticWeight;
	};

	typedef std::vector<std::pair<std::uint32_t, float>> SparseVector;

	// content vector of a cluster in the space of the word vectors (normalized, at most 64 strongest dimensions)
	static SparseVector clusterVector(const Cluster &cluster, const std::vector<float> &idf, const DreamPassOptions &options)
	{
		std::unordered_map<std::uint32_t, double> sum;
		const auto &vectors = *options.wordVectors;
		for(const ConnectedWord &c : const_cast<Cluster&>(cluster).getContent())
		{
			if(c.word.id >= vectors.size())continue;
			double weight = static_cast<double>(c.frequency) * c.percentage * (idf.empty() || c.word.id >= idf.size() ? 1.0f : idf[c.word.id]);
			if(weight <= 0)continue;
			for(const auto &e : vectors[c.word.id])sum[e.first] += weight * e.second;
		}
		SparseVector all(sum.begin(), sum.end());
		const std::size_t keep = std::min<std::size_t>(64, all.size());
		std::partial_sort(all.begin(), all.begin() + keep, all.end(), [](const auto &a, const auto &b){ return a.second > b.second || (a.second == b.second && a.first < b.first); });
		// a new vector of exactly the kept size: resize() would keep the capacity of all dimensions (~90k cached vectors)
		SparseVector v(all.begin(), all.begin() + keep);
		double norm = 0;
		for(const auto &e : v)norm += static_cast<double>(e.second) * e.second;
		norm = std::sqrt(norm);
		for(auto &e : v)e.second = norm > 0 ? static_cast<float>(e.second / norm) : 0.0f;
		std::sort(v.begin(), v.end());
		return v;
	}

	static float sparseDot(const SparseVector &a, const SparseVector &b)
	{
		double dot = 0;
		auto i = a.begin();
		auto j = b.begin();
		while(i != a.end() && j != b.end())
		{
			if(i->first == j->first){ dot += static_cast<double>(i->second) * j->second; ++i; ++j; }
			else if(i->first < j->first)++i;
			else ++j;
		}
		return static_cast<float>(dot);
	}

	// Cosine of the idf weighted content vectors (content weight = frequency * percentage)
	static float cosine(const Cluster &a, const Cluster &b, const std::vector<float> &idf)
	{
		const std::vector<ConnectedWord> &ca = const_cast<Cluster&>(a).getContent();
		const std::vector<ConnectedWord> &cb = const_cast<Cluster&>(b).getContent();
		auto weight = [&idf](const ConnectedWord &c)
		{
			float w = idf.empty() || c.word.id >= idf.size() ? 1.0f : idf[c.word.id];
			return static_cast<double>(c.frequency) * c.percentage * w;
		};
		double dot = 0, na = 0, nb = 0;
		for(const ConnectedWord &c : ca){ double w = weight(c); na += w * w; }
		for(const ConnectedWord &c : cb){ double w = weight(c); nb += w * w; }
		auto i = ca.begin();
		auto j = cb.begin();
		while(i != ca.end() && j != cb.end())
		{
			if(i->word == j->word){ dot += weight(*i) * weight(*j); ++i; ++j; }
			else if(i->word < j->word)++i;
			else ++j;
		}
		if(na <= 0 || nb <= 0)return 0.0f;
		return static_cast<float>(dot / std::sqrt(na * nb));
	}

	// idf of every word over the content of the given clusters
	static std::vector<float> contentIdf(const std::vector<ClusterIndex> &clusters, const ClusterContainer &cc)
	{
		std::vector<float> df;
		for(ClusterIndex c : clusters)
		{
			for(const ConnectedWord &cw : cc[c]->getContent())
			{
				if(df.size() <= cw.word.id)df.resize(cw.word.id + 1, 0.0f);
				df[cw.word.id] += 1.0f;
			}
		}
		const float n = static_cast<float>(clusters.size());
		for(float &d : df)d = d > 0 ? std::log((n + 1.0f) / (d + 0.5f)) : 0.0f;
		return df;
	}

	// true if every source of a is also a source of b
	static bool sourcesSubset(const Cluster &a, const Cluster &b)
	{
		const std::vector<Source> &sa = const_cast<Cluster&>(a).getSources();
		const std::vector<Source> &sb = const_cast<Cluster&>(b).getSources();
		auto j = sb.begin();
		for(const Source &s : sa)
		{
			while(j != sb.end() && j->source < s.source)++j;
			if(j == sb.end() || !(j->source == s.source))return false;
		}
		return true;
	}

	// true if both clusters share at least one source (sources are sorted by source index)
	static bool shareSource(const Cluster &a, const Cluster &b)
	{
		const std::vector<Source> &sa = const_cast<Cluster&>(a).getSources();
		const std::vector<Source> &sb = const_cast<Cluster&>(b).getSources();
		auto i = sa.begin();
		auto j = sb.begin();
		while(i != sa.end() && j != sb.end())
		{
			if(i->source == j->source)return true;
			if(i->source < j->source)++i;
			else ++j;
		}
		return false;
	}

	std::vector<MergeCandidate> calculateMergeCandidates(const std::vector<ClusterIndex> &currentClusters, const std::unordered_set<WordIndex> &stopWordsSet, const ClusterContainer &cc, const WordContainer &/*wc*/, const DreamPassOptions &options = DreamPassOptions())
	{
		std::size_t estimatedCandidates = currentClusters.size() * 100;
		std::size_t maxPossible = (currentClusters.size() * (currentClusters.size() - 1)) / 2;

		std::size_t candidatesCapacity = std::min(estimatedCandidates, maxPossible);


		std::vector<MergeCandidate> candidates;
		candidates.reserve(candidatesCapacity);

		std::vector<float> idf;
		if(options.cosineSimilarity || options.wordVectors)idf = contentIdf(currentClusters, cc);
		if(options.syntacticTokens)
		{
			for(WordIndex w : *options.syntacticTokens)if(w.id < idf.size())idf[w.id] *= options.syntacticWeight;
		}
		if(options.stripContentStopwords)
		{
			for(WordIndex w : stopWordsSet)if(w.id < idf.size())idf[w.id] = 0.0f;
			if(options.stopwords)for(WordIndex w : *options.stopwords)if(w.id < idf.size())idf[w.id] = 0.0f;
		}

		// vector similarity: one content vector per cluster and epoch
		std::vector<SparseVector> vectorCache;
		if(options.wordVectors)
		{
			vectorCache.resize(cc.size());
			#pragma omp parallel for schedule(dynamic, 256)
			for(std::size_t i = 0; i < currentClusters.size(); ++i)
			{
				vectorCache[currentClusters[i].id] = clusterVector(*cc[currentClusters[i]], idf, options);
			}
		}

		std::vector<bool> isActive(cc.size(), false);
		for(ClusterIndex cluster : currentClusters)isActive[cluster.id] = true;

		std::vector<std::uint64_t> pairs; // phase 1: candidate pairs (lower cluster id << 32 | higher cluster id)

		bool findStopWords = (stopWordsSet.size() > 0);
		auto isStopWord = [&stopWordsSet](WordIndex word)
		{
			return stopWordsSet.find(word) != stopWordsSet.end();
		};
		std::vector<bool> hasStopwordRef(cc.size(), false);
		if(findStopWords)
		{
			for(ClusterIndex idx : currentClusters)
			{
				std::shared_ptr<Cluster> c = cc[idx];
				if(c->getReferencesSize() == 2)
				{
					for(WordIndex ref : c->getReferences())
					{
						if(isStopWord(ref))
						{
							hasStopwordRef[idx.id] = true;
							break;
						}
					}
				}
			}
		}

		float meanWordConnections = computeMean(wordClusterWeight, [](const auto &v) { return static_cast<float>(v.second.size()); });
		float stdDevWordConnections = computeStdDev(wordClusterWeight, meanWordConnections, [](const auto &v) { return static_cast<float>(v.second.size()); });
		std::size_t tooManyWordConnections = static_cast<std::size_t>(std::max(meanWordConnections + stdDevWordConnections, 5.0f));
		std::size_t bestXClustersPerWord = static_cast<std::size_t>(std::max(meanWordConnections - stdDevWordConnections, 5.0f));
		if(options.candidatesPerWord > 0)bestXClustersPerWord = options.candidatesPerWord;
		if(!options.skipFrequentWords)tooManyWordConnections = SIZE_MAX;
		sortClusterWeights();

		std::atomic<std::size_t> comparedPairs(0), skippedWords(0);
		std::size_t stopwordClusters = 0;
		for(ClusterIndex idx : currentClusters)if(hasStopwordRef[idx.id])++stopwordClusters;

		std::vector<decltype(wordClusterWeight.begin())> iterators;
		iterators.reserve(wordClusterWeight.size());
		for(auto it = wordClusterWeight.begin(); it != wordClusterWeight.end(); ++it)
		{
			iterators.push_back(it);
		}

		//Compare all clusters with each other
		#pragma omp parallel
		{
			std::vector<std::uint64_t> localPairs;
			localPairs.reserve(1000);

			#pragma omp for schedule(dynamic, 64)
			for(size_t idx = 0; idx < iterators.size(); ++idx)
			{
				auto it = iterators[idx];

				if(findStopWords && isStopWord(it->first))
				{
					//if(t == 0)Logger::WRITE_TO_LOG(Logger::Debug, "Ignoring stopword ",wc[it->first]);
					continue;
				}

				// prefilterCandidates: remove inactive clusters and clusters with stopword references before the best X are chosen,
				// otherwise they occupy the best X places and are skipped afterwards
				std::vector<std::pair<ClusterIndex,float>> filteredList;
				if(options.prefilterCandidates)
				{
					for(const auto &entry : it->second)
					{
						if(entry.first.id >= isActive.size() || !isActive[entry.first.id])continue;
						if(findStopWords && hasStopwordRef[entry.first.id])continue;
						if(!filteredList.empty() && filteredList.back().first == entry.first)continue;
						filteredList.push_back(entry);
					}
				}
				const std::vector<std::pair<ClusterIndex,float>>& clusterList = options.prefilterCandidates ? filteredList : it->second;
				//Logger::WRITE_TO_LOG(Logger::Debug, "Calculating similarity: ",std::setw(10),i,"/",std::setw(10),toCombine.size());

				if(clusterList.size() > tooManyWordConnections){ ++skippedWords; continue; }	//TODO check if good

				for(size_t i = 0; i < clusterList.size() && i < bestXClustersPerWord; ++i)
				{
					if(!isActive[clusterList[i].first.id])
					{
						//Logger::WRITE_TO_LOG(Logger::Debug, "Cluster",clusterList[i].first," not active");
						continue;
					}

					if(findStopWords && hasStopwordRef[clusterList[i].first.id])continue;

					Cluster *c1 = cc[clusterList[i].first].get();
					if(!c1)
					{
						Logger::WRITE_TO_LOG(Logger::Error, "Ouch. it->first: ",it->first,", i:",i);
						continue;
					}

					for(size_t j = i + 1; j < clusterList.size() && j < bestXClustersPerWord; ++j)
					{
						if(!isActive[clusterList[j].first.id])
						{
							//Logger::WRITE_TO_LOG(Logger::Debug, "Cluster",clusterList[j].first," not active");
							continue;
						}

						if(clusterList[i].first != clusterList[j].first)
						{							
							if(findStopWords && hasStopwordRef[clusterList[j].first.id])continue;

							Cluster *c2 = cc[clusterList[j].first].get();
							if(!c2)
							{
								Logger::WRITE_TO_LOG(Logger::Error, "Ouch. it->first: ",it->first,", j:",j);
								continue;
							}

							// phase 1 only collects the pair; duplicates are removed by sorting, then phase 2 compares every pair once
							// (a global hash set of all compared pairs needed ~50 bytes per pair, a sorted key list needs 8)
							std::uint64_t minId = std::min(clusterList[i].first.id, clusterList[j].first.id);
							std::uint64_t maxId = std::max(clusterList[i].first.id, clusterList[j].first.id);
							localPairs.push_back((minId << 32) | maxId);
						}
					}
				}
			}

			#pragma omp critical
			{
				pairs.insert(pairs.end(), localPairs.begin(), localPairs.end());
			}
		}

		std::sort(pairs.begin(), pairs.end());
		pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());

		// phase 2: filters and similarity of every distinct pair
		#pragma omp parallel
		{
			std::vector<MergeCandidate> localCandidates;
			localCandidates.reserve(1000);

			#pragma omp for schedule(dynamic, 4096)
			for(std::size_t p = 0; p < pairs.size(); ++p)
			{
				ClusterIndex first(static_cast<std::size_t>(pairs[p] >> 32));
				ClusterIndex second(static_cast<std::size_t>(pairs[p] & 0xFFFFFFFFULL));
				Cluster *c1 = cc[first].get();
				Cluster *c2 = cc[second].get();
				{
					{
						{
							// optional: only merge clusters that come from different sources (cross-document abstraction)
							if(options.crossSourceOnly && shareSource(*c1, *c2))continue;
							if(options.requireNewSources && (sourcesSubset(*c1, *c2) || sourcesSubset(*c2, *c1)))continue;
							if(options.maxSignature > 0 && c1->getSignature().size() + c2->getSignature().size() > options.maxSignature)continue;
							if(options.avoidSingleSourceMerge)
							{
								const auto &s1 = c1->getSources();
								const auto &s2 = c2->getSources();
								if(s1.size() == 1 && s2.size() == 1 && s1[0].source == s2[0].source)continue;
							}

							float similarity;
							// always compare in the same direction (lower cluster id first), independent of the thread
							++comparedPairs;
							if(options.wordVectors)similarity = sparseDot(vectorCache[first.id], vectorCache[second.id]);
							else if(options.cosineSimilarity)similarity = cosine(*c1, *c2, idf);
							else similarity = c1->compare(*c2); // first < second: always the same direction
							//Logger::WRITE_TO_LOG(Logger::Debug, "Compare result (calc): ",similarity,", ",c1->to_short_string(wc)," <=> ",c2->to_short_string(wc));


							if(similarity > 1.0f || similarity < 0.0f)
							{
								Logger::WRITE_TO_LOG(Logger::Error, "WTF? similarity ",similarity);
							}

							if(similarity > 0.1f)
							{
								localCandidates.push_back({first, second, similarity});
							}
						}
					}
				}
			}

			#pragma omp critical
			{
				candidates.insert(candidates.end(), localCandidates.begin(), localCandidates.end());
			}
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "Memory after candidate search: ",residentMB()," MB (",candidates.size()," candidates, vector cache ",vectorCache.size()," slots)");
		Logger::WRITE_TO_LOG(Logger::Debug, "Candidate search: ",currentClusters.size()," clusters, ",stopwordClusters," with a stopword reference (excluded), ",
			iterators.size()," words, ",skippedWords.load()," skipped as too frequent (> ",tooManyWordConnections," clusters), ",
			bestXClustersPerWord," clusters per word, ",comparedPairs.load()," pairs compared, ",candidates.size()," candidates");

		return candidates;
	}

	std::size_t findElbowCutoff(const std::vector<MergeCandidate> &candidates, float minScore, float minMergesPercent=0.05)
	{
		std::size_t minMerges = candidates.size() * minMergesPercent;
		size_t maxAllowedMerges = candidates.size();//std::max<size_t>(1, candidates.size() * 0.5);
		if(candidates.size() < 2)
		{
			return maxAllowedMerges;
		}

		std::vector<float> deltas;
		deltas.reserve(maxAllowedMerges);

		for(size_t i = 0; i < maxAllowedMerges && i < candidates.size() - 1; ++i)
		{
			float delta = candidates[i].score - candidates[i+1].score;
			//Logger::WRITE_TO_LOG(Logger::Debug, "Score: ",candidates[i].score);
			deltas.push_back(delta);
		}

		float meanDelta = computeMean(deltas);
		float stdDevDelta = computeStdDev(deltas, meanDelta);

		size_t cutOffIndex = maxAllowedMerges;
		float threshold = meanDelta + (2.0f * stdDevDelta); //95% confidence interval

		for(size_t i = 0; i < deltas.size(); ++i)
		{
			//Logger::WRITE_TO_LOG(Logger::Debug, deltas[i]," > ",threshold);
			if(deltas[i] > threshold && i >= minMerges)
			{
				cutOffIndex = i + 1;
				Logger::WRITE_TO_LOG(Logger::Debug, "Natural cut-off found at index ",cutOffIndex," (Delta: ",deltas[i],")");
				return cutOffIndex;
			}

			if(candidates[i].score < minScore)
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "Min score ",minScore," reached at index ",i);
				return i;
			}
		}

		if(stdDevDelta < 0.001f && candidates.size() >= maxAllowedMerges && candidates[maxAllowedMerges-1].score > 0.9f)
		{
			Logger::WRITE_TO_LOG(Logger::Debug, "Perfect matches found. Forced merging of ", maxAllowedMerges, " candidates.");
			return cutOffIndex;
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "No distinct similarities found. Stopping dream. meanDealta:",meanDelta,", stdDevDelta:",stdDevDelta);
		return 0;
	}

	std::unordered_set<WordIndex> getStopWords(const WordContainer &wc) const
	{
		std::vector<std::pair<WordIndex, size_t>> wordFrequencies;
		for(auto const& [wordId, clusterList] : clustersByWordId)
		{
			wordFrequencies.push_back({wordId, clusterList.size()});
		}

		std::sort(wordFrequencies.begin(), wordFrequencies.end(), [](auto &a, auto &b) { return a.second > b.second; });

		//for(const std::pair<WordIndex, size_t> wordFrequency : wordFrequencies)
		//{
		//	Logger::WRITE_TO_LOG(Logger::Debug, wc[wordFrequency.first],": ",wordFrequency.second);
		//}

		std::unordered_set<WordIndex> stopWordSet;
		std::string stopWordsString;
		size_t stopWordCutoff = findElbowCutoffForFrequencies(wordFrequencies);

		for(std::size_t i = 0; i < stopWordCutoff; ++i)
		{
			if(i != 0)stopWordsString += ", ";
			stopWordsString += wc[wordFrequencies[i].first];

			stopWordSet.insert(wordFrequencies[i].first);
		}

		if(wordFrequencies.size() != 0)
		{
			Logger::WRITE_TO_LOG(Logger::Debug, "Stopwords ",stopWordsString," (",stopWordSet.size(),"/",wordFrequencies.size()," = ",stopWordSet.size()*100/wordFrequencies.size(),"%)");
		}

		return stopWordSet;
	}

	std::vector<ClusterIndex> dream(bool findStopWords, const WordContainer &wc, ClusterContainer &cc, const DreamPassOptions &options = DreamPassOptions())
	{
		if(options.cleanCandidateIndex)rebuildIndices(cc);
		Logger::WRITE_TO_LOG(Logger::Debug, "BrainLevel is dreaming... merging clusters.");

		std::shared_mutex percentagesMutex;
		std::unordered_map<std::pair<std::vector<WordIndex>*,std::vector<WordIndex>*>,double,vector_pair_hasher> percentages;

		std::vector<ClusterIndex> currentClusters = clusters;
		const std::size_t firstNewCluster = cc.size(); // clusters with a higher index are created during this pass
		std::vector<bool> touchedClusters;

		int keepDreaming = true;
		int epochCounter = 1;

		std::unordered_set<WordIndex> stopWordsSet;
		if(findStopWords)
		{
			if(options.stopwords)stopWordsSet = *options.stopwords;
			else stopWordsSet = getStopWords(wc);
		}

		const float minScore = options.minScore;

		while(keepDreaming)
		{
			Logger::WRITE_TO_LOG(Logger::Debug, "Dreaming epoch ",epochCounter,": ",currentClusters.size()," clusters.");

			std::vector<MergeCandidate> candidates = calculateMergeCandidates(currentClusters, stopWordsSet, cc, wc, options);

			if(candidates.size() == 0)
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "No more merge candidates. Stopping dream.");
				break;
			}

			Logger::WRITE_TO_LOG(Logger::Debug, candidates.size()," merge candidates");

			float avgScore = 0;
			for(const auto& cand : candidates) avgScore += cand.score;
			if(!candidates.empty()) avgScore /= candidates.size();
			Logger::WRITE_TO_LOG(Logger::Debug, "Average candidate score: ",avgScore);

			//Sort clusters to merge
			// Total order (score, then cluster ids): candidates are collected by several threads in arbitrary order,
			// ties must not depend on that order, otherwise dreaming is not reproducible
			std::sort(candidates.begin(), candidates.end(), [](const MergeCandidate& a, const MergeCandidate& b)
			{
				if(a.score != b.score)return a.score > b.score;
				if(a.c1 != b.c1)return a.c1 < b.c1;
				return a.c2 < b.c2;
			});

			if(candidates[0].score < minScore)
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "Best score too low. Stopping dream.");
				break;
			}

			Logger::WRITE_TO_LOG(Logger::Debug, candidates.size()," candidates remaining for searching elbow index, highest score: ",candidates[0].score,", lowest: ",candidates[candidates.size()-1].score);

			size_t elbowIndex = 0;
			if(options.useElbow)elbowIndex = findElbowCutoff(candidates, minScore);
			else while(elbowIndex < candidates.size() && candidates[elbowIndex].score >= minScore)++elbowIndex;

			if(elbowIndex == 0)
			{
				break;
			}

			std::vector<bool> alreadyMerged(cc.size() + elbowIndex, false);
			std::vector<ClusterIndex> epochResult;

			for(size_t i = 0; i < elbowIndex; ++i)
			{
				auto& candidate = candidates[i];

				//Check if already combined
				if(alreadyMerged[candidate.c1.id] || alreadyMerged[candidate.c2.id]) continue;

				//Create new cluster instead of merging original clusters
				auto metaCluster = std::make_shared<Cluster>();

				metaCluster->setReferences(cc[candidate.c1]->getReferences(), cc[candidate.c2]->getReferences());

				const std::vector<WordIndex> &signature = metaCluster->getSignature();

				ClusterIndex metaIndex;
				auto it = clusterIndicesBySignature.find(signature);
				if(it == clusterIndicesBySignature.end())
				{
					metaIndex = cc.create(metaCluster);
					clusterIndicesBySignature[signature] = metaIndex;
					clusters.push_back(metaIndex);

					//Logger::WRITE_TO_LOG(Logger::Debug, "New merged cluster: ",metaCluster->to_short_string(wc));
				}
				else
				{
					metaIndex = it->second;
					metaCluster = cc[metaIndex];

					//Logger::WRITE_TO_LOG(Logger::Debug, "Existing merged cluster: ",metaCluster->to_short_string(wc));
				}

				metaCluster->addContent(cc[candidate.c1]->getContent(), cc[candidate.c2]->getContent());
				metaCluster->addNextWords(cc[candidate.c1]->getNextWords(), cc[candidate.c2]->getNextWords());
				metaCluster->addSources(cc[candidate.c1]->getSources(), cc[candidate.c2]->getSources());
				storeClusterByWord(metaIndex, metaCluster->getContent());
				
				metaCluster->calculatePercentages();

				epochResult.push_back(metaIndex);

				// intermediate clusters of this pass that went into the new cluster are not used anymore
				for(ClusterIndex merged : {candidate.c1, candidate.c2})
				{
					if(options.releaseIntermediateClusters && merged.id >= firstNewCluster && merged != metaIndex)cc[merged]->releaseMemory();
				}

				alreadyMerged[metaIndex.id] = true;
				alreadyMerged[candidate.c1.id] = true;
				alreadyMerged[candidate.c2.id] = true;
			}

			for(const auto& originalCluster : currentClusters)
			{
				if(!alreadyMerged[originalCluster.id])
				{
					epochResult.push_back(originalCluster);
				}
			}

			if(touchedClusters.size() < cc.size())touchedClusters.resize(cc.size(), false);
			for(std::size_t i = 0; i < alreadyMerged.size(); ++i)
			{
				if(alreadyMerged[i])touchedClusters[i] = true;
			}

			if(epochResult.size() == currentClusters.size())
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "No merges happened in this epoch. Dream finished.");
				break;
			}

#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
			Logger::WRITE_TO_LOG(Logger::Debug, "Dreaming epoch finished. Now ",epochResult.size()," Clusters. Memory ",residentMB()," MB resident, ",
				mallinfo2().uordblks / (1024 * 1024)," MB heap in use, cluster container ",cc.size());
#else
			Logger::WRITE_TO_LOG(Logger::Debug, "Dreaming epoch finished. Now ",epochResult.size()," Clusters. Memory ",residentMB()," MB, cluster container ",cc.size());
#endif

#if defined(__GLIBC__)
			// many small vectors are freed every epoch (released intermediate clusters, rebuilt indices):
			// give the free heap back to the system, otherwise the resident memory keeps growing
			malloc_trim(0);
#endif

			currentClusters = epochResult;
			epochCounter++;
			if(options.maxEpochs > 0 && static_cast<std::size_t>(epochCounter) > options.maxEpochs)break;
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "Epoches finished. Now ",currentClusters.size()," Clusters. Cleaning up orphans.");

		currentClusters.erase(
			std::remove_if(currentClusters.begin(), currentClusters.end(), [&touchedClusters](ClusterIndex cluster) {
				return (cluster.id >= touchedClusters.size() || !touchedClusters[cluster.id]);
			}),
			currentClusters.end()
		);

		clusters.erase(
			std::remove_if(clusters.begin(), clusters.end(), [&touchedClusters](ClusterIndex cluster) {
				return (cluster.id < touchedClusters.size() && touchedClusters[cluster.id]);
			}),
			clusters.end()
		);

		rebuildIndices(cc);

		Logger::WRITE_TO_LOG(Logger::Debug, "Dreaming finished. Now ",currentClusters.size()," Clusters.");

		return currentClusters;
	}

	std::vector<WordVectorComponent> createVectorForWord(WordIndex word, const ClusterContainer &cc) const
	{
		std::vector<WordVectorComponent> result(clusters.size());

		for(std::size_t i = 0; i < clusters.size(); ++i)
		{
			float length = 0.0f;

			auto it = cc[clusters[i]]->findContent(word);
			if(it != cc[clusters[i]]->getContent().cend())
			{
				length += it->frequency * it->percentage;
			}

			result[i].cluster = clusters[i];
			result[i].length = length;
		}

		return result;
	}

	std::map<WordIndex, double> predictNext(WordIndex currentWord, const std::vector<WordVectorComponent> &wordVector, const ClusterContainer& cc) const
	{
		std::map<WordIndex, double> predictions;

		for(const WordVectorComponent &component : wordVector)
		{
			if(component.length > 0.001f)
			{
				if(std::shared_ptr<Cluster> clusterPtr = cc[component.cluster])
				{
					for(const NextWord &entry : clusterPtr->predictNext(currentWord))
					{
						double weight = static_cast<double>(entry.frequency);
						predictions[entry.nextWord] += weight * component.length;
					}
				}
			}
		}

		//double totalWeight = 0.0;
		//for(auto const& [id, w] : predictions) totalWeight += w;
		//for(auto& [id, w] : predictions) w /= totalWeight;

		return predictions;
	}

	void storeClusterByWord(ClusterIndex cluster, WordIndex content, std::size_t frequency, float percentage)
	{
		auto mainIt = clustersByWordId.find(content);

		if(mainIt == clustersByWordId.end())
		{
			clustersByWordId[content] = { cluster };
		}
		else
		{
			std::vector<ClusterIndex> &v = mainIt->second;

			auto it = std::lower_bound(v.begin(), v.end(), cluster);

			if(it == v.end())
			{
				v.insert(it, cluster);
			}
		}

		float weight = frequency * percentage;
		wordClusterWeight[content].emplace_back(cluster, weight);
	}

	void storeClusterByWord(ClusterIndex cluster, const std::vector<ConnectedWord> &contentVector)
	{
		for(const ConnectedWord &content : contentVector)
		{
			storeClusterByWord(cluster, content.word, content.frequency, content.percentage);
		}
	}

	const std::unordered_map<WordIndex, std::vector<ClusterIndex>>& getClustersByWordId() const
	{
		return clustersByWordId;
	}

	// word -> (cluster, weight): the index that decides the "best X clusters per word" in the candidate search
	const std::unordered_map<WordIndex, std::vector<std::pair<ClusterIndex, float>>>& getWordClusterWeight() const
	{
		return wordClusterWeight;
	}

	void sortClusterWeights()
	{
		for(auto& [word, vec] : wordClusterWeight)
		{
			std::sort(vec.begin(), vec.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
		}
	}

	void save(std::ostream &out) const
	{
		std::uint64_t numClusters = clusters.size();
		out.write(reinterpret_cast<const char*>(&numClusters), sizeof(numClusters));

		for(ClusterIndex cluster : clusters)
		{
			std::uint64_t contId = cluster.id;
			out.write(reinterpret_cast<const char*>(&contId), sizeof(contId));
		}
	}

	void load(std::istream &in, const ClusterContainer &cc)
	{
		std::uint64_t numClustersInLevel;
		in.read(reinterpret_cast<char*>(&numClustersInLevel), sizeof(numClustersInLevel));
		
		clusters.clear();
		clusters.reserve(numClustersInLevel);

		for(std::uint64_t c = 0; c < numClustersInLevel; ++c)
		{
			std::uint64_t refId;
			in.read(reinterpret_cast<char*>(&refId), sizeof(refId));
			clusters.push_back(ClusterIndex(refId));
		}

		rebuildIndices(cc);
	}

	void rebuildIndices(const ClusterContainer &cc)
	{
		clusterIndicesBySignature.clear();
		clustersByWordId.clear();
		wordClusterWeight.clear();

		for(std::size_t i = 0; i < clusters.size(); ++i)
		{
			const std::vector<WordIndex> &signature = cc[clusters[i]]->getSignature();
			clusterIndicesBySignature[signature] = clusters[i];

			storeClusterByWord(clusters[i], cc[clusters[i]]->getContent());
		}
	}

private:
	std::vector<ClusterIndex> clusters;
	std::unordered_map<std::vector<WordIndex>, ClusterIndex, vector_hasher> clusterIndicesBySignature;

	std::unordered_map<WordIndex, std::vector<ClusterIndex>> clustersByWordId;
	std::unordered_map<WordIndex, std::vector<std::pair<ClusterIndex, float>>> wordClusterWeight;

}; //end class BrainLevel