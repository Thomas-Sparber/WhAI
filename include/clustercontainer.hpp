#pragma once

#include <clusterindex.hpp>
#include <logger.hpp>

#include <memory>
#include <vector>

class Cluster;

class ClusterContainer
{

public:
	ClusterContainer() :
		clusters()
	{
		//Default empty cluster
		clusters.push_back(std::make_shared<Cluster>());
	}

	ClusterIndex create(std::shared_ptr<Cluster> cluster)
	{
		clusters.push_back(cluster);
		return ClusterIndex(clusters.size() - 1);
	}

	ClusterIndex getEmptyClusterIndex() const
	{
		return ClusterIndex(0);
	}

	const std::shared_ptr<Cluster>& operator[](ClusterIndex index) const
	{
		if(index.id >= clusters.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",clusters.size());
		return clusters[index.id];
	}

	std::shared_ptr<Cluster>& operator[](ClusterIndex index)
	{
		if(index.id >= clusters.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",clusters.size());
		return clusters[index.id];
	}

	const std::vector<std::shared_ptr<Cluster>>& getClusters() const
	{
		return clusters;
	}

	std::vector<std::shared_ptr<Cluster>>& getClusters()
	{
		return clusters;
	}	

	void setClusters(const std::vector<std::shared_ptr<Cluster>> &newClusters)
	{
		clusters = newClusters;
	}

	std::size_t size() const
	{
		return clusters.size();
	}

private:
	std::vector<std::shared_ptr<Cluster>> clusters;

}; //end class ClusterContainer