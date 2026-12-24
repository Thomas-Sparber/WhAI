#pragma once

#include <clustercontainer.hpp>
#include <clusterindex.hpp>
#include <connectedword.hpp>
#include <logger.hpp>
#include <nextword.hpp>
#include <source.hpp>
#include <sourceindex.hpp>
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
		references(),
		content(),
		nextWords(),
		sources(),
		totalFrequency()
	{}

	Cluster(WordIndex reference1, WordIndex reference2) :
		references(),
		content(),
		nextWords(),
		sources(),
		totalFrequency()
	{
		references.push_back(reference1);
		references.push_back(reference2);

		std::sort(references.begin(), references.end());
	}

	Cluster(std::vector<WordIndex> &new_references) :
		references(new_references),
		content(),
		nextWords(),
		sources(),
		totalFrequency()
	{
		std::sort(references.begin(), references.end());
	}

	bool containsReference(WordIndex reference) const
	{
		auto it = std::lower_bound(references.begin(), references.end(), reference);

		return (it != references.end() && *it == reference);
	}

	const std::vector<WordIndex>& getSignature() const
	{
		return references;
	}

	std::vector<WordIndex>* getSignaturePointer()
	{
		return &references;
	}

	static std::vector<WordIndex> createSignature(const std::vector<WordIndex> &references)
	{
		std::vector<WordIndex> signature = references;

		std::sort(signature.begin(), signature.end());
		return signature;
	}

	static std::vector<WordIndex> createSignature(WordIndex reference1, WordIndex reference2)
	{
		if (reference2 < reference1)
		{
			return { reference2, reference1 };
		}
		return { reference1, reference2 };
	}

	std::vector<ConnectedWord>::const_iterator findContent(const ConnectedWord &connectedWord) const
	{
		auto it = std::lower_bound(content.begin(), content.end(), connectedWord.word);

		if(it != content.end() && it->word == connectedWord.word)
		{
			return it;
		}

		return content.end();
	}

	std::vector<ConnectedWord>::const_iterator findContent(WordIndex word) const
	{
		auto it = std::lower_bound(content.begin(), content.end(), word);

		if(it != content.end() && it->word == word)
		{
			return it; 
		}

		return content.end();
	}

	std::vector<ConnectedWord>::iterator findContent(WordIndex word)
	{
		auto it = std::lower_bound(content.begin(), content.end(), word);

		if(it != content.end() && word == it->word)
		{
			return it; 
		}

		return content.end();
	}

	/*std::vector<ConnectedWord> findContent(WordIndex word) const
	{
		std::vector<ConnectedWord> result;

		for(auto it = content.begin(); it != content.end(); ++it)
		{
			if(it->word == word)
			{
				result.push_back(*it);
			}
		}

		return result;
	}*/

	std::vector<NextWord>::const_iterator findNextWord(const NextWord &nextWord) const
	{
		auto it = std::lower_bound(nextWords.begin(), nextWords.end(), std::make_pair(nextWord.word, nextWord.nextWord));

		if(it != nextWords.end() && it->word == nextWord.word && it->nextWord == nextWord.nextWord)
		{
			return it;
		}

		return nextWords.end();
	}

	std::vector<NextWord>::const_iterator findNextWord(WordIndex word, WordIndex nextWord) const
	{
		auto it = std::lower_bound(nextWords.begin(), nextWords.end(), std::make_pair(word, nextWord));

		if(it != nextWords.end() && it->word == word && it->nextWord == nextWord)
		{
			return it; 
		}

		return nextWords.end();
	}

	std::vector<NextWord>::iterator findNextWord(WordIndex word, WordIndex nextWord)
	{
		auto it = std::lower_bound(nextWords.begin(), nextWords.end(), std::make_pair(word, nextWord));

		if(it != nextWords.end() && word == it->word && it->nextWord == nextWord)
		{
			return it; 
		}

		return nextWords.end();
	}

	std::vector<NextWord> findNextWords(WordIndex word) const
	{
		std::vector<NextWord> result;

		for(auto it = nextWords.begin(); it != nextWords.end(); ++it)
		{
			if(it->word == word)
			{
				result.push_back(*it);
			}
		}

		return result;
	}

	std::vector<WordIndex>::const_iterator findReference(WordIndex word) const
	{
		auto it = std::lower_bound(references.begin(), references.end(), word);

		if(it != references.end() && *it == word)
		{
			return it;
		}

		return references.cend();
	}

	float compare(const Cluster &cl) const
	{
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

		/*double compareCounter = c1->content.size();

		auto it1 = c1->content.begin();
		auto it2 = c2->content.begin();

		while(it1 != c1->content.end())
		{
			WordIndex currentWord1 = it1->word;
			double weight1 = 0.0;
			int count1 = 0;
			while(it1 != c1->content.end() && it1->word == currentWord1)
			{
				weight1 += (static_cast<double>(it1->frequency) * it1->percentage);
				count1++;
				++it1;
			}

			while(it2 != c2->content.end() && it2->word < currentWord1)
			{
				++it2;
			}

			if(it2 != c2->content.end() && currentWord1 == it2->word)
			{
				WordIndex currentWord2 = it2->word;

				double weight2 = 0.0;
				while(it2 != c2->content.end() && it2->word == currentWord2)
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
		}*/

		auto it1 = c1->content.begin();
		auto it2 = c2->content.begin();

		double compareCounter = c1->content.size();

		while(it1 != c1->content.end() && it2 != c2->content.end())
		{
			if(it1->word < it2->word)
			{
				compareCounter -= 1.0;
				++it1;
			}
			else if(it2->word < it1->word)
			{
				++it2;
			}
			else 
			{
				double ratioC1 = static_cast<double>(it1->frequency) * it1->percentage / static_cast<double>(c1->totalFrequency);
				double ratioC2 = static_cast<double>(it2->frequency) * it2->percentage / static_cast<double>(c2->totalFrequency);

				double difference = 0.0;
				if(std::abs(ratioC1 - ratioC2) >= 0.0001)
				{
					difference = std::abs(ratioC1 - ratioC2) / std::max(ratioC1, ratioC2);
				}
				
				compareCounter -= difference;

				++it1;
				++it2;
			}
		}

		compareCounter -= std::distance(it1, c1->content.end());

		if(compareCounter < 0.0) compareCounter = 0.0;

		float score = static_cast<float>(compareCounter / c1->content.size());
		//float referencesFactor = static_cast<float>(std::min(c1->references.size(), c2->references.size())) / std::max(c1->references.size(), c2->references.size());
		float contentFactor = static_cast<float>(std::min(c1->content.size(), c2->content.size())) / std::max(c1->content.size(), c2->content.size());

		return score * /*std::sqrt(*/contentFactor/*)*/;
		//return (score * 0.7f) + (referencesFactor * 0.1f) + (contentFactor * 0.1f);
	}

	std::size_t getReferenceFrequency() const
	{
		//Calculates the sum of the frequencies of the references
		std::size_t referenceFrequency = 0;
		for(WordIndex reference : references)
		{
			auto referenceInContent = findContent(reference);
			if(referenceInContent != content.cend())
			{
				referenceFrequency += referenceInContent->frequency;
			}
			else Logger::WRITE_TO_LOG(Logger::Error, "Reference not found in Content! references: ",references.size(),", content: ",content.size());
		}

		return referenceFrequency;
	}

	void addContent(WordIndex word, unsigned int frequency, float percentage)
	{
		auto it = std::lower_bound(content.begin(), content.end(), word);

		if(it != content.end() && word == it->word)
		{
			it->frequency += frequency;
			it->percentage = (it->percentage+percentage) / 2;
		}
		else
		{
			content.insert(it, ConnectedWord(word, frequency, percentage));
		}
	}

	void addContent(const std::vector<ConnectedWord> &newContent)
	{
		if(&newContent == &content)return;

		for(const ConnectedWord &c : newContent)
		{
			addContent(c.word, c.frequency, c.percentage);
		}
	}

	void setContent(const std::vector<ConnectedWord> &newContent1, const std::vector<ConnectedWord> &newContent2)
	{
		content.clear();
		addContent(newContent1, newContent2);
	}

	void addContent(const std::vector<ConnectedWord> &newContent1, const std::vector<ConnectedWord> &newContent2)
	{
		content.reserve(content.size() + newContent1.size() + newContent2.size());

		content.insert(content.end(), newContent1.begin(), newContent1.end());
		content.insert(content.end(), newContent2.begin(), newContent2.end());

		if(content.empty()) return;

		std::sort(content.begin(), content.end());

		std::size_t writeIdx = 0;
		
		for(std::size_t readIdx = 1; readIdx < content.size(); ++readIdx)
		{
			if(content[writeIdx].word == content[readIdx].word)
			{
				content[writeIdx].frequency += content[readIdx].frequency;
				content[writeIdx].percentage = (content[writeIdx].percentage + content[readIdx].percentage) / 2.0f;
			}
			else
			{
				writeIdx++;
				if(writeIdx != readIdx)
				{
					content[writeIdx] = content[readIdx];
				}
			}
		}

		content.resize(writeIdx + 1);
	}
	
	void addNextWord(WordIndex word, WordIndex nextWord, unsigned int frequency)
	{
		auto it = std::lower_bound(nextWords.begin(), nextWords.end(), std::make_pair(word, nextWord));

		if(it != nextWords.end() && word == it->word && nextWord == it->nextWord)
		{
			it->frequency += frequency;
		}
		else
		{
			nextWords.insert(it, NextWord(word, nextWord, frequency));
		}
	}

	void addNextWords(const std::vector<NextWord> &newNextWords)
	{
		if(&newNextWords == &nextWords)return;

		for(const NextWord &c : newNextWords)
		{
			addNextWord(c.word, c.nextWord, c.frequency);
		}
	}

	void setNextWords(const std::vector<NextWord> &newNextWords1, const std::vector<NextWord> &newNextWords2)
	{
		nextWords.clear();
		addNextWords(newNextWords1, newNextWords2);
	}

	void addNextWords(const std::vector<NextWord> &newNextWords1, const std::vector<NextWord> &newNextWords2)
	{
		nextWords.reserve(nextWords.size() + newNextWords1.size() + newNextWords2.size());

		nextWords.insert(nextWords.end(), newNextWords1.begin(), newNextWords1.end());
		nextWords.insert(nextWords.end(), newNextWords2.begin(), newNextWords2.end());

		if(nextWords.empty()) return;

		std::sort(nextWords.begin(), nextWords.end());

		std::size_t writeIdx = 0;
		
		for(std::size_t readIdx = 1; readIdx < nextWords.size(); ++readIdx)
		{
			if(nextWords[writeIdx].word == nextWords[readIdx].word && nextWords[writeIdx].nextWord == nextWords[readIdx].nextWord)
			{
				nextWords[writeIdx].frequency += nextWords[readIdx].frequency;
			}
			else
			{
				writeIdx++;
				if(writeIdx != readIdx)
				{
					nextWords[writeIdx] = nextWords[readIdx];
				}
			}
		}

		nextWords.resize(writeIdx + 1);
	}

	void addSource(SourceIndex source, std::size_t frequency)
	{
		auto it = std::lower_bound(sources.begin(), sources.end(), source);

		if(it != sources.end() && source == it->source)
		{
			it->frequency += frequency;
		}
		else
		{
			sources.insert(it, Source(source, frequency));
		}
	}

	void addSources(const std::vector<Source> &newSources)
	{
		if(&newSources == &sources)return;

		for(const Source &src : newSources)
		{
			addSource(src.source, src.frequency);
		}
	}

	void addSources(const std::vector<Source> &newSources1, const std::vector<Source> &newSources2)
	{
		sources.reserve(sources.size() + newSources1.size() + newSources2.size());

		sources.insert(sources.end(), newSources1.begin(), newSources1.end());
		sources.insert(sources.end(), newSources2.begin(), newSources2.end());

		if(sources.empty()) return;

		std::sort(sources.begin(), sources.end());

		std::size_t writeIdx = 0;
		
		for(std::size_t readIdx = 1; readIdx < sources.size(); ++readIdx)
		{
			if(sources[writeIdx].source == sources[readIdx].source)
			{
				sources[writeIdx].frequency += sources[readIdx].frequency;
			}
			else
			{
				writeIdx++;
				if(writeIdx != readIdx)
				{
					sources[writeIdx] = sources[readIdx];
				}
			}
		}

		sources.resize(writeIdx + 1);
	}

	void addReference(WordIndex newReference)
	{
		if(findReference(newReference) == references.cend())
		{
			references.push_back(newReference);
			std::sort(references.begin(), references.end());
		}
	}

	void addReferences(const std::vector<WordIndex> &newReferences)
	{
		for(WordIndex newReference : newReferences)
		{
			if(findReference(newReference) == references.cend())
			{
				references.push_back(newReference);
			}
		}

		std::sort(references.begin(), references.end());
	}

	void setReferences(const std::vector<WordIndex> &newReferences1, const std::vector<WordIndex> &newReferences2)
	{
		references.clear();
		references.reserve(newReferences1.size() + newReferences2.size());
		references.insert(references.end(), newReferences1.begin(), newReferences1.end());
		references.insert(references.end(), newReferences2.begin(), newReferences2.end());

		std::sort(references.begin(), references.end());
		references.erase(std::unique(references.begin(), references.end()), references.end());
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

		double dTotalFrequency = 0;
		for(const ConnectedWord& item : content)
		{
			dTotalFrequency += item.frequency * item.percentage;
		}

		totalFrequency = static_cast<unsigned int>(dTotalFrequency);
	}

	std::vector<ConnectedWord>& getContent()
	{
		return content;
	}

	std::vector<NextWord>& getNextWords()
	{
		return nextWords;
	}

	std::vector<Source>& getSources()
	{
		return sources;
	}

	std::vector<WordIndex>& getReferences()
	{
		return references;
	}

	// Frees content, successors and sources. Used for intermediate clusters of a dreaming pass that were merged
	// into a new cluster and are not referenced anymore (the signature is kept for the signature index).
	void releaseMemory()
	{
		std::vector<ConnectedWord>().swap(content);
		std::vector<NextWord>().swap(nextWords);
		std::vector<Source>().swap(sources);
		totalFrequency = 0;
	}

	std::size_t getReferencesSize() const
	{
		return references.size();
	}

	WordIndex getFirstReference() const
	{
		return references[0];
	}

	std::vector<NextWord> predictNext(WordIndex currentWord) const
	{
		std::vector<NextWord> result;

		auto it = std::lower_bound(nextWords.begin(), nextWords.end(), currentWord, [](const NextWord& a, WordIndex id)
		{
            return a.word < id;
        });

		while(it != nextWords.end() && it->word == currentWord)
		{
			result.push_back(*it);
			it++;
		}

		return result;
	}

	std::string to_string(const WordContainer &wc) const
	{
		bool first = true;
		std::stringstream ss;

		ss<<"references: [";
		first = true;
		for(WordIndex reference : references)
		{
			const std::string &spReference = wc[reference];
			if(first)first = false;
			else ss<<",";
			ss<<spReference;
		}

#if 0
		ss<<"], content: [";
		first = true;
		for(const ConnectedWord &c : content)
		{
			const std::string &spContent = wc[c.word];
			if(first)first = false;
			else ss<<",";
			ss<<spContent<<"("<<c.frequency<<"x,"<<c.percentage*100<<"%)";
		}
#endif

		ss<<"] }";
		return ss.str();
	}

	std::string to_short_string(const WordContainer &wc) const
	{
		if(references.size() == 1)
		{
			std::stringstream ss;
			ss<<wc[references[0]];

			return ss.str();
		}
		else return to_string(wc);
	}

	void save(std::ostream &out) const
	{
		std::uint64_t cNumRefs = references.size();
		out.write(reinterpret_cast<const char*>(&cNumRefs), sizeof(cNumRefs));
		for(WordIndex ref : references)
		{
			std::uint64_t refId = ref.id;
			out.write(reinterpret_cast<const char*>(&refId), sizeof(refId));
		}

		std::uint64_t cNumContent = content.size();
		out.write(reinterpret_cast<const char*>(&cNumContent), sizeof(cNumContent));
		for(const ConnectedWord &cont : content)
		{
			std::uint64_t contId = cont.word.id;
			std::uint32_t frequency = cont.frequency;
			//float percentage = cont.percentage;
			out.write(reinterpret_cast<const char*>(&contId), sizeof(contId));
			out.write(reinterpret_cast<const char*>(&frequency), sizeof(frequency));
		}

		std::uint64_t cNumNextWords = nextWords.size();
		out.write(reinterpret_cast<const char*>(&cNumNextWords), sizeof(cNumNextWords));
		for(const NextWord &next : nextWords)
		{
			std::uint64_t contId = next.word.id;
			std::uint64_t contNextId = next.nextWord.id;
			std::uint32_t frequency = next.frequency;
			out.write(reinterpret_cast<const char*>(&contId), sizeof(contId));
			out.write(reinterpret_cast<const char*>(&contNextId), sizeof(contNextId));
			out.write(reinterpret_cast<const char*>(&frequency), sizeof(frequency));
		}

		std::uint64_t cNumSources = sources.size();
		out.write(reinterpret_cast<const char*>(&cNumSources), sizeof(cNumSources));
		for(const Source &src : sources)
		{
			std::uint64_t srcId = src.source.id;
			std::uint32_t frequency = src.frequency;
			out.write(reinterpret_cast<const char*>(&srcId), sizeof(srcId));
			out.write(reinterpret_cast<const char*>(&frequency), sizeof(frequency));
		}
	}

	void load(std::istream &in)
	{
		std::uint64_t cNumRefs;
		in.read(reinterpret_cast<char*>(&cNumRefs), sizeof(cNumRefs));
		references.resize(cNumRefs);
		for(std::uint64_t r = 0; r < cNumRefs; ++r)
		{
			std::uint64_t refId;
			in.read(reinterpret_cast<char*>(&refId), sizeof(refId));
			references[r] = WordIndex(refId);
		}

		std::sort(references.begin(), references.end());

		std::uint64_t cNumContent;
		in.read(reinterpret_cast<char*>(&cNumContent), sizeof(cNumContent));
		content.resize(cNumContent);
		for(std::uint64_t i = 0; i < cNumContent; ++i)
		{
			std::uint64_t contId;
			std::uint32_t freq;
			in.read(reinterpret_cast<char*>(&contId), sizeof(contId));
			in.read(reinterpret_cast<char*>(&freq), sizeof(freq));
			content[i] = { WordIndex(contId), freq, 0.0f };
		}

		std::sort(content.begin(), content.end());

		std::uint64_t cNumNextWords;
		in.read(reinterpret_cast<char*>(&cNumNextWords), sizeof(cNumNextWords));
		nextWords.resize(cNumNextWords);
		for(std::uint64_t i = 0; i < cNumNextWords; ++i)
		{
			std::uint64_t contId;
			std::uint64_t contNextId;
			std::uint32_t freq;
			in.read(reinterpret_cast<char*>(&contId), sizeof(contId));
			in.read(reinterpret_cast<char*>(&contNextId), sizeof(contNextId));
			in.read(reinterpret_cast<char*>(&freq), sizeof(freq));
			nextWords[i] = { WordIndex(contId), WordIndex(contNextId), freq };
		}

		std::sort(nextWords.begin(), nextWords.end());

		std::uint64_t cNumSources;
		in.read(reinterpret_cast<char*>(&cNumSources), sizeof(cNumSources));
		sources.resize(cNumSources);
		for(std::uint64_t i = 0; i < cNumSources; ++i)
		{
			std::uint64_t srcId;
			std::uint32_t freq;
			in.read(reinterpret_cast<char*>(&srcId), sizeof(srcId));
			in.read(reinterpret_cast<char*>(&freq), sizeof(freq));
			sources[i] = { SourceIndex(srcId), freq };
		}

		std::sort(sources.begin(), sources.end());

		calculatePercentages();
	}

private:
	std::vector<WordIndex> references;
	std::vector<ConnectedWord> content;
	std::vector<NextWord> nextWords;
	std::vector<Source> sources;
	unsigned int totalFrequency;

}; //end class Cluster