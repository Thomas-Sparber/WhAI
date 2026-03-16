#pragma once

#include <cstddef>
#include <memory>
#include <ostream>

struct ClusterIndex
{

	ClusterIndex() :
		id()
	{}

    explicit ClusterIndex(std::size_t val) :
		id(val)
	{}
	
    bool operator< (const ClusterIndex& other) const
	{
		return id < other.id;
	}

    bool operator== (const ClusterIndex& other) const
	{
		return id == other.id;
	}

    bool operator!= (const ClusterIndex& other) const
	{
		return !(*this == other);
	}

    std::size_t id;

}; //end struct ClusterIndex

inline static std::wostream& operator<< (std::wostream &out, const ClusterIndex &w)
{
	out<<w.id;
	return out;
}

namespace std
{

    template <>
    struct hash<ClusterIndex>
	{
        std::size_t operator()(const ClusterIndex& w) const
		{
            return std::hash<std::size_t>{}(w.id);
        }
    };

} //end namespace std