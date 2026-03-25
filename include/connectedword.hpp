#pragma once

#include <wordindex.hpp>

struct ConnectedWord
{

public:
	ConnectedWord() :
		word(),
		frequency(),
		percentage()
	{}

	ConnectedWord(WordIndex s_word, std::size_t s_frequency, float f_percentage) :
		word(s_word),
		frequency(s_frequency),
		percentage(f_percentage)
	{}

	WordIndex word;
	std::size_t frequency;
	float percentage;

}; //end struct ConnectedWord


inline bool operator< (const ConnectedWord &c, WordIndex other)
{
	return c.word < other;
}

inline bool operator< (const ConnectedWord &c, const ConnectedWord &other)
{
	return c.word < other.word;
}