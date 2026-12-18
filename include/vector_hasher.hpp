#pragma once

class vector_hasher
{

public:
	std::size_t operator()(const std::vector<WordIndex> &vec) const
	{
		std::size_t seed = vec.size();
		for(auto x : vec)
		{
			x.id = ((x.id >> 16) ^ x.id) * 0x45d9f3b;
			x.id = ((x.id >> 16) ^ x.id) * 0x45d9f3b;
			x.id = (x.id >> 16) ^ x.id;
			seed ^= x.id + 0x9e3779b9 + (seed << 6) + (seed >> 2);
		}
		return seed;
	}

}; //end class vector_hasher