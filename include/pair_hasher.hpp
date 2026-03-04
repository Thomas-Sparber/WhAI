#pragma once

class pair_hasher
{

public:
	std::size_t operator()(const std::pair<std::size_t,std::size_t> &pair) const
	{
		std::size_t seed = 2;

		std::size_t x = pair.first;
		x = ((x >> 16) ^ x) * 0x45d9f3b;
		x = ((x >> 16) ^ x) * 0x45d9f3b;
		x = (x >> 16) ^ x;
		seed ^= x + 0x9e3779b9 + (seed << 6) + (seed >> 2);

		x = pair.second;
		x = ((x >> 16) ^ x) * 0x45d9f3b;
		x = ((x >> 16) ^ x) * 0x45d9f3b;
		x = (x >> 16) ^ x;
		seed ^= x + 0x9e3779b9 + (seed << 6) + (seed >> 2);

		return seed;
	}

}; //end class pair_hasher