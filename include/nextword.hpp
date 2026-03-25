#pragma once

#include <wordindex.hpp>

struct NextWord
{

public:
	NextWord() :
		word(),
		nextWord(),
		frequency()
	{}

	NextWord(WordIndex s_word, WordIndex s_nextWord, std::size_t s_frequency) :
		word(s_word),
		nextWord(s_nextWord),
		frequency(s_frequency)
	{}

	WordIndex word;
	WordIndex nextWord;
	std::size_t frequency;

}; //end struct NextWord


inline bool operator< (const NextWord &c, std::pair<WordIndex,WordIndex> other)
{
	if(c.word == other.first)
	{
		return c.nextWord < other.second;
	}
	
	return c.word < other.first;
}

inline bool operator< (const NextWord &c, const NextWord &other)
{
	if(c.word == other.word)
	{
		return c.nextWord < other.nextWord;
	}

	return c.word < other.word;
}