#pragma once

#include <wordindex.hpp>

#include <string>
#include <vector>


class WordContainer
{

public:
	WordContainer() :
		words(),
		wordIndices()
	{
		words.push_back(L"");
	}

	void clear()
	{
		words.clear();
		wordIndices.clear();

		words.push_back(L"");
	}

	WordIndex getEmptyWordIndex() const
	{
		return WordIndex(0);
	}

	WordIndex add(const std::wstring &word)
	{
		WordIndex result(words.size());
		words.push_back(word);
		wordIndices[word] = result;
		return result;
	}

	WordIndex getIndex(const std::wstring &token)
	{
		WordIndex result;

		auto it = wordIndices.find(token);
		if(it == wordIndices.end())
		{
			result = WordIndex(words.size());
			wordIndices[token] = result;
			words.push_back(token);
		}
		else
		{
			result = it->second;
		}

		return result;
	}

	WordIndex getExistingIndex(const std::wstring &token) const
	{
		WordIndex result;

		auto it = wordIndices.find(token);
		if(it == wordIndices.end())
		{
			result = getEmptyWordIndex();
		}
		else
		{
			result = it->second;
		}

		return result;
	}

	std::vector<WordIndex> getIndices(const std::vector<std::wstring> &tokens)
	{
		std::vector<WordIndex> indices;
		indices.reserve(tokens.size());

		for(const std::wstring &token : tokens)
		{
			auto it = wordIndices.find(token);
			if(it == wordIndices.end())
			{
				WordIndex result(words.size());
				indices.push_back(result);
				wordIndices[token] = result;
				words.push_back(token);
			}
			else
			{
				indices.push_back(it->second);
			}
		}

		return indices;
	}

	const std::wstring& operator[](WordIndex index) const
	{
		if(index.id >= words.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",words.size());
		return words[index.id];
	}

	std::wstring& operator[](WordIndex index)
	{
		if(index.id >= words.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",words.size());
		return words[index.id];
	}

	const std::vector<std::wstring>& getWords() const
	{
		return words;
	}

private:
	std::vector<std::wstring> words;
	std::map<std::wstring, WordIndex> wordIndices;

}; //end class WordContainer