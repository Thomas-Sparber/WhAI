#pragma once

#include <clustercontainer.hpp>
#include <clusterindex.hpp>
#include <connectedcluster.hpp>
#include <logger.hpp>
#include <wordcontainer.hpp>
#include <wordindex.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <vector>

class Cluster
{

public:
	Cluster() :
		words(),
		references(),
		content(),
		totalFrequency()
	{}

	Cluster(WordIndex word) :
		words(),
		references(),
		content(),
		totalFrequency()
	{
		words.push_back(word);
	}

	Cluster(WordIndex word, ClusterIndex reference) :
		words(),
		references(),
		content(),
		totalFrequency()
	{
		words.push_back(word);
		references.push_back(reference);
	}

	Cluster(WordIndex word, std::vector<ClusterIndex> &new_references) :
		words(),
		references(new_references),
		content(),
		totalFrequency()
	{
		words.push_back(word);
	}

	bool containsWord(WordIndex word) const
	{
		return std::find(words.cbegin(), words.cend(), word) != words.cend();
	}

	std::vector<std::size_t> getSignature(const ClusterContainer &cc) const
	{
		return Cluster::createSignature(words, references, cc);
	}

	static std::vector<std::size_t> createSignature(const std::vector<WordIndex> &words, const std::vector<ClusterIndex> &references, const ClusterContainer &cc)
	{
		std::vector<std::size_t> signature;

		for(WordIndex word : words)
		{
			signature.push_back(word.id);
		}
		
		for(ClusterIndex reference : references)
		{
			if(auto sp = cc[reference])
			{
				if(!sp->words.empty())
				{
					signature.push_back(sp->words[0].id);
				}
			}
			else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. Words: ",words," references: ",references.size());
		}
		std::sort(signature.begin(), signature.begin() + words.size());
		std::sort(signature.begin() + words.size(), signature.end());
		return signature;
	}

	static std::vector<std::size_t> createSignature(WordIndex word, ClusterIndex reference, const ClusterContainer &cc)
	{
		std::vector<std::size_t> signature = { word.id };
		if(auto sp = cc[reference])
		{
			if(!sp->words.empty())
			{
				signature.push_back(sp->words[0].id);
			}
		}
		else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. Words: ",word," references: ",reference);
		std::sort(signature.begin() + 1, signature.end());
		return signature;
	}

	static std::vector<std::size_t> createSignature(WordIndex word, WordIndex referenceWord)
	{
		std::vector<std::size_t> signature = { word.id, referenceWord.id };
		return signature;
	}

	std::vector<ConnectedCluster>::const_iterator findContent(const ConnectedCluster &connectedCluster) const
	{
		auto it = std::lower_bound(content.begin(), content.end(), std::make_pair(connectedCluster.cluster, connectedCluster.nextCluster));

		if(it != content.end() && it->cluster == connectedCluster.cluster && it->nextCluster == connectedCluster.nextCluster)
		{
			return it;
		}

		return content.end();
	}

	std::vector<ConnectedCluster>::const_iterator findContent(ClusterIndex cluster, ClusterIndex nextCluster) const
	{
		auto it = std::lower_bound(content.begin(), content.end(), std::make_pair(cluster, nextCluster));

		if(it != content.end() && it->cluster == cluster && it->nextCluster == nextCluster)
		{
			return it; 
		}

		return content.end();
	}

	std::vector<ConnectedCluster>::iterator findContent(ClusterIndex cluster, ClusterIndex nextCluster)
	{
		auto it = std::lower_bound(content.begin(), content.end(), std::make_pair(cluster, nextCluster));

		if(it != content.end() && cluster == it->cluster && it->nextCluster == nextCluster)
		{
			return it; 
		}

		return content.end();
	}

	std::vector<ConnectedCluster> findContent(WordIndex word, const ClusterContainer &cc) const
	{
		std::vector<ConnectedCluster> result;

		for(auto it = content.begin(); it != content.end(); ++it)
		{
			if(auto spContent = cc[it->cluster])
			{
				auto wordIt = std::find(spContent->words.cbegin(), spContent->words.cend(), word);
				if(wordIt != spContent->words.cend())
				{
					result.push_back(*it);
				}
			}
			else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. words: ",words,", references: ",references.size(),", content: ",content.size());
		}

		return result;
	}

	std::vector<ClusterIndex>::const_iterator findReference(ClusterIndex cluster) const
	{
		return std::find(references.cbegin(), references.cend(), cluster);
	}

	std::vector<WordIndex> getReferenceWords(const ClusterContainer &cc) const
	{
		std::vector<WordIndex> result;

		for(ClusterIndex reference : references)
		{
			if(std::shared_ptr<Cluster> cluster = cc[reference])
			{
				result.insert(result.end(), cluster->words.begin(), cluster->words.end());
			}
			else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. words: reference",reference,", ",words,", references: ",references.size(),", content: ",content.size());
		}

		return result;
	}

	float compare(const Cluster &cl) const
	{
		/*const Cluster *c1 = (cl.content.size() < this->content.size() ? &cl : this);
		const Cluster *c2 = (cl.content.size() < this->content.size() ? this : &cl);

		if(c1->content.empty()) return 1.0f;
		if(c1->totalFrequency == 0 || c2->totalFrequency == 0) return 1.0f;

		double score = 0.0;
    
		auto it1 = c1->content.begin();
		auto it2 = c2->content.begin();

		while(it1 != c1->content.end())
		{
			ClusterIndex target = it1->cluster;
			double sumFreq1 = 0;
			int count1 = 0;

			while(it1 != c1->content.end() && it1->cluster == target) {
				sumFreq1 += (static_cast<double>(it1->frequency) * it1->percentage);
				count1++;
				++it1;
			}

			if(it2 != c2->content.end() && it2->cluster == target)
				{
					double sumFreq2 = 0;
					while(it2 != c2->content.end() && it2->cluster == target)
					{
						sumFreq2 += (static_cast<double>(it2->frequency) * it2->percentage);
						++it2;
					}

					double ratio1 = sumFreq1 / c1->totalFrequency;
				double ratio2 = sumFreq2 / c2->totalFrequency;
				
				double penalty = 0.0;
				if(std::abs(ratio1 - ratio2) >= 0.0001) {
					penalty = std::abs(ratio1 - ratio2) / std::max(ratio1, ratio2);
				}
				
				score += (1.0 - penalty) * count1;
			}
		}

		return static_cast<float>(score / c1->content.size());*/
		
		

		const Cluster *c1 = (cl.content.size() < this->content.size() ? &cl : this);
		const Cluster *c2 = (cl.content.size() < this->content.size() ? this : &cl);

		if(c1->content.empty())
		{
			Logger::WRITE_TO_LOG(Logger::Warning, "c1 is empty!");
			return 1.0f;
		}

		if(c1->totalFrequency == 0 || c2->totalFrequency == 0)
		{
			Logger::WRITE_TO_LOG(Logger::Warning, "Total frequency is 0: ",c1->totalFrequency,", ",c2->totalFrequency);
			return 1.0f;
		}

		double compareCounter = c1->content.size();

		auto it1 = c1->content.begin();
		auto it2 = c2->content.begin();

		while(it1 != c1->content.end())
		{
			ClusterIndex currentCluster1 = it1->cluster;
			double weight1 = 0.0;
			int count1 = 0;
			while(it1 != c1->content.end() && it1->cluster == currentCluster1)
			{
				weight1 += (static_cast<double>(it1->frequency) * it1->percentage);
				count1++;
				++it1;
			}

			while(it2 != c2->content.end() && it2->cluster < currentCluster1)
			{
				++it2;
			}

			if(it2 != c2->content.end() && currentCluster1 == it2->cluster)
			{
				ClusterIndex currentCluster2 = it2->cluster;

				double weight2 = 0.0;
				while(it2 != c2->content.end() && it2->cluster == currentCluster2)
				{
					weight2 += (static_cast<double>(it2->frequency) * it2->percentage);
					++it2;
				}

				double ratioC1 = weight1 / static_cast<double>(c1->totalFrequency);
				double ratioC2 = weight2 / static_cast<double>(c2->totalFrequency);

				double difference = 0.0;
				if(std::abs(ratioC1 - ratioC2) >= 0.0001)
				{
					difference = std::abs(ratioC1 - ratioC2) / std::max(ratioC1, ratioC2);
				}
				compareCounter -= (difference * count1);
			}
			else
			{
				compareCounter -= count1;
			}
		}

		if(compareCounter < 0.0) compareCounter = 0.0;

		float score = static_cast<float>(compareCounter / c1->content.size());
		//float wordsFactor = static_cast<float>(std::min(c1->words.size(), c2->words.size())) / std::max(c1->words.size(), c2->words.size());
		//float referencesFactor = static_cast<float>(std::min(c1->references.size(), c2->references.size())) / std::max(c1->references.size(), c2->references.size());
		float contentFactor = static_cast<float>(std::min(c1->content.size(), c2->content.size())) / std::max(c1->content.size(), c2->content.size());

		return score * /*std::sqrt(*/contentFactor/*)*/;
		//return (score * 0.7f) + (wordsFactor * 0.1f) + (referencesFactor * 0.1f) + (contentFactor * 0.1f);
	}

	std::size_t getReferenceFrequency(const ClusterContainer &cc) const
	{
		//Calculates the sum of the frequencies of the references
		std::size_t referenceFrequency = 0;
		for(ClusterIndex reference : references)
		{
			if(auto spReference = cc[reference])
			{
				for(WordIndex word : spReference->words)
				{
					const std::vector<ConnectedCluster> &referenceInContent = findContent(word, cc);
					for(const ConnectedCluster &c : referenceInContent)
					{
						referenceFrequency += c.frequency;
					}
					if(referenceInContent.size() == 0)Logger::WRITE_TO_LOG(Logger::Error, "Reference not found in Content! words:",words,", references: ",references.size(),", content: ",content.size());
				}
			}
			else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. words: ",words,", references: ",references.size());
		}

		return referenceFrequency;
	}

	void addContent(ClusterIndex cluster, ClusterIndex nextCluster, unsigned int frequency, float percentage)
	{
		auto it = std::lower_bound(content.begin(), content.end(), std::make_pair(cluster, nextCluster));

		if(it != content.end() && cluster == it->cluster && nextCluster == it->nextCluster)
		{
			it->frequency += frequency;
			it->percentage = (it->percentage+percentage) / 2;
		}
		else
		{
			content.insert(it, ConnectedCluster{cluster, nextCluster, frequency, percentage});
		}
	}

	void addContent(const std::vector<ConnectedCluster> &newContent)
	{
		if(&newContent == &content)return;

		for(const ConnectedCluster &c : newContent)
		{
			addContent(c.cluster, c.nextCluster, c.frequency, c.percentage);
		}
	}

	void addReference(ClusterIndex newReference)
	{
		if(findReference(newReference) == references.cend())
		{
			references.push_back(newReference);
		}
	}

	void addReferences(const std::vector<ClusterIndex> &newReferences)
	{
		for(ClusterIndex newReference : newReferences)
		{
			addReference(newReference);
		}
	}

	void addWord(WordIndex word)
	{
		if(std::find(words.cbegin(), words.cend(), word) == words.cend())
		{
			words.push_back(word);
		}
	}

	void addWords(const std::vector<WordIndex> &newWords)
	{
		for(WordIndex word : newWords)
		{
			addWord(word);
		}
	}

	void calculatePercentages(const ClusterContainer &cc)
	{
		//The percentage is defined by: word-frequency/reference-frequency
		std::size_t referenceFrequency = getReferenceFrequency(cc);
		if(referenceFrequency == 0)return;

		for(auto it = content.begin(); it != content.end(); ++it)
		{
			const double frequency = double(it->frequency);
			it->percentage = frequency / referenceFrequency;
		}

		double dTotalFrequency = 0;
		for(const ConnectedCluster& item : content)
		{
			dTotalFrequency += item.frequency * item.percentage;
		}

		totalFrequency = static_cast<unsigned int>(dTotalFrequency);
	}

	std::vector<ConnectedCluster>& getContent()
	{
		return content;
	}

	std::vector<ClusterIndex>& getReferences()
	{
		return references;
	}

	std::size_t getReferencesSize() const
	{
		return references.size();
	}

	std::vector<WordIndex>& getWords()
	{
		return words;
	}

	std::size_t getWordsSize() const
	{
		return words.size();
	}

	WordIndex getFirstWord() const
	{
		return words[0];
	}

	std::vector<ConnectedCluster> predictNext(ClusterIndex cluster) const
	{
		std::vector<ConnectedCluster> result;

		auto it = std::lower_bound(content.begin(), content.end(), cluster, [](const ConnectedCluster& a, ClusterIndex id)
		{
            return a.cluster < id;
        });

		while(it != content.end() && it->cluster == cluster)
		{
			result.push_back(*it);
			it++;
		}

		return result;
	}

	std::string to_string(const WordContainer &wc, const ClusterContainer &cc, int maxLevels=1) const
	{
		bool first = true;
		std::stringstream ss;
		ss<<"{ words: [";
		for(WordIndex word : words)
		{
			if(first)first = false;
			else ss<<",";
			ss<<wc[word];
		}

		ss<<"], references: [";
		first = true;
		if(maxLevels > 0)
		{
			for(ClusterIndex reference : references)
			{
				if(auto spReference = cc[reference])
				{
					if(first)first = false;
					else ss<<",";
					ss<<spReference->to_short_string(wc, cc, maxLevels-1);
				}
				else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. words: ",words,", references: ",references.size());
			}
		}
		else ss<<"...";

#if 0
		ss<<"], content: [";
		first = true;
		if(maxLevels > 0)
		{
			for(const ConnectedCluster &c : content)
			{
				if(auto spContent = cc[c.cluster])
				{
					if(first)first = false;
					else ss<<",";
					ss<<spContent->to_short_string(wc, cc, maxLevels-1)<<"("<<c.frequency<<"x,"<<c.percentage*100<<"%)";
				}
				else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. words: ",words,", references: ",references.size(),", content: ",content.size());
			}
		}
		else ss<<"...";
#endif

		ss<<"] }";
		return ss.str();
	}

	std::string to_short_string(const WordContainer &wc, const ClusterContainer &cc, int maxLevels=1) const
	{
		if(words.size() == 1)
		{
			std::stringstream ss;
			ss<<wc[words[0]];

			if(references.size() > 0)
			{
				bool first = true;
				ss<<"(";
				if(maxLevels > 0)
				{
					for(ClusterIndex reference : references)
					{
						if(auto spReference = cc[reference])
						{
							if(first)first = false;
							else ss<<",";
							ss<<spReference->to_short_string(wc, cc, maxLevels-1);
						}
						else Logger::WRITE_TO_LOG(Logger::Error, "Ouch. words: ",words,", references: ",references.size());
					}
				}
				else ss<<"...";
				ss<<")";
			}

			return ss.str();
		}
		else return to_string(wc, cc, maxLevels-1);
	}

	void save(std::ostream &out) const
	{
		std::uint64_t cNumWords = words.size();
		out.write(reinterpret_cast<const char*>(&cNumWords), sizeof(cNumWords));
		if(cNumWords > 0)
		{
			for(WordIndex w : words)
			{
				uint64_t word = w.id;
				out.write(reinterpret_cast<const char*>(&word), sizeof(word));
			}
		}

		std::uint64_t cNumRefs = references.size();
		out.write(reinterpret_cast<const char*>(&cNumRefs), sizeof(cNumRefs));
		for(ClusterIndex ref : references)
		{
			std::uint64_t refId = ref.id;
			out.write(reinterpret_cast<const char*>(&refId), sizeof(refId));
		}

		std::uint64_t cNumContent = content.size();
		out.write(reinterpret_cast<const char*>(&cNumContent), sizeof(cNumContent));
		for(const ConnectedCluster &cont : content)
		{
			std::uint64_t contId = cont.cluster.id;
			std::uint64_t contNextId = cont.nextCluster.id;
			std::uint32_t frequency = cont.frequency;
			//float percentage = cont.percentage;
			out.write(reinterpret_cast<const char*>(&contId), sizeof(contId));
			out.write(reinterpret_cast<const char*>(&contNextId), sizeof(contNextId));
			out.write(reinterpret_cast<const char*>(&frequency), sizeof(frequency));
			//out.write(reinterpret_cast<const char*>(&percentage), sizeof(percentage));
		}
	}

	void load(std::istream &in, const ClusterContainer &cc)
	{
		std::uint64_t cNumWords;
		in.read(reinterpret_cast<char*>(&cNumWords), sizeof(cNumWords));
		words.resize(cNumWords);
		for(std::uint64_t w = 0; w < cNumWords; ++w)
		{
			std::uint64_t word;
			in.read(reinterpret_cast<char*>(&word), sizeof(word));
			words[w] = WordIndex(word);
		}

		std::uint64_t cNumRefs;
		in.read(reinterpret_cast<char*>(&cNumRefs), sizeof(cNumRefs));
		references.resize(cNumRefs);
		for(std::uint64_t r = 0; r < cNumRefs; ++r)
		{
			std::uint64_t refId;
			in.read(reinterpret_cast<char*>(&refId), sizeof(refId));
			references[r] = ClusterIndex(refId);
		}

		std::uint64_t cNumContent;
		in.read(reinterpret_cast<char*>(&cNumContent), sizeof(cNumContent));
		content.resize(cNumContent);
		for(std::uint64_t i = 0; i < cNumContent; ++i)
		{
			std::uint64_t contId;
			std::uint64_t contNextId;
			std::uint32_t freq;
			//float perc;
			in.read(reinterpret_cast<char*>(&contId), sizeof(contId));
			in.read(reinterpret_cast<char*>(&contNextId), sizeof(contNextId));
			in.read(reinterpret_cast<char*>(&freq), sizeof(freq));
			//in.read(reinterpret_cast<char*>(&perc), sizeof(perc));
			content[i] = { ClusterIndex(contId), ClusterIndex(contNextId), freq, 0.0f };
		}

		std::sort(content.begin(), content.end());

		calculatePercentages(cc);
	}

private:
	std::vector<WordIndex> words;
	std::vector<ClusterIndex> references;
	std::vector<ConnectedCluster> content;
	unsigned int totalFrequency;

}; //end class Cluster