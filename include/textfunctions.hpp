#pragma once

#include <algorithm>
#include <cctype>
#include <codecvt>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

inline std::vector<std::string> tokenizeText(const std::string &input)
{
	std::vector<std::string> tokens;

	std::string pattern = 
		"#[[:alnum:]_]+"                             // 1. Hashtags
		"|@[[:alnum:]_]+"                            // 2. Mentions (@user)
		"|[[:digit:]]+(?:[.,][[:digit:]]+)+"         // 3. Numbers with comma/dot (1.234,56)
		"|[[:digit:]]+"                              // 4. Simple numbers
		"|[[:alpha:]]+(?:[-_'.][[:alpha:]]+)*"       // 5. connected words (don't, best-practice, z.B.)
		"|[[:punct:]]";                              // 6. Other punctuation

	std::regex re(pattern);

	auto words_begin = std::sregex_iterator(input.begin(), input.end(), re);
	auto words_end = std::sregex_iterator();

	for(std::sregex_iterator i = words_begin; i != words_end; ++i)
	{
		tokens.push_back(i->str());
	}

	return tokens;
}