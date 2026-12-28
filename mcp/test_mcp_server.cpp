// Hypotheses for the MCP protocol layer (mcp/server.hpp), with a dummy tool and without WhAI:
//  1. legacy: initialize negotiates the requested version (or the newest legacy one) and reports the tools capability
//  2. modern: server/discover lists 2026-07-28; results carry resultType "complete" and the server info in _meta;
//     an unsupported version gives -32022 with the supported list; missing clientCapabilities gives -32602
//  3. tools/list returns the tools in registration order with their schema; tools/call returns text + structured
//     content; argument errors and exceptions are tool execution errors (isError), an unknown tool is -32602
//  4. JSON-RPC: notifications are never answered, ids round-trip (string and integer), parse error -32700, batch and
//     wrong shapes -32600, unknown method -32601; no response line contains a newline
//  5. run() answers line by line and stops at end of input
#include <server.hpp>

#include <iostream>
#include <sstream>

#define CHECK(cond) do { if(!(cond)) { std::cerr<<"Check failed: " #cond " (line "<<__LINE__<<")"<<std::endl; return 1; } } while(0)

using mcp::Json;

static Json call(const mcp::Server &s, const std::string &line)
{
	const std::string r = s.handleLine(line);
	if(r.find('\n') != std::string::npos)throw std::runtime_error("newline in response");
	return r.empty() ? Json() : Json::parse(r);
}

static const std::string META = R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}})";

int main()
{
	mcp::Server server("test-server", "1.2.3", "Use echo.");
	mcp::Tool echo;
	echo.name = "echo";
	echo.title = "Echo";
	echo.description = "Returns its text";
	echo.inputSchema = Json::parse(R"({"type":"object","properties":{"text":{"type":"string"},"n":{"type":"integer"}},"required":["text"],"additionalProperties":false})");
	echo.annotations = Json::parse(R"({"readOnlyHint":true})");
	echo.handler = [](const Json &args)
	{
		mcp::Arguments a(args, {"text", "n"});
		const std::string text = a.string("text", true, 1, 10);
		const auto n = a.integer("n", false, 1, 3, 1);
		Json r = Json::makeObject();
		std::string t;
		for(int i = 0; i < n; ++i)t += text;
		r.set("echo", t);
		return mcp::ToolResult::ok(r);
	};
	server.addTool(echo);
	mcp::Tool boom;
	boom.name = "boom";
	boom.description = "Throws";
	boom.inputSchema = Json::parse(R"({"type":"object","additionalProperties":false})");
	boom.handler = [](const Json &) -> mcp::ToolResult { throw std::runtime_error("internal"); };
	server.addTool(boom);

	// 1
	Json r = call(server, R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"c","version":"1"}}})");
	CHECK(r.find("id")->asInteger() == 1);
	CHECK(r.find("result")->find("protocolVersion")->asString() == "2025-06-18");
	CHECK(r.find("result")->find("capabilities")->find("tools") != nullptr);
	CHECK(r.find("result")->find("serverInfo")->find("name")->asString() == "test-server");
	CHECK(r.find("result")->find("instructions")->asString() == "Use echo.");
	CHECK(!r.find("result")->contains("resultType"));
	r = call(server, R"({"jsonrpc":"2.0","id":2,"method":"initialize","params":{"protocolVersion":"1999-01-01"}})");
	CHECK(r.find("result")->find("protocolVersion")->asString() == "2025-11-25");

	// 2
	r = call(server, R"({"jsonrpc":"2.0","id":"d","method":"server/discover","params":{)" + META + "}}");
	CHECK(r.find("id")->asString() == "d");
	CHECK(r.find("result")->find("resultType")->asString() == "complete");
	CHECK(r.find("result")->find("supportedVersions")->asArray()[0].asString() == "2026-07-28");
	CHECK(r.find("result")->find("_meta")->find("io.modelcontextprotocol/serverInfo")->find("version")->asString() == "1.2.3");
	r = call(server, R"({"jsonrpc":"2.0","id":3,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2099-01-01","io.modelcontextprotocol/clientCapabilities":{}}}})");
	CHECK(r.find("error")->find("code")->asInteger() == -32022);
	CHECK(r.find("error")->find("data")->find("supported")->asArray()[0].asString() == "2026-07-28");
	CHECK(r.find("error")->find("data")->find("requested")->asString() == "2099-01-01");
	r = call(server, R"({"jsonrpc":"2.0","id":4,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28"}}})");
	CHECK(r.find("error")->find("code")->asInteger() == -32602);
	r = call(server, R"({"jsonrpc":"2.0","id":5,"method":"server/discover"})");
	CHECK(r.find("error")->find("code")->asInteger() == -32602);

	// 3
	r = call(server, R"({"jsonrpc":"2.0","id":6,"method":"tools/list","params":{)" + META + "}}");
	const auto &tools = r.find("result")->find("tools")->asArray();
	CHECK(tools.size() == 2 && tools[0].find("name")->asString() == "echo" && tools[1].find("name")->asString() == "boom");
	CHECK(tools[0].find("inputSchema")->find("required")->asArray()[0].asString() == "text");
	CHECK(tools[0].find("annotations")->find("readOnlyHint")->asBool());
	CHECK(r.find("result")->find("resultType")->asString() == "complete");
	r = call(server, R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"echo","arguments":{"text":"ab","n":2},)" + META + "}}");
	CHECK(!r.find("result")->find("isError")->asBool());
	CHECK(r.find("result")->find("structuredContent")->find("echo")->asString() == "abab");
	CHECK(r.find("result")->find("content")->asArray()[0].find("type")->asString() == "text");
	CHECK(Json::parse(r.find("result")->find("content")->asArray()[0].find("text")->asString()) == *r.find("result")->find("structuredContent"));
	r = call(server, R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"echo","arguments":{"text":"ab","n":9}}})");
	CHECK(r.find("result")->find("isError")->asBool());
	CHECK(r.find("result")->find("content")->asArray()[0].find("text")->asString().find("between 1 and 3") != std::string::npos);
	r = call(server, R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"echo","arguments":{"text":"ab","x":1}}})");
	CHECK(r.find("result")->find("isError")->asBool());
	r = call(server, R"({"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"echo","arguments":{}}})");
	CHECK(r.find("result")->find("content")->asArray()[0].find("text")->asString().find("missing argument: text") != std::string::npos);
	r = call(server, R"({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"boom"}})");
	CHECK(r.find("result")->find("isError")->asBool());
	CHECK(r.find("result")->find("content")->asArray()[0].find("text")->asString() == "tool failed: internal");
	r = call(server, R"({"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"nope"}})");
	CHECK(r.find("error")->find("code")->asInteger() == -32602);
	r = call(server, R"({"jsonrpc":"2.0","id":13,"method":"tools/call","params":{"name":"echo","arguments":[1]}})");
	CHECK(r.find("error")->find("code")->asInteger() == -32602);

	// 4
	CHECK(server.handleLine(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").empty());
	CHECK(server.handleLine(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":3}})").empty());
	CHECK(server.handleLine(R"({"jsonrpc":"2.0","id":5,"result":{}})").empty());
	r = call(server, "{not json");
	CHECK(r.find("error")->find("code")->asInteger() == -32700 && r.find("id")->isNull());
	r = call(server, R"([{"jsonrpc":"2.0","id":1,"method":"ping"}])");
	CHECK(r.find("error")->find("code")->asInteger() == -32600);
	r = call(server, R"({"jsonrpc":"1.0","id":1,"method":"ping"})");
	CHECK(r.find("error")->find("code")->asInteger() == -32600);
	r = call(server, R"({"jsonrpc":"2.0","id":{"x":1},"method":"ping"})");
	CHECK(r.find("error")->find("code")->asInteger() == -32600);
	r = call(server, R"({"jsonrpc":"2.0","id":14,"method":"resources/list"})");
	CHECK(r.find("error")->find("code")->asInteger() == -32601);
	r = call(server, R"({"jsonrpc":"2.0","id":15,"method":"ping","params":"x"})");
	CHECK(r.find("error")->find("code")->asInteger() == -32602);
	r = call(server, R"({"jsonrpc":"2.0","id":16,"method":"ping"})");
	CHECK(r.find("result")->isObject() && r.find("result")->size() == 0);
	r = call(server, R"({"jsonrpc":"2.0","id":17,"method":"tools/call","params":{"name":"echo","arguments":{"text":"a\nb"}}})");
	CHECK(r.find("result")->find("structuredContent")->find("echo")->asString() == "a\nb");

	// 5
	std::istringstream in(R"({"jsonrpc":"2.0","id":1,"method":"ping"})" "\r\n\n"
		R"({"jsonrpc":"2.0","method":"notifications/initialized"})" "\n"
		R"({"jsonrpc":"2.0","id":2,"method":"ping"})" "\n");
	std::ostringstream out;
	server.run(in, out);
	CHECK(out.str() == "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{}}\n");

	std::cout<<"Passed"<<std::endl;
	return 0;
}
