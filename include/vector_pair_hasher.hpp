#pragma once

#include <wordindex.hpp>

class vector_pair_hasher
{

public:
	std::size_t operator()(const std::pair<const std::vector<WordIndex>&,const std::vector<WordIndex>&> pair) const
	{
		std::size_t seed = pair.first.size() + pair.second.size();
		for(WordIndex x : pair.first)
		{
			x.id = ((x.id >> 16) ^ x.id) * 0x45d9f3b;
			x.id = ((x.id >> 16) ^ x.id) * 0x45d9f3b;
			x.id = (x.id >> 16) ^ x.id;
			seed ^= x.id + 0x9e3779b9 + (seed << 6) + (seed >> 2);
		}
		for(WordIndex x : pair.second)
		{
			x.id = ((x.id >> 16) ^ x.id) * 0x45d9f3b;
			x.id = ((x.id >> 16) ^ x.id) * 0x45d9f3b;
			x.id = (x.id >> 16) ^ x.id;
			seed ^= x.id + 0x9e3779b9 + (seed << 6) + (seed >> 2);
		}
		return seed;
	}

}; //end class vector_hasher