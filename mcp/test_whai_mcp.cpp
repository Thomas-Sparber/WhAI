// Hypotheses for the WhAI tools of the MCP server (mcp/whai_tools.hpp) and the whai_mcp binary:
//  1. tools/list offers search, get_passage, list_sources, brain_info, all read-only, with closed input schemas
//  2. search returns passages with file, paragraph, original text and SHA-256, the gate decision and the note;
//     get_passage returns the same text and hash for the same paragraph
//  3. invalid arguments are tool execution errors: empty / too long query, out-of-range numbers, unknown keys,
//     paths in file names, cluster routing when it is not enabled, routes without gate=fixed
//  4. the whai_mcp binary answers a modern and a legacy client on stdout with nothing but JSON-RPC lines
//     (WhAI's own log output goes to stderr)
#include <whai_tools.hpp>

#include <cstdio>
#include <fstream>
#include <iostream>
#include <unistd.h>

#define CHECK(cond) do { if(!(cond)) { std::cerr<<"Check failed: " #cond " (line "<<__LINE__<<")"<<std::endl; return 1; } } while(0)

using mcp::Json;

static const std::string META = R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}})";

static Json callTool(const mcp::Server &s, const std::string &name, const std::string &arguments)
{
	const std::string line = R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":")" + name + R"(","arguments":)" + arguments + "," + META + "}}";
	const Json response = Json::parse(s.handleLine(line));
	return response.find("result") ? *response.find("result") : Json();
}

static bool isError(const Json &r)
{
	return r.find("isError") && r.find("isError")->asBool();
}

int main()
{
	Logger::setLogLevel(Logger::Error);
	char tmpl[] = "/tmp/whai_test_mcp_XXXXXX";
	const std::string dir = mkdtemp(tmpl);
	const std::vector<std::pair<std::string, std::string>> corpus = {
		{"heart.txt", "The heart pumps blood through the arteries and veins of the body, and the cardiac muscle contracts in a steady rhythm.\n"
			"A heart attack happens when an artery that supplies the cardiac muscle with oxygen is blocked by a clot, and chest pain follows.\n"},
		{"coffee.txt", "Coffee beans are roasted before brewing, and the roasting temperature changes the bitterness and the aroma of the cup.\n"
			"Espresso is brewed by forcing hot water through finely ground coffee beans under high pressure, which creates a thick crema.\n"}};
	auto brain = std::make_unique<Brain>(5);
	for(const auto &[file, text] : corpus)
	{
		std::ofstream out(dir + "/" + file);
		out<<text;
		out.close();
		std::size_t start = 0;
		while(start < text.size()){ const std::size_t end = text.find('\n', start); brain->train(text.substr(start, end - start), dir + "/" + file); start = end + 1; }
	}
	const std::string brainfile = dir + "/brainfile";
	{
		std::ofstream out(brainfile, std::ios::binary);
		brain->save(out);
	}
	brain.reset();
	{
		std::ofstream out(dir + "/sources.tsv");
		out<<"file\turl\ttitle\nheart.txt\thttps://example.org/heart\tHeart\ncoffee.txt\thttps://example.org/coffee\tCoffee\n";
	}

	std::string error;
	auto service = SearchService::fromBrainfile(brainfile, false, error);
	CHECK(service && service->loadSources(dir + "/sources.tsv", error));
	mcp::Server server("whai", "test", "");
	mcp::WhaiToolConfig config;
	config.gate = AdaptiveGate{0.5, 0.95, 20};
	mcp::registerWhaiTools(server, *service, config);

	// 1
	Json list = Json::parse(server.handleLine(R"({"jsonrpc":"2.0","id":1,"method":"tools/list","params":{)" + META + "}}"));
	const auto &tools = list.find("result")->find("tools")->asArray();
	CHECK(tools.size() == 4);
	CHECK(tools[0].find("name")->asString() == "search" && tools[1].find("name")->asString() == "get_passage");
	CHECK(tools[2].find("name")->asString() == "list_sources" && tools[3].find("name")->asString() == "brain_info");
	for(const auto &t : tools)
	{
		CHECK(t.find("annotations")->find("readOnlyHint")->asBool());
		CHECK(!t.find("inputSchema")->find("additionalProperties")->asBool());
	}

	// 2
	Json def = callTool(server, "search", R"({"query":"espresso crema pressure"})");
	CHECK(!isError(def) && !def.find("structuredContent")->find("gate")->find("gated")->asBool());   // default: no gate
	Json r = callTool(server, "search", R"({"query":"espresso crema pressure","passages":3,"gate":"adaptive"})");
	CHECK(!isError(r));
	const Json &s = *r.find("structuredContent");
	CHECK(s.find("gate")->find("gated")->asBool() && s.find("gate")->find("routes")->asInteger() == 1);
	CHECK(s.find("sources")->asArray()[0].find("file")->asString() == "coffee.txt");
	CHECK(s.find("sources")->asArray()[0].find("url")->asString() == "https://example.org/coffee");
	const Json &p = s.find("passages")->asArray()[0];
	CHECK(p.find("file")->asString() == "coffee.txt" && p.find("paragraph")->asInteger() == 2);
	CHECK(p.find("verified")->asBool());
	CHECK(p.find("text")->asString() == corpus[1].second.substr(corpus[1].second.find('\n') + 1, corpus[1].second.size() - corpus[1].second.find('\n') - 2));
	CHECK(p.find("sha256")->asString() == sha256Hex(p.find("text")->asString()));
	CHECK(s.find("note")->asString().find("negation") != std::string::npos);
	Json g = callTool(server, "get_passage", R"({"file":"coffee.txt","paragraph":2,"context":1})");
	CHECK(!isError(g));
	const auto &ps = g.find("structuredContent")->find("passages")->asArray();
	CHECK(ps.size() == 2 && ps[1].find("sha256")->asString() == p.find("sha256")->asString());
	Json all = callTool(server, "search", R"({"query":"heart","gate":"none"})");
	CHECK(!isError(all) && !all.find("structuredContent")->find("gate")->find("gated")->asBool());
	CHECK(all.find("structuredContent")->find("candidate_paragraphs")->asInteger() == 4);
	Json fixed = callTool(server, "search", R"({"query":"heart","gate":"fixed","routes":1})");
	CHECK(!isError(fixed) && fixed.find("structuredContent")->find("gate")->find("routes")->asInteger() == 1);
	Json ls = callTool(server, "list_sources", R"({"limit":1})");
	CHECK(ls.find("structuredContent")->find("total")->asInteger() == 2 && ls.find("structuredContent")->find("sources")->size() == 1);
	Json info = callTool(server, "brain_info", "{}");
	CHECK(info.find("structuredContent")->find("paragraphs")->asInteger() == 4);

	// 3
	CHECK(isError(callTool(server, "search", R"({"query":""})")));
	CHECK(isError(callTool(server, "search", R"({"query":")" + std::string(2001, 'a') + R"("})")));
	CHECK(isError(callTool(server, "search", R"({"query":"x","passages":0})")));
	CHECK(isError(callTool(server, "search", R"({"query":"x","passages":51})")));
	CHECK(isError(callTool(server, "search", R"({"query":"x","limit":5})")));
	CHECK(isError(callTool(server, "search", R"({"query":"x","routing":"clusters"})")));
	CHECK(isError(callTool(server, "search", R"({"query":"x","routes":2})")));
	CHECK(isError(callTool(server, "search", R"({"query":"x","gate":"maybe"})")));
	CHECK(isError(callTool(server, "search", R"({"query":7})")));
	CHECK(isError(callTool(server, "get_passage", R"({"file":"../coffee.txt","paragraph":1})")));
	CHECK(isError(callTool(server, "get_passage", R"({"file":"coffee.txt","paragraph":3})")));
	CHECK(isError(callTool(server, "get_passage", R"({"file":"coffee.txt","paragraph":1,"context":4})")));
	CHECK(isError(callTool(server, "brain_info", R"({"x":1})")));

	// 4
	{
		std::ofstream in(dir + "/in.jsonl");
		in<<R"({"jsonrpc":"2.0","id":"probe","method":"server/discover","params":{)"<<META<<"}}\n";
		in<<R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"search","arguments":{"query":"cardiac clot"},)"<<META<<"}}\n";
		in<<R"({"jsonrpc":"2.0","id":3,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"t","version":"1"}}})"<<"\n";
		in<<R"({"jsonrpc":"2.0","method":"notifications/initialized"})"<<"\n";
		in<<R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"get_passage","arguments":{"file":"heart.txt","paragraph":2}}})"<<"\n";
	}
	const std::string cmd = "./whai_mcp '" + brainfile + "' --sources '" + dir + "/sources.tsv' < '" + dir + "/in.jsonl' 2> '" + dir + "/err.txt'";
	FILE *pipe = popen(cmd.c_str(), "r");
	CHECK(pipe != nullptr);
	std::vector<Json> responses;
	char buffer[1 << 16];
	std::string pending;
	while(fgets(buffer, sizeof(buffer), pipe))
	{
		pending += buffer;
		if(pending.back() != '\n')continue;
		pending.pop_back();
		responses.push_back(Json::parse(pending));   // throws (test fails) if stdout carries anything but JSON
		pending.clear();
	}
	CHECK(pclose(pipe) == 0);
	CHECK(pending.empty());
	CHECK(responses.size() == 4);
	CHECK(responses[0].find("id")->asString() == "probe" && responses[0].find("result")->find("supportedVersions") != nullptr);
	CHECK(responses[1].find("result")->find("resultType")->asString() == "complete");
	CHECK(responses[1].find("result")->find("structuredContent")->find("passages")->asArray()[0].find("file")->asString() == "heart.txt");
	CHECK(responses[2].find("result")->find("protocolVersion")->asString() == "2025-06-18");
	CHECK(!responses[3].find("result")->contains("resultType"));
	CHECK(responses[3].find("result")->find("structuredContent")->find("passages")->asArray()[0].find("verified")->asBool());

	for(const char *f : {"heart.txt", "coffee.txt", "brainfile", "sources.tsv", "in.jsonl", "err.txt"})std::remove((dir + "/" + f).c_str());
	rmdir(dir.c_str());
	std::cout<<"Passed"<<std::endl;
	return 0;
}
