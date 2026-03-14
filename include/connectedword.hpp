#pragma once

#include <wordindex.hpp>

struct ConnectedWord
{

public:
	ConnectedWord() :
		word(),
		nextWord(),
		frequency(),
		percentage()
	{}

	ConnectedWord(WordIndex s_word, WordIndex s_nextWord, std::size_t s_frequency, float f_percentage) :
		word(s_word),
		nextWord(s_nextWord),
		frequency(s_frequency),
		percentage(f_percentage)
	{}

	WordIndex word;
	WordIndex nextWord;
	std::size_t frequency;
	float percentage;

}; //end struct ConnectedWord


inline static bool operator< (const ConnectedWord &c, std::pair<WordIndex,WordIndex> other)
{
	if(c.word == other.first)
	{
		return c.nextWord < other.second;
	}
	
	return c.word < other.first;
}

inline static bool operator< (const ConnectedWord &c, const ConnectedWord &other)
{
	if(c.word == other.word)
	{
		return c.nextWord < other.nextWord;
	}

	return c.word < other.word;
}