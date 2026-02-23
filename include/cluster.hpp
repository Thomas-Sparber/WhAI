#pragma once

#include <connectedcluster.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include <vector>

class Cluster
{

public:
	Cluster() :
		words(),
		references(),
		content()
	{}

	Cluster(size_t word) :
		words(),
		references(),
		content()
	{
		words.push_back(word);
	}

	Cluster(size_t word, std::weak_ptr<Cluster> reference) :
		words(),
		references(),
		content()
	{
		words.push_back(word);
		references.push_back(reference);
	}

	Cluster(size_t word, std::vector<std::weak_ptr<Cluster> > &new_references) :
		words(),
		references(new_references),
		content()
	{
		words.push_back(word);
	}

	bool containsWord(std::size_t word) const
	{
		return std::find(words.cbegin(), words.cend(), word) != words.cend();
	}

	bool hasReferenceToWord(std::size_t referenceWord)
	{
		for(const std::size_t &word : words)
		{
			if(referenceWord == word)return true;
		}

		for(const std::weak_ptr<Cluster> &reference : references)
		{
			if(auto sp = reference.lock())
			{
				for(const std::size_t &word : sp->words)
				{
					if(referenceWord == word)return true;
				}
			}
		}

		return false;
	}

	std::vector<std::size_t> getSignature() const
	{
		return Cluster::createSignature(words, references);
	}

	static std::vector<std::size_t> createSignature(const std::vector<std::size_t> &words, const std::vector<std::weak_ptr<Cluster> > &references)
	{
		std::vector<std::size_t> signature = words;
		
		for(const std::weak_ptr<Cluster> &reference : references)
		{
			if(auto sp = reference.lock())
			{
				if(!sp->words.empty())
				{
					signature.push_back(sp->words[0]);
				}
			}
		}
		std::sort(signature.begin() + words.size(), signature.end());
		return signature;
	}

	static std::vector<std::size_t> createSignature(std::size_t word, std::shared_ptr<Cluster> reference)
	{
		std::vector<std::size_t> signature = { word };
		if(!reference->words.empty())
		{
			signature.push_back(reference->words[0]);
		}
		std::sort(signature.begin() + 1, signature.end());
		return signature;
	}

	static std::vector<std::size_t> createSignature(std::size_t word, std::size_t reference)
	{
		std::vector<std::size_t> signature = { word, reference };
		return signature;
	}

	std::vector<ConnectedCluster>::const_iterator findContent(const ConnectedCluster &connectedCluster) const
	{
		if(auto spConnected = connectedCluster.cluster.lock())
		{
			return findContent(spConnected);
		}

		return content.cend();
	}

	std::vector<ConnectedCluster>::const_iterator findContent(const std::shared_ptr<Cluster> &cluster) const
	{
		for(auto it = content.cbegin(); it != content.cend(); ++it)
		{
			if(auto spContent = it->cluster.lock())
			{
				if(spContent == cluster)
				{
					return it;
				}
			}
		}

		return content.cend();
	}

	std::vector<ConnectedCluster>::iterator findContent(const std::shared_ptr<Cluster> &cluster)
	{
		for(auto it = content.begin(); it != content.end(); ++it)
		{
			if(auto spContent = it->cluster.lock())
			{
				if(spContent == cluster)
				{
					return it;
				}
			}
		}

		return content.end();
	}

	std::vector<std::weak_ptr<Cluster> >::const_iterator findReference(const std::shared_ptr<Cluster> &cluster) const
	{
		for(auto it = references.cbegin(); it != references.cend(); ++it)
		{
			if(auto spReference = it->lock())
			{
				if(spReference == cluster)
				{
					return it;
				}
			}
		}

		return references.cend();
	}

	float compare(const Cluster &cl) const
	{
		//Check if smaller cluster "fits" in larger cluster

		const Cluster *c1 = (cl.content.size() < this->content.size() ? &cl : this);  //Small cluster
		const Cluster *c2 = (cl.content.size() < this->content.size() ? this : &cl);	//Large cluster

		if(c1->content.size() == 0)return 1.0f;

		//Total frequency count per cluster
		unsigned int frequenciesC1 = 0;
		unsigned int frequenciesC2 = 0;
		for(auto it = c1->content.cbegin(); it != c1->content.cend(); ++it)frequenciesC1 += unsigned(it->frequency*it->percentage);
		for(auto it = c2->content.cbegin(); it != c2->content.cend(); ++it)frequenciesC2 += unsigned(it->frequency*it->percentage);

		if(frequenciesC1 == 0 || frequenciesC2 == 0)return 1.0f;

		//Subtract differences from compareCounter
		double compareCounter = c1->content.size();
		for(auto it1 = c1->content.cbegin(); it1 != c1->content.cend(); ++it1)
		{
			double difference = 1.0;

			//Find in larger cluster
			auto it2 = c2->findContent(*it1);

			//If id also exists in larger cluster
			if(it2 != c2->content.cend())
			{
				//Calculate percentage values from frequency / totalFrequency
				double ratioC1 = (it1->frequency*it1->percentage) / frequenciesC1;
				double ratioC2 = (it2->frequency*it2->percentage) / frequenciesC2;

				//This only makes problems if ratioC1 == ratioC2
				//but this floating point operation is not secure.
				//If ratioC1 == ratioC2 --> difference = nan --> BAD
				if(abs(ratioC1-ratioC2) < 0.0001)difference = 0;
				else
				{
					//divide difference of ratio by larger ratio
					difference = std::abs(ratioC1-ratioC2) / (ratioC1 > ratioC2 ? ratioC1 : ratioC2);
				}
			}
			//Subtract difference from tatal compare ferequencies
			compareCounter -= difference;
		}
		return float(compareCounter / c1->content.size());
	}

	std::size_t getReferenceFrequency() const
	{
		//Calculates the sum of the frequencies of the references
		std::size_t referenceFrequency = 0;
		for(auto reference = references.cbegin(); reference != references.cend(); ++reference)
		{
			if(auto spReference = reference->lock())
			{
				auto it = findContent(spReference);
				referenceFrequency += it->frequency;
			}
		}

		return referenceFrequency;
	}

	void addContent(std::shared_ptr<Cluster> cluster, unsigned int frequency, double percentage)
	{
		auto it = findContent(cluster);
		if(it == content.cend())
		{
			content.emplace_back(cluster, frequency, percentage);
		}
		else
		{
			//If already present, set frequency and percentage
			it->frequency = it->frequency + frequency;
			it->percentage = (it->percentage+percentage) / 2;
		}
	}

	void addContent(const std::vector<ConnectedCluster> &newContent)
	{
		for(const ConnectedCluster &c : newContent)
		{
			if(auto spContent = c.cluster.lock())
			{
				addContent(spContent, c.frequency, c.percentage);
			}
		}
	}

	void addReference(const std::shared_ptr<Cluster> &newReference)
	{
		if(findReference(newReference) == references.cend())
		{
			references.push_back(newReference);
		}
	}

	void addReferences(const std::vector<std::weak_ptr<Cluster> > &newReferences)
	{
		for(const std::weak_ptr<Cluster> &newReference : newReferences)
		{
			if(auto spReference = newReference.lock())
			{
				addReference(spReference);
			}
		}
	}

	void calculatePercentages()
	{
		//The percentage is defined by: word-frequency/reference-frequency
		std::size_t referenceFrequency = getReferenceFrequency();
		if(referenceFrequency == 0)return;

		for(auto it = content.begin(); it != content.end(); ++it)
		{
			const double frequency = double(it->frequency);
			it->percentage = frequency / referenceFrequency;
		}
	}

	/**
	  * Combines the given cluster into the current one
	 **/
	void addAll(const Cluster &c)
	{
		//TODO: note: actually this function should not exist at all! `Brain` needs to create a new Cluster instead with the combined `words` of both clusters!
		addReferences(c.references);
		addContent(c.content);

		calculatePercentages();
	}

	std::vector<ConnectedCluster>& getContent()
	{
		return content;
	}

	std::vector<std::weak_ptr<Cluster> >& getReferences()
	{
		return references;
	}

	size_t getFirstWord() const
	{
		return words[0];
	}

	std::string to_string(const std::vector<std::string> &allWords, int maxLevels=1) const
	{
		bool first = true;
		std::stringstream ss;
		ss<<"{ words: [";
		for(std::size_t word : words)
		{
			if(first)first = false;
			else ss<<",";
			ss<<allWords[word];
		}

		ss<<"], references: [";
		first = true;
		if(maxLevels > 0)
		{
			for(std::weak_ptr<Cluster> reference : references)
			{
				if(auto spReference = reference.lock())
				{
					if(first)first = false;
					else ss<<",";
					ss<<spReference->to_short_string(allWords, maxLevels-1);
				}
			}
		}
		else ss<<"...";

		ss<<"], content: [";
		first = true;
		if(maxLevels > 0)
		{
			for(const ConnectedCluster &content : content)
			{
				if(auto spContent = content.cluster.lock())
				{
					if(first)first = false;
					else ss<<",";
					ss<<spContent->to_short_string(allWords, maxLevels-1)<<"("<<content.frequency<<"x,"<<content.percentage*100<<"%)";
				}
			}
		}
		else ss<<"...";

		ss<<"]}";
		return ss.str();
	}

	std::string to_short_string(const std::vector<std::string> &allWords, int maxLevels=1) const
	{
		if(words.size() == 1)
		{
			std::stringstream ss;
			ss<<allWords[words[0]];

			if(references.size() > 0)
			{
				bool first = true;
				ss<<"(";
				if(maxLevels > 0)
				{
					for(std::weak_ptr<Cluster> reference : references)
					{
						if(auto spReference = reference.lock())
						{
							if(first)first = false;
							else ss<<",";
							ss<<spReference->to_short_string(allWords, maxLevels-1);
						}
					}
				}
				else ss<<"...";
				ss<<")";
			}

			return ss.str();
		}
		else return to_string(allWords, maxLevels-1);
	}

private:
	std::vector<std::size_t> words;
	std::vector<std::weak_ptr<Cluster> > references;
	std::vector<ConnectedCluster> content;

}; //end class Cluster