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
		sources.push_back(L"");
	}

	void clear()
	{
		sources.clear();
		sourceIndices.clear();

		sources.push_back(L"");
	}

	SourceIndex getEmptySourceIndex() const
	{
		return SourceIndex(0);
	}

	SourceIndex add(const std::wstring &source)
	{
		SourceIndex result(sources.size());
		sources.push_back(source);
		sourceIndices[source] = result;
		return result;
	}

	SourceIndex getIndex(const std::wstring &token)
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

	SourceIndex getExistingIndex(const std::wstring &token) const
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

	std::vector<SourceIndex> getIndices(const std::vector<std::wstring> &tokens)
	{
		std::vector<SourceIndex> indices;
		indices.reserve(tokens.size());

		for(const std::wstring &token : tokens)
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

	const std::wstring& operator[](SourceIndex index) const
	{
		if(index.id >= sources.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",sources.size());
		return sources[index.id];
	}

	std::wstring& operator[](SourceIndex index)
	{
		if(index.id >= sources.size())Logger::WRITE_TO_LOG(Logger::Error, "Ouch. ",index.id," >= ",sources.size());
		return sources[index.id];
	}

	const std::vector<std::wstring>& getSources() const
	{
		return sources;
	}

private:
	std::vector<std::wstring> sources;
	std::map<std::wstring, SourceIndex> sourceIndices;

}; //end class SourceContainer