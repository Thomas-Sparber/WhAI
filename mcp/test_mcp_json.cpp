// Hypotheses for mcp/json.hpp:
//  1. parse -> dump round-trips values; object key order is kept; integers stay integers (request ids)
//  2. escapes: \uXXXX with surrogate pairs decode to UTF-8; control characters are escaped, so dump() has no newline
//  3. invalid input is rejected: trailing data, bad escapes, unpaired surrogates, raw control characters, invalid
//     UTF-8, duplicate keys, too deep nesting, bad numbers
//  4. invalid UTF-8 in a C++ string is written as \ufffd (the output is always valid UTF-8)
#include <json.hpp>

#include <iostream>

#define CHECK(cond) do { if(!(cond)) { std::cerr<<"Check failed: " #cond " (line "<<__LINE__<<")"<<std::endl; return 1; } } while(0)

using mcp::Json;

static bool rejects(const std::string &s)
{
	try { Json::parse(s); } catch(const std::runtime_error&) { return true; }
	return false;
}

int main()
{
	// 1
	const std::string doc = R"({"jsonrpc":"2.0","id":42,"b":[1,2.5,-3e2,true,false,null],"a":{"z":"x","y":{}}})";
	Json j = Json::parse(doc);
	CHECK(j.dump() == R"({"jsonrpc":"2.0","id":42,"b":[1,2.5,-300.0,true,false,null],"a":{"z":"x","y":{}}})");
	CHECK(j.find("id")->isInteger() && j.find("id")->asInteger() == 42);
	CHECK(j.asObject()[2].first == "b" && j.asObject()[3].first == "a");
	CHECK(Json::parse("9007199254740993").asInteger() == 9007199254740993LL);
	CHECK(Json::parse("  [ ]  ").isArray() && Json::parse("{}").size() == 0);
	CHECK(Json::parse(j.dump()) == j);
	Json o = Json::makeObject();
	o.set("k", 1).set("l", "v").set("k", 2);
	CHECK(o.dump() == R"({"k":2,"l":"v"})");

	// 2
	CHECK(Json::parse(R"("\u00e9\ud83d\ude00\n\t\"\\\/")").asString() == "\xc3\xa9\xf0\x9f\x98\x80\n\t\"\\/");
	const std::string out = Json(std::string("line1\nline2\r\x01")).dump();
	CHECK(out == R"("line1\nline2\r\u0001")");
	CHECK(out.find('\n') == std::string::npos);
	CHECK(Json::parse("\"\xc3\xa9\"").asString() == "\xc3\xa9");

	// 3
	CHECK(rejects("{} x"));
	CHECK(rejects(R"("\x")"));
	CHECK(rejects(R"("\ud83d")"));
	CHECK(rejects(R"("\ude00")"));
	CHECK(rejects("\"a\nb\""));
	CHECK(rejects("\"\xff\""));
	CHECK(rejects("\"\xc0\xaf\""));        // overlong
	CHECK(rejects(R"({"a":1,"a":2})"));
	CHECK(rejects(std::string(100, '[') + std::string(100, ']')));
	CHECK(!rejects(std::string(10, '[') + std::string(10, ']')));
	CHECK(rejects("01") && rejects("1.") && rejects("-") && rejects(".5") && rejects("1e"));
	CHECK(rejects("[1,]") && rejects("{\"a\"}") && rejects("tru") && rejects(""));

	// 4
	CHECK(Json(std::string("caf\xe9")).dump() == R"("caf\ufffd")");

	std::cout<<"Passed"<<std::endl;
	return 0;
}
