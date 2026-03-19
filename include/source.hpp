#pragma once

#include <sourceindex.hpp>

struct Source
{

public:
	Source() :
		source(),
		frequency()
	{}

	Source(SourceIndex s_source, std::size_t s_frequency) :
		source(s_source),
		frequency(s_frequency)
	{}

	SourceIndex source;
	std::size_t frequency;

}; //end struct Source


inline static bool operator< (const Source &s, SourceIndex other)
{
	return s.source < other;
}

inline static bool operator< (const Source &s, const Source &other)
{
	return s.source < other.source;
}