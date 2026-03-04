#pragma once

#include <clusterindex.hpp>

struct WordVectorComponent
{

	WordVectorComponent() :
		cluster(),
		length()
	{}

	WordVectorComponent(ClusterIndex c, float l) :
		cluster(c),
		length(l)
	{}

	ClusterIndex cluster;
	float length;

}; //end struct WordVectorComponent