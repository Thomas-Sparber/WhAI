#pragma once

#include <clusterindex.hpp>

#include <memory>

class Cluster;

struct ConnectedCluster
{

public:
	ConnectedCluster() :
		cluster(),
		nextCluster(),
		frequency(),
		percentage()
	{}

	ConnectedCluster(ClusterIndex s_cluster, ClusterIndex s_nextCluster, std::size_t s_frequency, float f_percentage) :
		cluster(s_cluster),
		nextCluster(s_nextCluster),
		frequency(s_frequency),
		percentage(f_percentage)
	{}

	ClusterIndex cluster;
	ClusterIndex nextCluster;
	std::size_t frequency;
	float percentage;

}; //end struct ConnectedCluster


inline static bool operator< (const ConnectedCluster &c, std::pair<ClusterIndex,ClusterIndex> other)
{
	if(c.cluster == other.first)
	{
		return c.nextCluster < other.second;
	}
	
	return c.cluster < other.first;
}

inline static bool operator< (const ConnectedCluster &c, const ConnectedCluster &other)
{
	if(c.cluster == other.cluster)
	{
		return c.nextCluster < other.nextCluster;
	}

	return c.cluster < other.cluster;
}