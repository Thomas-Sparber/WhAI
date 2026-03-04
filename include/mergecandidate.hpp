#pragma once

#include <clusterindex.hpp>

struct MergeCandidate
{

	ClusterIndex c1;
	ClusterIndex c2;
	float score;

}; //end struct MergeCandidate