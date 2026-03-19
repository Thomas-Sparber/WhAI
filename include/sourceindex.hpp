#pragma once

struct SourceIndex
{

	SourceIndex() :
		id()
	{}

    explicit SourceIndex(std::size_t val) :
		id(val)
	{}

    bool operator< (const SourceIndex& other) const
	{
		return id < other.id;
	}

    bool operator== (const SourceIndex& other) const
	{
		return id == other.id;
	}

    bool operator!= (const SourceIndex& other) const
	{
		return !(*this == other);
	}

    std::size_t id;

}; //end struct SourceIndex

inline static std::wostream& operator<< (std::wostream &out, const SourceIndex &w)
{
	out<<w.id;
	return out;
}

namespace std
{

    template <>
    struct hash<SourceIndex>
	{
        std::size_t operator()(const SourceIndex& w) const
		{
            return std::hash<std::size_t>{}(w.id);
        }
    };

} //end namespace std