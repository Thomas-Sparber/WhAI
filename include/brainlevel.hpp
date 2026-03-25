#pragma once

#include <cluster.hpp>
#include <clustercombination.hpp>
#include <logger.hpp>
#include <mergecandidate.hpp>
#include <pair_hasher.hpp>
#include <vector_pair_hasher.hpp>
#include <wordcontainer.hpp>
#include <wordvectorcomponent.hpp>

#include <algorithm>
#include <future>
#include <iomanip>
#include <list>
#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class BrainLevel
{

public:
	BrainLevel() :
		clusters(),
		clusterIndicesBySignature(),
		clustersByWordId()
	{}

	std::vector<ClusterIndex> createClusters(const std::vector<WordIndex> &wordIndices, SourceIndex source, std::size_t attentionWindowSize, ClusterContainer &cc, WordContainer &wc)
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
					cc[cluster]->addNextWord(wordIndices[k], nextCluster, 1);
					storeClusterByWord(cluster, wordIndices[k]);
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

	std::vector<MergeCandidate> calculateMergeCandidates(const std::vector<ClusterIndex> &currentClusters, const std::unordered_set<WordIndex> &stopWordsSet, std::unordered_map<std::pair<std::vector<WordIndex>*,std::vector<WordIndex>*>,double,vector_pair_hasher> &percentages, std::shared_mutex &percentagesMutex, const ClusterContainer &cc, const WordContainer &/*wc*/)
	{
		std::size_t estimatedCandidates = currentClusters.size() * 100;
		std::size_t maxPossible = (currentClusters.size() * (currentClusters.size() - 1)) / 2;

		std::size_t candidatesCapacity = std::min(estimatedCandidates, maxPossible);

		const std::size_t partitions = 16;

		std::vector<MergeCandidate> candidates;
		candidates.reserve(candidatesCapacity);
		std::mutex candidatesMutex;

		std::vector<bool> isActive(cc.size(), false);
		for(ClusterIndex cluster : currentClusters)isActive[cluster.id] = true;

		std::vector<std::unordered_set<std::pair<std::size_t,std::size_t>,pair_hasher>> checkedSets(partitions);
		std::vector<std::mutex> checkedSetsMutex(partitions);

		bool findStopWords = (stopWordsSet.size() > 0);
		auto isStopWord = [&stopWordsSet](WordIndex word)
		{
			return stopWordsSet.find(word) != stopWordsSet.end();
		};

		unsigned int numThreads = std::thread::hardware_concurrency();
		if(numThreads == 0)numThreads = 4;

		std::vector<std::future<void>> futures;

		//Compare all clusters with each other
		for(unsigned int t = 0; t < numThreads; ++t)
		{
			futures.push_back(std::async(std::launch::async, [t, numThreads, this, &candidatesMutex, &candidates, &candidatesCapacity, &findStopWords, &percentages, &percentagesMutex, &checkedSets, &isActive, &checkedSetsMutex, &isStopWord, &cc/*, &wc*/]()
			{			
				std::vector<MergeCandidate> localCandidates;
				localCandidates.reserve(candidatesCapacity / numThreads);
				
				for(auto it = clustersByWordId.begin(); it != clustersByWordId.end(); ++it)
				{
					if(findStopWords && isStopWord(it->first))
					{
						//if(t == 0)Logger::WRITE_TO_LOG(Logger::Debug, "Ignoring stopword ",wc[it->first]);
						continue;
					}

					const std::vector<ClusterIndex>& clusterList = it->second;
					//Logger::WRITE_TO_LOG(Logger::Debug, "Calculating similarity: ",std::setw(10),i,"/",std::setw(10),toCombine.size());

					if(clusterList.size() > 100) continue;	//TODO check if good

					for(size_t i = t; i < clusterList.size(); i += numThreads)
					{
						if(!isActive[clusterList[i].id])
						{
							//Logger::WRITE_TO_LOG(Logger::Debug, "Cluster",clusterList[i]," not active");
							continue;
						}

						Cluster *c1 = cc[clusterList[i]].get();
						if(!c1)
						{
							Logger::WRITE_TO_LOG(Logger::Error, "Ouch. it->first: ",it->first,", i:",i);
							continue;
						}

						if(findStopWords && c1->getReferencesSize() == 2)
						{
							//If references > 2 it means that it was already merged previously where it was not classified as stopword
							bool c1ContainsStopwordReference = false;
							const std::vector<WordIndex> &c1References = c1->getReferences();
							for(WordIndex reference : c1References)
							{
								if(isStopWord(reference))
								{
									c1ContainsStopwordReference = true;
									break;
								}
							}
							if(c1ContainsStopwordReference)continue;
						}

						for(size_t j = i + 1; j < clusterList.size(); ++j)
						{
							if(!isActive[clusterList[j].id])
							{
								//Logger::WRITE_TO_LOG(Logger::Debug, "Cluster",clusterList[j]," not active");
								continue;
							}

							if(clusterList[i] != clusterList[j])
							{
								Cluster *c2 = cc[clusterList[j]].get();
								if(!c2)
								{
									Logger::WRITE_TO_LOG(Logger::Error, "Ouch. it->first: ",it->first,", j:",j);
									continue;
								}

								if(c2->getReferencesSize() == 2)
								{
									//If references > 2 it means that it was already merged previously where it was not classified as stopword
									bool c2ContainsStopwordReference = false;
									const std::vector<WordIndex> &c2References = c2->getReferences();
									for(WordIndex reference : c2References)
									{
										if(isStopWord(reference))
										{
											c2ContainsStopwordReference = true;
											break;
										}
									}
									if(c2ContainsStopwordReference)continue;
								}

								std::size_t minId = std::min(clusterList[i].id, clusterList[j].id);
								std::size_t maxId = std::max(clusterList[i].id, clusterList[j].id);
								std::pair<std::size_t,std::size_t> checkedSet = { minId, maxId };
								std::size_t index = (minId ^ maxId) % partitions;
								{
									std::unique_lock<std::mutex> lock(checkedSetsMutex[index]);
									if(!checkedSets[index].insert(checkedSet).second)
									{
										continue;
									}
								}

								using SigPair = std::pair<std::vector<WordIndex>*,std::vector<WordIndex>*>;

								std::vector<WordIndex> *signatureA = c1->getSignaturePointer();
								std::vector<WordIndex> *signatureB = c2->getSignaturePointer();

								float similarity;
								bool found = false;

								SigPair signature = (*signatureB < *signatureA) ? SigPair{signatureB,signatureA} : SigPair{signatureA,signatureB};

								{
									//Loading percentage value from buffer to save CPU
									std::shared_lock percentagesLock(percentagesMutex);

									auto result = percentages.find(signature);
									if(result != percentages.cend())
									{
										similarity = result->second;
										found = true;
										//Logger::WRITE_TO_LOG(Logger::Debug, "Compare result (cached): ",similarity,", ",c1->to_short_string(wc)," <=> ",c2->to_short_string(wc));
									}
								}

								if(!found)
								{
									similarity = c1->compare(*c2); //Compare clusters
									//Logger::WRITE_TO_LOG(Logger::Debug, "Compare result (calc): ",similarity,", ",c1->to_short_string(wc)," <=> ",c2->to_short_string(wc));

									std::unique_lock percentagesLock(percentagesMutex);
									percentages[signature] = similarity;
								}

								if(similarity > 1.0f || similarity < 0.0f)
								{
									Logger::WRITE_TO_LOG(Logger::Error, "WTF? similarity ",similarity);
								}

								if(similarity > 0.1f)
								{
									localCandidates.push_back({clusterList[i], clusterList[j], similarity});
								}
							}
						}
					}
				}

				std::lock_guard<std::mutex> lock(candidatesMutex);
				candidates.insert(candidates.end(), localCandidates.begin(), localCandidates.end());
			}));
		}

		for(auto& f : futures)
		{
			f.get();
		}

		return candidates;
	}

	float computeMean(const std::vector<float> &deltas)
	{
		double result = 0;
		for(float delta : deltas)result += delta;
		return static_cast<float>(result / deltas.size());
	}

	float computeVariance(const std::vector<float> &deltas, float mean)
	{
		double sqDiff = 0;
		for(float delta : deltas)
		{
			sqDiff += (delta - mean) * (delta - mean);
		}
		return static_cast<float>(sqDiff / deltas.size());
	}

	float computeStdDev(const std::vector<float> &deltas, float mean)
	{
		return sqrt(computeVariance(deltas, mean));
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

	std::vector<ClusterIndex> dream(bool findStopWords, const WordContainer &wc, ClusterContainer &cc)
	{
		Logger::WRITE_TO_LOG(Logger::Debug, "BrainLevel is dreaming... merging clusters.");

		std::shared_mutex percentagesMutex;
		std::unordered_map<std::pair<std::vector<WordIndex>*,std::vector<WordIndex>*>,double,vector_pair_hasher> percentages;

		std::vector<ClusterIndex> currentClusters = clusters;
		std::vector<bool> touchedClusters;

		int keepDreaming = true;
		int epochCounter = 1;

		std::unordered_set<WordIndex> stopWordsSet;
		if(findStopWords)
		{
			stopWordsSet = getStopWords(wc);
		}

		const float minScore = 0.15f;

		while(keepDreaming)
		{
			Logger::WRITE_TO_LOG(Logger::Debug, "Dreaming epoch ",epochCounter,": ",currentClusters.size()," clusters.");

			std::vector<MergeCandidate> candidates = calculateMergeCandidates(currentClusters, stopWordsSet, percentages, percentagesMutex, cc, wc);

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
			std::sort(candidates.begin(), candidates.end(), [](const MergeCandidate& a, const MergeCandidate& b)
			{
				return a.score > b.score;
			});

			if(candidates[0].score < minScore)
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "Best score too low. Stopping dream.");
				break;
			}

			Logger::WRITE_TO_LOG(Logger::Debug, candidates.size()," candidates remaining for searching elbow index, highest score: ",candidates[0].score,", lowest: ",candidates[candidates.size()-1].score);

			size_t elbowIndex = findElbowCutoff(candidates, minScore);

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

			Logger::WRITE_TO_LOG(Logger::Debug, "Dreaming epoch finished. Now ",epochResult.size()," Clusters.");

			currentClusters = epochResult;
			epochCounter++;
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

	void storeClusterByWord(ClusterIndex cluster, WordIndex content)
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
	}

	void storeClusterByWord(ClusterIndex cluster, const std::vector<ConnectedWord> &contentVector)
	{
		for(const ConnectedWord &content : contentVector)
		{
			storeClusterByWord(cluster, content.word);
		}
	}

	const std::unordered_map<WordIndex, std::vector<ClusterIndex>>& getClustersByWordId() const
	{
		return clustersByWordId;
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

		for(std::size_t i = 0; i < clusters.size(); ++i)
		{
			const std::vector<WordIndex> &signature = cc[clusters[i]]->getSignature();
			clusterIndicesBySignature[signature] = clusters[i];

			storeClusterByWord(clusters[i], cc[clusters[i]]->getContent());
		}
	}

private:
	std::vector<ClusterIndex> clusters;
	std::map<std::vector<WordIndex>, ClusterIndex> clusterIndicesBySignature;

	std::unordered_map<WordIndex, std::vector<ClusterIndex>> clustersByWordId;

}; //end class BrainLevel