#pragma once

#include <memory>

class Cluster;

struct ConnectedCluster
{

public:
	ConnectedCluster() :
		cluster(),
		frequency(),
		percentage()
	{}

	ConnectedCluster(std::shared_ptr<Cluster> s_cluster, std::size_t s_frequency, float f_percentage) :
		cluster(s_cluster),
		frequency(s_frequency),
		percentage(f_percentage)
	{}

	std::weak_ptr<Cluster> cluster;
	std::size_t frequency;
	float percentage;

}; //end struct ConnectedCluster