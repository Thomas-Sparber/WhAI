#pragma once

#include <cluster.hpp>
#include <clustercombination.hpp>

#include <algorithm>
#include <iostream>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

class Brain
{

public:
	Brain() :
		words(),
		wordIndices(),
		clusters(),
		clusterIndicesBySignature(),
		clustersByWordId()
	{}

	std::vector<std::size_t> getIndices(const std::vector<std::string> &tokens)
	{
		std::vector<std::size_t> indices;
		indices.reserve(tokens.size());

		for(const std::string &token : tokens)
		{
			auto it = wordIndices.find(token);
			if(it == wordIndices.end())
			{
				indices.push_back(words.size());
				wordIndices[token] = words.size();
				words.push_back(token);
			}
			else
			{
				indices.push_back(it->second);
			}
		}

		return indices;
	}

	std::vector<std::shared_ptr<Cluster> > createClusters(const std::vector<std::size_t> &wordIndices)
	{
		std::vector<std::shared_ptr<Cluster> > newClusters;
		newClusters.reserve(wordIndices.size());
		
		std::vector<std::shared_ptr<Cluster> > createdClusters;

		for(std::size_t index : wordIndices)
		{
			bool found = false;

			for(const std::shared_ptr<Cluster> &cluster : clusters)
			{
				if(cluster->hasReferenceToWord(index))
				{
					found = true;
					break;
				}
			}

			if(!found)
			{
				auto cluster = std::make_shared<Cluster>(index);
				createdClusters.push_back(cluster);
				//std::cout<<"DEBUG: created temp cluster for word "<<words[index]<<std::endl;
			}
		}

		for(std::size_t i = 0; i < wordIndices.size(); ++i)
		{
			for(std::size_t j = 0; j < wordIndices.size(); ++j)
			{
				if(i != j)
					{
					std::size_t wordIndex = wordIndices[i];
					std::size_t referenceIndex = wordIndices[j];

					//std::cout<<"DEBUG: currently processing ("<<words[wordIndex]<<"|"<<words[referenceIndex]<<")"<<std::endl;
					
					std::vector<std::shared_ptr<Cluster> > references = findClustersForWord(referenceIndex);

					for(const std::shared_ptr<Cluster> &cluster : createdClusters)
					{
						if(cluster->containsWord(referenceIndex))
						{
							references.push_back(cluster);
						}
					}

					//std::cout<<"DEBUG: found "<<references.size()<<" reference clusters:"<<std::endl;
					//for(std::shared_ptr<Cluster> cluster : references)std::cout<<" - "<<cluster->to_string(words)<<std::endl;

					for(const std::shared_ptr<Cluster> &reference : references)
					{
						const std::vector<std::size_t> signature = Cluster::createSignature(wordIndex, reference);

						auto it = clusterIndicesBySignature.find(signature);
						if(it == clusterIndicesBySignature.end())
						{
							for(std::shared_ptr<Cluster> &cluster : createdClusters)
							{
								if(cluster->containsWord(wordIndex))
								{
									cluster->addReference(reference);
									newClusters.push_back(cluster);
								}
							}
						}
						else
						{
							clusters[it->second]->addReference(reference);
							newClusters.push_back(clusters[it->second]);
						}
					}
				}
			}
		}

		for(std::shared_ptr<Cluster> &cluster : createdClusters)
		{
			const std::vector<std::size_t> signature = cluster->getSignature();
			clusterIndicesBySignature[signature] = clusters.size();
			clusters.push_back(cluster);
			clustersByWordId[cluster->getFirstWord()].push_back(cluster);
		}

		for(size_t i = 0; i < newClusters.size(); ++i)
		{
			for(size_t j = 0; j < newClusters.size(); ++j)
			{
				if(i != j)
				{
					newClusters[i]->addContent(newClusters[j], 1, 1);
				}
			}
		}

		for(size_t i = 0; i < newClusters.size(); ++i)
		{
			newClusters[i]->calculatePercentages();
		}

		//std::cout<<"DEBUG: finished creating clusters:"<<std::endl;
		//for(std::shared_ptr<Cluster> cluster : newClusters)std::cout<<" - "<<cluster->to_string(words)<<std::endl;

		return newClusters;
	}

	std::vector<std::shared_ptr<Cluster> > findClustersForWord(std::size_t index)
	{
		std::vector<std::shared_ptr<Cluster> > result;
		auto it = clustersByWordId.find(index);
		if(it != clustersByWordId.end())
		{
			for(auto &weakCluster : it->second)
			{
				if(auto sharedCluster = weakCluster.lock())
				{
					result.push_back(sharedCluster);
				}
			}
		}
		return result;
	}

	void combineAllClusters(std::vector<std::shared_ptr<Cluster> > &clustersToCombine)
	{
		preCombineClusters(clustersToCombine);

		//This map is used to store compare percentage values
		//to save CPU
		std::map<std::vector<std::size_t>,double> percentages;

		//combineFirstCluster returns true
		//if it was able to combine two clusters
		bool continueCombining = true;
		while(continueCombining)
		{
			continueCombining = combineFirstCluster(clustersToCombine, percentages);
		}
	}

	const std::vector<std::shared_ptr<Cluster> >& getAllClusters() const
	{
		return clusters;
	}

	const std::vector<std::string>& getAllWords() const
	{
		return words;
	}

private:
	void preCombineClusters(std::vector<std::shared_ptr<Cluster> > &clustersToCombine)
	{
		bool cont = true;
		while(cont && !clustersToCombine.empty())
		{
			//cont is set to true if at least two clusters are combined
			cont = false;

			std::list<ClusterCombination> sortedPercentages;
			for(unsigned int i = 0; i < clustersToCombine.size(); ++i)
			{
				std::shared_ptr<Cluster> target = clustersToCombine[i];
				for(auto content = target->getContent().cbegin(); content != target->getContent().cend(); ++content)
				{
					if(auto spContent = content->cluster.lock())
					{
						//Percentage has to be at least cluster_compare_threashold to continue
						if(content->percentage < cluster_compare_threshold)continue;

						std::shared_ptr<Cluster> subject;
						for(auto cl = clustersToCombine.begin(); cl != clustersToCombine.end(); ++cl)
						{
							if((*cl)->findReference(spContent) != (*cl)->getReferences().cend())
							{
								subject = *cl;
								break;
							}
						}

						if(!subject)continue;		//No cluster for current content
						if(target == subject)continue;	//Not inserting in its own

						//Calculating average percentage value of subject's references
						double averagePercentage = 0;
						for(auto reference = subject->getReferences().cbegin(); reference != subject->getReferences().cend(); ++reference)
						{
							if(auto spReference = reference->lock())
							{
								auto c = target->findContent(spReference);
								if(c != target->getContent().cend())averagePercentage = c->percentage;
								else averagePercentage += 0.0;
							}
						}
						averagePercentage /= subject->getReferences().size();

						//Average percentage has to be at least cluster_compare_threashold to continue
						if(averagePercentage < cluster_compare_threshold)continue;

						//This is used 
						averagePercentage *= target->getReferenceFrequency();

						bool shouldInsert = true;
						auto combination = sortedPercentages.begin();
						for(; combination != sortedPercentages.end(); ++combination)
						{
							//Combination needs to be inserted before current element
							if(averagePercentage > combination->percentage)break;

							//Cluster to be inserted is already inserted into another one
							if(subject == combination->subject)
							{
								shouldInsert = false;
								break;
							}

							//Cluster to be inserted is already target of another cluster
							if(subject == combination->target)
							{
								shouldInsert = false;
								break;
							}

							//Current target was already inserted into another one
							if(target == combination->subject)
							{
								shouldInsert = false;
								break;
							}

							//Current target was already inserted into another one
							if(target == combination->target)
							{
								shouldInsert = false;
								break;
							}
						}

						if(shouldInsert)
						{
							sortedPercentages.insert(combination, ClusterCombination(subject, target, averagePercentage));
							if(combination != sortedPercentages.end())
							{
								for(; combination != sortedPercentages.end(); ++combination)
								{
									//Cluster to be inserted is already inserted into another one
									if(subject == combination->subject)
									{
										auto temp = combination--;
										sortedPercentages.erase(temp);
									}

									//Cluster to be inserted is already target of another cluster
									if(subject == combination->target)
									{
										auto temp = combination--;
										sortedPercentages.erase(temp);
									}

									//Current target was already inserted into another one
									if(target == combination->subject)
									{
										auto temp = combination--;
										sortedPercentages.erase(temp);
									}

									//Current target was already inserted into another one
									if(target == combination->target)
									{
										auto temp = combination--;
										sortedPercentages.erase(temp);
									}
								}
							}
						}
					}
				}
			}

			for(auto it = sortedPercentages.cbegin(); it != sortedPercentages.cend(); ++it)
			{
				cont = true;

				//Add subject to target
				it->target->addAll(*(it->subject));

				//Delete subject from cluster list
				auto cl = find(clustersToCombine.begin(), clustersToCombine.end(), it->subject);
				if(cl != clustersToCombine.end())
				{
					clustersToCombine.erase(cl);
				}
			}
		}
	}

	bool combineFirstCluster(std::vector<std::shared_ptr<Cluster> > &clustersToCombine, std::map<std::vector<std::size_t>,double> &percentages)
	{
		//Sorting clusters. We assume that always only one cluster changes
		//So we just have to find tis cluster and swap it with another one that fits.
		for(unsigned int i = 0; clustersToCombine.size() && i < clustersToCombine.size()-1; ++i)
		{
			//Find the cluster who doesn't fit
			if(clustersToCombine[i]->getReferences().size() > clustersToCombine[i+1]->getReferences().size())
			{
				unsigned int j;
				for(j = i+1; j < clustersToCombine.size()-1; ++j)
				{
					if(clustersToCombine[j+1]->getReferences().size() >= clustersToCombine[i]->getReferences().size())break;
				}
				std::shared_ptr<Cluster> temp = clustersToCombine[i];
				clustersToCombine[i] = clustersToCombine[j];
				clustersToCombine[j] = temp;
				break;
			}
		}

		unsigned int absoluteMaxId1 = 0;
		unsigned int absoluteMaxId2 = 0;
		double absoluteMaxPercentage = 0.0;
		for(unsigned int i = 0; i < clustersToCombine.size(); ++i)
		{
			//Check if the cluster doesn't have a chance because
			//of its size and skip it to save CPU
			if(absoluteMaxId1 != absoluteMaxId2)
			{
				if(clustersToCombine[absoluteMaxId1]->getReferences().size() < clustersToCombine[i]->getReferences().size())continue;
			}

			unsigned int currentMaxId = 0;
			double currentMaxPercentage = 0.0;
			for(unsigned int j = i+1; j < clustersToCombine.size(); ++j)
			{
				//We don't want to waste CPU for a cluster that doesn't have a chance because
				//It is currently too big.
				if(currentMaxId != 0 && clustersToCombine[currentMaxId]->getReferences().size() < clustersToCombine[j]->getReferences().size())continue;

				double percentage;
				std::vector<std::size_t> signature = clustersToCombine[i]->getSignature();
				const std::vector<std::size_t> &signatureB = clustersToCombine[j]->getSignature();
				signature.insert(signature.end(), signatureB.cbegin(), signatureB.cend());
				auto result = percentages.find(signature);

				//Loading percentage value from buffer to save CPU
				if(result == percentages.cend())
				{
					percentage = clustersToCombine[i]->compare(*clustersToCombine[j]);	//Compare clusters

					//Apply cluster multiplier
					percentage -= cluster_compare_multiplier * double(clustersToCombine[i]->getReferences().size()+clustersToCombine[j]->getReferences().size());
					percentages[signature] = percentage;
				}
				else
				{
					percentage = result->second;
				}

				//Above threshold?
				if(percentage < cluster_compare_threshold)continue;

				if(currentMaxId != 0)
				{
					//Better than current best?
					if(percentage < currentMaxPercentage)continue;

					//Smaller or equal cluster than current?
					if(clustersToCombine[j]->getReferences().size() > clustersToCombine[currentMaxId]->getReferences().size())continue;
				}

				currentMaxId = j;
				currentMaxPercentage = percentage;
			}

			//Smaller than current best?
			if(absoluteMaxId1 != absoluteMaxId2)
			{
				unsigned int absoluteSize = clustersToCombine[absoluteMaxId1]->getReferences().size() + clustersToCombine[absoluteMaxId2]->getReferences().size();
				unsigned int currentSize = clustersToCombine[currentMaxId]->getReferences().size() + clustersToCombine[i]->getReferences().size();
				if(currentSize > absoluteSize)continue;
			}

			//Better than current clusters?
			if(currentMaxPercentage < absoluteMaxPercentage)continue;

			absoluteMaxId1 = i;
			absoluteMaxId2 = currentMaxId;
			absoluteMaxPercentage = currentMaxPercentage;
		}

		//Combine clusters
		if(clustersToCombine.size() != 0 && absoluteMaxId1 != absoluteMaxId2)
		{
			unsigned int id1 = clustersToCombine[absoluteMaxId1]->getContent().size() < clustersToCombine[absoluteMaxId2]->getContent().size() ? absoluteMaxId1 : absoluteMaxId2; //Larger
			unsigned int id2 = clustersToCombine[absoluteMaxId1]->getContent().size() < clustersToCombine[absoluteMaxId2]->getContent().size() ? absoluteMaxId2 : absoluteMaxId1; //Smaller

			if(absoluteMaxPercentage >= cluster_compare_threshold)
			{
				//Add smaller cluster to larger
				clustersToCombine[id1]->addAll(*clustersToCombine[id2]);

				//Delete smaller cluster
				clustersToCombine.erase(clustersToCombine.begin() + id2);
				return true;
			}
		}
		return false;
	}

private:
	std::vector<std::string> words;
	std::map<std::string, std::size_t> wordIndices;

	std::vector<std::shared_ptr<Cluster> > clusters;
	std::map<std::vector<std::size_t>, std::size_t> clusterIndicesBySignature;

	std::map<std::size_t, std::vector<std::weak_ptr<Cluster> > > clustersByWordId;

	/**
	  * The cluster compare multiplier prevents clusters from becoming too big.
	  * percentage -= [size of clusters to compare] * cluster_compare_multiplier
	 **/
	constexpr static double cluster_compare_multiplier = 0.0;

	/**
	  * The minimum percentage value to combine clusters. @see cluster_compare_multiplier
	 **/
	constexpr static double cluster_compare_threshold = 0.3;

}; //end class Brain