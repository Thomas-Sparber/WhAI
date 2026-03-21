#pragma once

#include <sourceindex.hpp>

#include <string>
#include <vector>


class SourceContainer
{

public:
	SourceContainer() :
		sources(),
		sourceIndices()
	{
		sources.push_back("");
	}

	void clear()
	{
		sources.clear();
		sourceIndices.clear();

		sources.push_back("");
	}

	SourceIndex getEmptySourceIndex() const
	{
		return SourceIndex(0);
	}

	SourceIndex add(const std::string &source)
	{
		SourceIndex result(sources.size());
		sources.push_back(source);
		sourceIndices[source] = result;
		return result;
	}

	SourceIndex getIndex(const std::string &token)
	{
		SourceIndex result;

		auto it = sourceIndices.find(token);
		if(it == sourceIndices.end())
		{
			result = SourceIndex(sources.size());
			sourceIndices[token] = result;
			sources.push_back(token);
		}
		else
		{
			result = it->second;
		}

		return result;
	}

	SourceIndex getExistingIndex(const std::string &token) const
	{
		SourceIndex result;

		auto it = sourceIndices.find(token);
		if(it == sourceIndices.end())
		{
			result = getEmptySourceIndex();
		}
		else
		{
			result = it->second;
		}

		return result;
	}

	std::vector<SourceIndex> getIndices(const std::vector<std::string> &tokens)
	{
		std::vector<SourceIndex> indices;
		indices.reserve(tokens.size());

		for(const std::string &token : tokens)
		{
			auto it = sourceIndices.find(token);
			if(it == sourceIndices.end())
			{
				SourceIndex result(sources.size());
				indices.push_back(result);
				sourceIndices[token] = result;
				sources.push_back(token);
			}
			else
			{
				indices.push_back(it->second);
			}
		}

		return indices;
	}

	const std::string& operator[](SourceIndex index) const
	{
		if(index.id >= sources.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",sources.size());
		return sources[index.id];
	}

	std::string& operator[](SourceIndex index)
	{
		if(index.id >= sources.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",sources.size());
		return sources[index.id];
	}

	const std::vector<std::string>& getSources() const
	{
		return sources;
	}

private:
	std::vector<std::string> sources;
	std::map<std::string, SourceIndex> sourceIndices;

}; //end class SourceContainer