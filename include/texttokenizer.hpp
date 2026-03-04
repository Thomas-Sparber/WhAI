#pragma once

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <vector>

class TextTokenizer
{

public:

	static std::vector<std::string> tokenize(const std::string &input)
	{
		std::string cleanText = input;

		std::replace_if(cleanText.begin(), cleanText.end(), [](unsigned char c)
		{
			return std::ispunct(c);
		}, ' ');

		std::stringstream ss(cleanText);
		std::vector<std::string> tokens;
		std::string tempWord;

		while(ss>>tempWord)
		{
			tokens.push_back(tempWord);
		}

		return tokens;
	}

	static std::vector<std::string> tokenizeSentence(const std::string &input)
	{
		std::vector<std::string> sentences;
		std::string currentSentence;

		const std::string delimiters = ".!?";

		for(char c : input)
		{
			if (delimiters.find(c) != std::string::npos)
			{
				std::size_t first = currentSentence.find_first_not_of(" \t\n\r");
				if(first != std::string::npos)
				{
					sentences.push_back(currentSentence.substr(first));
				}
				currentSentence.clear();
			}
			else
			{
				currentSentence += c;
			}
		}

		if(!currentSentence.empty())
		{
			std::size_t first = currentSentence.find_first_not_of(" \t\n\r");
			if(first != std::string::npos)
			{
				sentences.push_back(currentSentence.substr(first));
			}
		}

		return sentences;
	}

};