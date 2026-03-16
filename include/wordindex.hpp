#pragma once

struct WordIndex
{

	WordIndex() :
		id()
	{}

    explicit WordIndex(std::size_t val) :
		id(val)
	{}

    bool operator< (const WordIndex& other) const
	{
		return id < other.id;
	}

    bool operator== (const WordIndex& other) const
	{
		return id == other.id;
	}

    bool operator!= (const WordIndex& other) const
	{
		return !(*this == other);
	}

    std::size_t id;

}; //end struct WordIndex

inline static std::wostream& operator<< (std::wostream &out, const WordIndex &w)
{
	out<<w.id;
	return out;
}

namespace std
{

    template <>
    struct hash<WordIndex>
	{
        std::size_t operator()(const WordIndex& w) const
		{
            return std::hash<std::size_t>{}(w.id);
        }
    };

} //end namespace std