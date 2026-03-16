#pragma once

#include <cluster.hpp>
#include <clustercombination.hpp>
#include <logger.hpp>
#include <mergecandidate.hpp>
#include <pair_hasher.hpp>
#include <vector_hasher.hpp>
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

	std::vector<ClusterIndex> createClusters(const std::vector<WordIndex> &wordIndices, std::size_t attentionWindowSize, ClusterContainer &cc, WordContainer &wc)
	{
		std::vector<ClusterIndex> newClusters;
		newClusters.reserve(wordIndices.size() * attentionWindowSize);

		std::size_t amountNewClusters = 0;
		std::size_t amountReusedClusters = 0;

		for(std::size_t i = 0; i < wordIndices.size(); ++i)
		{
			std::size_t attentionWindowStart = (i >= attentionWindowSize/2) ? i - attentionWindowSize/2 : 0;
			std::size_t attentionWindowEnd = (i + attentionWindowSize/2 + 1 < wordIndices.size()) ? i + attentionWindowSize/2 + 1 : wordIndices.size();

			for(std::size_t j = attentionWindowStart; j < attentionWindowEnd; ++j)
			{
				if(i != j)
				{
					WordIndex wordIndex1 = wordIndices[i];
					WordIndex wordIndex2 = wordIndices[j];

					const std::vector<std::size_t> signature = Cluster::createSignature(wordIndex1, wordIndex2);

					ClusterIndex cluster;
					auto it = clusterIndicesBySignature.find(signature);
					if(it == clusterIndicesBySignature.end())
					{
						cluster = cc.create(std::make_shared<Cluster>(wordIndex1, wordIndex2));
						clusterIndicesBySignature[signature] = clusters.size();
						clusters.push_back(cluster);
						newClusters.push_back(cluster);

						amountNewClusters++;
					}
					else
					{
						cluster = clusters[it->second];
						newClusters.push_back(cluster);

						amountReusedClusters++;
					}

					for(std::size_t k = attentionWindowStart; k < attentionWindowEnd; ++k)
					{
						WordIndex nextCluster = wc.getEmptyWordIndex();
						if(k+1 < wordIndices.size())nextCluster = wordIndices[k+1];
						cc[cluster]->addContent(wordIndices[k], nextCluster, 1, 1);
						storeClusterByWord(cluster, wordIndices[k]);
					}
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
			std::vector<std::size_t> signature = cc[cluster]->getSignature();

			const std::vector<ConnectedWord> &newContent = cc[cluster]->getContent();
				
			auto it = clusterIndicesBySignature.find(signature);

			if(it == clusterIndicesBySignature.end())
			{
				newCreated++;
				ClusterIndex newCluster = cc.create(std::make_shared<Cluster>(*cc[cluster]));

				clusterIndicesBySignature[signature] = clusters.size();
				clusters.push_back(newCluster);

				storeClusterByWord(newCluster, newContent);
			}
			else
			{
				ClusterIndex existingClusterId = clusters[it->second];
				if(existingClusterId == cluster)
				{
					skipped++;
					continue;
				}

				merged++;

				std::shared_ptr<Cluster> existingCluster = cc[existingClusterId];

				existingCluster->addContent(newContent);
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

	void cleanup(std::unordered_map<ClusterIndex,ClusterIndex> replacements)
	{
		for(ClusterIndex &cluster : clusters)
		{
			auto it = replacements.find(cluster);
			if(it != replacements.end())
			{
				cluster = it->second;
			}
		}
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

	std::vector<MergeCandidate> calculateMergeCandidates(const std::vector<ClusterIndex> &currentClusters, const std::unordered_set<WordIndex> &stopWordsSet, std::unordered_map<std::vector<std::size_t>,double,vector_hasher> &percentages, std::shared_mutex &percentagesMutex, const ClusterContainer &cc, const WordContainer &/*wc*/)
	{
		const std::size_t partitions = 16;

		std::vector<MergeCandidate> candidates;
		std::mutex candidatesMutex;

		std::unordered_set<ClusterIndex> currentClustersSet;
		currentClustersSet.reserve(currentClusters.size());
		currentClustersSet.insert(currentClusters.begin(), currentClusters.end());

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
			futures.push_back(std::async(std::launch::async, [t, numThreads, this, &candidatesMutex, &candidates, &findStopWords, &percentages, &percentagesMutex, &checkedSets, &currentClustersSet, &checkedSetsMutex, &isStopWord, &cc/*, &wc*/]()
			{			
				std::vector<MergeCandidate> localCandidates;
				
				for(auto it = clustersByWordId.begin(); it != clustersByWordId.end(); ++it)
				{
					if(findStopWords && isStopWord(it->first))
					{
						//if(t == 0)Logger::WRITE_TO_LOG(Logger::Debug, "Ignoring stopword ",wc[it->first]);
						continue;
					}

					const std::vector<ClusterIndex>& clusterList = it->second;
					//Logger::WRITE_TO_LOG(Logger::Debug, "Calculating similarity: ",std::setw(10),i,"/",std::setw(10),toCombine.size());

					for(size_t i = t; i < clusterList.size(); i += numThreads)
					{
						if(currentClustersSet.count(clusterList[i]) == 0)
						{
							continue;
						}

						std::shared_ptr<Cluster> c1 = cc[clusterList[i]];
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
							if(currentClustersSet.count(clusterList[j]) == 0)
							{
								continue;
							}

							if(clusterList[i] != clusterList[j])
							{
								std::shared_ptr<Cluster> c2 = cc[clusterList[j]];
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

								std::vector<std::size_t> signatureA = c1->getSignature();
								std::vector<std::size_t> signatureB = c2->getSignature();

								float similarity;
								bool found = false;

								if(signatureB < signatureA)std::swap(signatureA, signatureB);

								std::vector<std::size_t> signature = signatureA;
								signature.insert(signature.end(), signatureB.cbegin(), signatureB.cend());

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

	std::size_t findElbowCutoff(const std::vector<MergeCandidate> &candidates)
	{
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
			if(deltas[i] > threshold)
			{
				cutOffIndex = i + 1;
				Logger::WRITE_TO_LOG(Logger::Debug, "Natural cut-off found at index ",cutOffIndex," (Delta: ",deltas[i],")");
				return cutOffIndex;
			}
		}

		if(stdDevDelta < 0.001f && candidates.size() >= maxAllowedMerges && candidates[maxAllowedMerges-1].score > 0.9f)
		{
			Logger::WRITE_TO_LOG(Logger::Info, "Perfect matches found. Forced merging of ", maxAllowedMerges, " candidates.");
			return cutOffIndex;
		}

		Logger::WRITE_TO_LOG(Logger::Info, "No distinct similarities found. Stopping dream. meanDealta:",meanDelta,", stdDevDelta:",stdDevDelta);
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
		std::wstring stopWordsString;
		size_t stopWordCutoff = findElbowCutoffForFrequencies(wordFrequencies);

		for(std::size_t i = 0; i < stopWordCutoff; ++i)
		{
			if(i != 0)stopWordsString += L", ";
			stopWordsString += wc[wordFrequencies[i].first];

			stopWordSet.insert(wordFrequencies[i].first);
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "Stopwords ",stopWordsString," (",stopWordSet.size(),"/",wordFrequencies.size()," = ",stopWordSet.size()*100/wordFrequencies.size(),"%)");

		return stopWordSet;
	}

	std::vector<ClusterIndex> dream(bool findStopWords, const WordContainer &wc, ClusterContainer &cc)
	{
		Logger::WRITE_TO_LOG(Logger::Info, "BrainLevel is dreaming... merging clusters.");

		std::shared_mutex percentagesMutex;
		std::unordered_map<std::vector<std::size_t>,double,vector_hasher> percentages;

		std::vector<ClusterIndex> currentClusters = clusters;
		std::unordered_set<ClusterIndex> touchedClusters;

		int keepDreaming = true;
		int epochCounter = 1;

		std::unordered_set<WordIndex> stopWordsSet;
		if(findStopWords)
		{
			stopWordsSet = getStopWords(wc);
		}

		while(keepDreaming)
		{
			Logger::WRITE_TO_LOG(Logger::Info, "Dreaming epoch ",epochCounter,": ",currentClusters.size()," clusters.");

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

			if(candidates[0].score < 0.15f)
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "Best score too low. Stopping dream.");
				break;
			}

			Logger::WRITE_TO_LOG(Logger::Debug, candidates.size()," candidates remaining for searching elbow index, highest score: ",candidates[0].score,", lowest: ",candidates[candidates.size()-1].score);

			size_t elbowIndex = findElbowCutoff(candidates);

			if(elbowIndex == 0)
			{
				break;
			}

			std::unordered_set<ClusterIndex> alreadyMerged;
			std::vector<ClusterIndex> epochResult;

			for(size_t i = 0; i < elbowIndex; ++i)
			{
				auto& candidate = candidates[i];

				//Check if already combined
				if(alreadyMerged.count(candidate.c1) || alreadyMerged.count(candidate.c2)) continue;

				//Create new cluster instead of merging original clusters
				auto metaCluster = std::make_shared<Cluster>();

				metaCluster->addReferences(cc[candidate.c1]->getReferences());
				metaCluster->addReferences(cc[candidate.c2]->getReferences());

				const std::vector<std::size_t> &signature = metaCluster->getSignature();

				ClusterIndex metaIndex;
				auto it = clusterIndicesBySignature.find(signature);
				if(it == clusterIndicesBySignature.end())
				{
					metaIndex = cc.create(metaCluster);
					clusterIndicesBySignature[signature] = clusters.size();
					clusters.push_back(metaIndex);
				}
				else
				{
					metaIndex = clusters[it->second];
					metaCluster = cc[metaIndex];
				}

				metaCluster->addContent(cc[candidate.c1]->getContent());
				metaCluster->addContent(cc[candidate.c2]->getContent());
				storeClusterByWord(metaIndex, metaCluster->getContent());
				
				metaCluster->calculatePercentages();

				epochResult.push_back(metaIndex);

				alreadyMerged.insert(metaIndex);
				alreadyMerged.insert(candidate.c1);
				alreadyMerged.insert(candidate.c2);
			}

			for(const auto& originalCluster : currentClusters)
			{
				if(alreadyMerged.count(originalCluster) == 0)
				{
					epochResult.push_back(originalCluster);
				}
			}

			touchedClusters.insert(alreadyMerged.begin(), alreadyMerged.end());

			if(epochResult.size() == currentClusters.size())
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "No merges happened in this epoch. Dream finished.");
				break;
			}

			Logger::WRITE_TO_LOG(Logger::Debug, "Dreaming epoch finished. Now ",epochResult.size()," Clusters.");

			currentClusters = epochResult;
			epochCounter++;
		}

		Logger::WRITE_TO_LOG(Logger::Info, "Epoches finished. Now ",currentClusters.size()," Clusters. Cleaning up orphans.");

		currentClusters.erase(
			std::remove_if(currentClusters.begin(), currentClusters.end(), [&touchedClusters](ClusterIndex cluster) {
				return (touchedClusters.count(cluster) == 0);
			}),
			currentClusters.end()
		);

		clusters.erase(
			std::remove_if(clusters.begin(), clusters.end(), [&touchedClusters](ClusterIndex cluster) {
				return (touchedClusters.count(cluster) > 0);
			}),
			clusters.end()
		);

		Logger::WRITE_TO_LOG(Logger::Info, "Dreaming finished. Now ",currentClusters.size()," Clusters.");

		return currentClusters;
	}

	std::vector<WordVectorComponent> createVectorForWord(WordIndex word, const ClusterContainer &cc) const
	{
		std::vector<WordVectorComponent> result(clusters.size());

		for(std::size_t i = 0; i < clusters.size(); ++i)
		{
			float length = 0.0f;

			for(const ConnectedWord &w : cc[clusters[i]]->findContent(word))
			{
				length += w.frequency * w.percentage;
			}

			result[i].cluster = clusters[i];
			result[i].length = length;
		}

		return result;
	}

	std::map<WordIndex, double> predictNext(WordIndex currentWord, const std::vector<WordVectorComponent> &wordVector, const ClusterContainer& cc)
	{
		std::map<WordIndex, double> predictions;

		for(const WordVectorComponent &component : wordVector)
		{
			if(component.length > 0.001f)
			{
				if(std::shared_ptr<Cluster> clusterPtr = cc[component.cluster])
				{
					for(const ConnectedWord &entry : clusterPtr->predictNext(currentWord))
					{
						double weight = static_cast<double>(entry.frequency) * entry.percentage;
						predictions[entry.nextWord] += weight * component.length;
					}
				}
			}
		}

		double totalWeight = 0.0;
		for(auto const& [id, w] : predictions) totalWeight += w;
		for(auto& [id, w] : predictions) w /= totalWeight;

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
			std::vector<std::size_t> signature = cc[clusters[i]]->getSignature();
			clusterIndicesBySignature[signature] = i;

			storeClusterByWord(clusters[i], cc[clusters[i]]->getContent());
		}
	}

private:
	std::vector<ClusterIndex> clusters;
	std::map<std::vector<std::size_t>, std::size_t> clusterIndicesBySignature;

	std::unordered_map<WordIndex, std::vector<ClusterIndex>> clustersByWordId;

}; //end class BrainLevel