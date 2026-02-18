#pragma once

#include <memory>

class Cluster;

/**
  * A clustercombination is used to sort cluster combinations
  * by their percentage values
 **/
struct ClusterCombination
{
	/**
	  * Default constructor for setting the values
	 **/
	ClusterCombination(std::shared_ptr<Cluster> cl_subject, std::shared_ptr<Cluster> cl_target, double d_percentage) :
		subject(cl_subject),
		target(cl_target),
		percentage(d_percentage)
	{}

	/**
	  * The cluster to be inserted in target
	 **/
	std::shared_ptr<Cluster> subject;

	/**
	  * The target cluster which will hold subject too
	 **/
	std::shared_ptr<Cluster> target;

	/**
	  * The percentage value how much subject does fit into target
	 **/
	double percentage;

}; //end struct ClusterCombination