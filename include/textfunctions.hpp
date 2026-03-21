#pragma once

#include <algorithm>
#include <cctype>
#include <codecvt>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

inline std::vector<std::wstring> tokenizeText(const std::wstring &input)
{
	std::vector<std::wstring> tokens;

	std::wstring pattern = 
		L"#[[:alnum:]_]+"                             // 1. Hashtags
		L"|@[[:alnum:]_]+"                            // 2. Mentions (@user)
		L"|[[:digit:]]+(?:[.,][[:digit:]]+)+"         // 3. Numbers with comma/dot (1.234,56)
		L"|[[:digit:]]+"                              // 4. Simple numbers
		L"|[[:alpha:]]+(?:[-_'.][[:alpha:]]+)*"       // 5. connected words (don't, best-practice, z.B.)
		L"|[[:punct:]]";                              // 6. Other punctuation

	std::wregex re(pattern);

	auto words_begin = std::wsregex_iterator(input.begin(), input.end(), re);
	auto words_end = std::wsregex_iterator();

	for(std::wsregex_iterator i = words_begin; i != words_end; ++i)
	{
		tokens.push_back(i->str());
	}

	return tokens;
}

inline std::wstring to_wstring(const std::string &str)
{
	std::wstring result;

	try{

#if defined(_MSC_VER)
	#pragma warning(push)
	#pragma warning(disable: 4996)
#elif defined(__GNUC__) || defined(__clang__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

		std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
		result = converter.from_bytes(str);

#if defined(_MSC_VER)
	#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
	#pragma GCC diagnostic pop
#endif

	}
	catch (const std::range_error& e) 
    {
        Logger::WRITE_TO_LOG(Logger::Warning, L"UTF-8 Conversion failed, using fallback.");
        std::wstring result;
        for (unsigned char c : str) result += (wchar_t)c;
    }

	return result;
}

inline bool readUTF8File(const std::string &filename, std::wstring &out)
{
	std::wifstream in(filename);
	if(in)
	{

#if defined(_MSC_VER)
	#pragma warning(push)
	#pragma warning(disable: 4996)
#elif defined(__GNUC__) || defined(__clang__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

		in.imbue(std::locale(in.getloc(), new std::codecvt_utf8<wchar_t>));

#if defined(_MSC_VER)
	#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
	#pragma GCC diagnostic pop
#endif

		std::wstringstream wss;
		wss<<in.rdbuf();
		out = wss.str();

		return true;
	}

	return false;
}