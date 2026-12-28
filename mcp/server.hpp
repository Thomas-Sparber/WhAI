#pragma once

// A minimal Model Context Protocol server for tools, over the stdio transport (one JSON-RPC message per line).
//
// Dual-era (see https://modelcontextprotocol.io/specification/2026-07-28/basic/versioning):
//   - modern clients (2026-07-28) send io.modelcontextprotocol/protocolVersion and clientCapabilities in the _meta
//     of every request; there is no handshake, server/discover lists the supported versions. Results carry
//     resultType "complete" and the server info in _meta.
//   - legacy clients (2025-11-25 and earlier) open with initialize; the server answers with the negotiated version.
// Supported methods: server/discover, initialize, ping, tools/list, tools/call; notifications are accepted and never
// answered. Batches are not supported. Nothing but MCP messages is written to the output stream.
//
// This layer knows nothing about WhAI: tools are registered with a JSON schema and a handler.
#include <json.hpp>

#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace mcp
{

// Thrown by a tool handler for invalid arguments; reported to the model as a tool execution error (isError)
struct ToolInputError : std::runtime_error
{
	explicit ToolInputError(const std::string &what) : std::runtime_error(what) {}
};

struct ToolResult
{
	Json structured{};      // structuredContent (null: none)
	std::string text{};     // text content; for structured results the serialized JSON
	bool isError = false;

	static ToolResult ok(const Json &value)
	{
		ToolResult r;
		r.structured = value;
		r.text = value.dump();
		return r;
	}

	static ToolResult error(const std::string &message)
	{
		ToolResult r;
		r.text = message;
		r.isError = true;
		return r;
	}
};

struct Tool
{
	std::string name{};
	std::string title{};
	std::string description{};
	Json inputSchema{};
	Json annotations{};     // e.g. readOnlyHint (null: none)
	std::function<ToolResult(const Json &arguments)> handler{};
};

// Reads and validates tool arguments; unknown keys and wrong types are ToolInputErrors
class Arguments
{

public:
	Arguments(const Json &args, const std::vector<std::string> &allowedKeys) :
		args(args)
	{
		if(!args.isObject())throw ToolInputError("arguments must be an object");
		for(const auto &kv : args.asObject())
		{
			bool known = false;
			for(const auto &k : allowedKeys)if(k == kv.first)known = true;
			if(!known)throw ToolInputError("unknown argument: " + kv.first);
		}
	}

	std::string string(const std::string &key, bool required, std::size_t minLength, std::size_t maxLength, const std::string &fallback = "") const
	{
		const Json *v = args.find(key);
		if(!v)
		{
			if(required)throw ToolInputError("missing argument: " + key);
			return fallback;
		}
		if(!v->isString())throw ToolInputError(key + " must be a string");
		const std::string &s = v->asString();
		if(s.size() < minLength || s.size() > maxLength)
			throw ToolInputError(key + " must have " + std::to_string(minLength) + " to " + std::to_string(maxLength) + " bytes");
		return s;
	}

	std::int64_t integer(const std::string &key, bool required, std::int64_t minimum, std::int64_t maximum, std::int64_t fallback = 0) const
	{
		const Json *v = args.find(key);
		if(!v)
		{
			if(required)throw ToolInputError("missing argument: " + key);
			return fallback;
		}
		std::int64_t i = 0;
		if(v->isInteger())i = v->asInteger();
		else if(v->isNumber() && std::floor(v->asNumber()) == v->asNumber() && std::abs(v->asNumber()) < 9e15)i = static_cast<std::int64_t>(v->asNumber());
		else throw ToolInputError(key + " must be an integer");
		if(i < minimum || i > maximum)throw ToolInputError(key + " must be between " + std::to_string(minimum) + " and " + std::to_string(maximum));
		return i;
	}

	const Json* raw(const std::string &key) const
	{
		return args.find(key);
	}

private:
	const Json &args;
}; //end class Arguments

class Server
{

public:
	Server(const std::string &name, const std::string &version, const std::string &instructions) :
		name(name),
		version(version),
		instructions(instructions),
		tools()
	{}

	static const std::vector<std::string>& modernVersions()
	{
		static const std::vector<std::string> v = {"2026-07-28"};
		return v;
	}

	// newest first; initialize negotiates to the requested version if listed, otherwise to the first
	static const std::vector<std::string>& legacyVersions()
	{
		static const std::vector<std::string> v = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
		return v;
	}

	void addTool(const Tool &tool)
	{
		tools.push_back(tool);
	}

	// Handles one message. Returns the response line (without newline), or an empty string if there is none.
	std::string handleLine(const std::string &line) const
	{
		if(line.size() > maxMessageBytes)return error(Json(), -32600, "message too large").dump();
		Json message;
		try { message = Json::parse(line); }
		catch(const std::exception &e) { return error(Json(), -32700, std::string("parse error: ") + e.what()).dump(); }
		if(message.isArray())return error(Json(), -32600, "batch requests are not supported").dump();
		if(!message.isObject())return error(Json(), -32600, "a message must be a JSON object").dump();

		const Json *method = message.find("method");
		const Json *id = message.find("id");
		if(!method)
		{
			// a response from the client (we never send requests): nothing to answer
			if(id && (message.contains("result") || message.contains("error")))return std::string();
			return error(validId(id) ? *id : Json(), -32600, "missing method").dump();
		}
		const Json *jsonrpc = message.find("jsonrpc");
		if(!jsonrpc || !jsonrpc->isString() || jsonrpc->asString() != "2.0" || !method->isString())
			return id ? error(validId(id) ? *id : Json(), -32600, "invalid JSON-RPC 2.0 request").dump() : std::string();
		if(!id)return std::string();   // notification (initialized, cancelled, ...): never answered
		if(!validId(id))return error(Json(), -32600, "id must be a string or an integer").dump();
		return handleRequest(*id, method->asString(), message.find("params")).dump();
	}

	// Serves until the input stream ends (the client closes stdin)
	void run(std::istream &in, std::ostream &out) const
	{
		std::string line;
		while(std::getline(in, line))
		{
			if(!line.empty() && line.back() == '\r')line.pop_back();
			if(line.find_first_not_of(" \t") == std::string::npos)continue;
			const std::string response = handleLine(line);
			if(!response.empty())out<<response<<'\n'<<std::flush;
		}
	}

private:
	static constexpr std::size_t maxMessageBytes = 1 << 20;

	static bool validId(const Json *id)
	{
		return id && (id->isString() || id->isInteger());
	}

	static Json error(const Json &id, int code, const std::string &message, const Json &data = Json())
	{
		Json e = Json::makeObject();
		e.set("code", code).set("message", message);
		if(!data.isNull())e.set("data", data);
		Json r = Json::makeObject();
		r.set("jsonrpc", "2.0").set("id", id).set("error", e);
		return r;
	}

	Json serverInfo() const
	{
		Json i = Json::makeObject();
		i.set("name", name).set("version", version);
		return i;
	}

	Json capabilities() const
	{
		Json toolsCapability = Json::makeObject();
		toolsCapability.set("listChanged", false);
		Json c = Json::makeObject();
		c.set("tools", toolsCapability);
		return c;
	}

	static Json versionList(const std::vector<std::string> &versions)
	{
		Json a = Json::makeArray();
		for(const auto &v : versions)a.push(v);
		return a;
	}

	Json handleRequest(const Json &id, const std::string &method, const Json *params) const
	{
		static const Json empty = Json::makeObject();
		if(params && !params->isObject())return error(id, -32602, "params must be an object");
		const Json &p = params ? *params : empty;
		const Json *meta = p.find("_meta");
		if(meta && !meta->isObject())return error(id, -32602, "_meta must be an object");
		const Json *requested = meta ? meta->find("io.modelcontextprotocol/protocolVersion") : nullptr;

		if(method == "initialize")
		{
			// legacy handshake
			const Json *v = p.find("protocolVersion");
			std::string negotiated = legacyVersions().front();
			if(v && v->isString())for(const auto &known : legacyVersions())if(known == v->asString())negotiated = known;
			Json r = Json::makeObject();
			r.set("protocolVersion", negotiated).set("capabilities", capabilities()).set("serverInfo", serverInfo());
			if(!instructions.empty())r.set("instructions", instructions);
			return result(id, r, false);
		}

		const bool modern = requested != nullptr;
		if(modern)
		{
			if(!requested->isString())return error(id, -32602, "io.modelcontextprotocol/protocolVersion must be a string");
			bool supported = false;
			for(const auto &v : modernVersions())if(v == requested->asString())supported = true;
			if(!supported)
			{
				Json data = Json::makeObject();
				data.set("supported", versionList(modernVersions())).set("requested", *requested);
				return error(id, -32022, "Unsupported protocol version", data);
			}
			const Json *caps = meta->find("io.modelcontextprotocol/clientCapabilities");
			if(!caps || !caps->isObject())return error(id, -32602, "missing io.modelcontextprotocol/clientCapabilities in _meta");
		}

		if(method == "server/discover")
		{
			if(!modern)return error(id, -32602, "missing io.modelcontextprotocol/protocolVersion in _meta");
			Json r = Json::makeObject();
			r.set("supportedVersions", versionList(modernVersions())).set("capabilities", capabilities());
			if(!instructions.empty())r.set("instructions", instructions);
			return result(id, r, true);
		}
		if(method == "ping")return result(id, Json::makeObject(), modern);
		if(method == "tools/list")
		{
			Json list = Json::makeArray();
			for(const Tool &t : tools)
			{
				Json d = Json::makeObject();
				d.set("name", t.name);
				if(!t.title.empty())d.set("title", t.title);
				d.set("description", t.description).set("inputSchema", t.inputSchema);
				if(!t.annotations.isNull())d.set("annotations", t.annotations);
				list.push(d);
			}
			Json r = Json::makeObject();
			r.set("tools", list);
			return result(id, r, modern);
		}
		if(method == "tools/call")
		{
			const Json *toolName = p.find("name");
			if(!toolName || !toolName->isString())return error(id, -32602, "tools/call needs a tool name");
			const Json *arguments = p.find("arguments");
			if(arguments && !arguments->isObject())return error(id, -32602, "arguments must be an object");
			const Tool *tool = nullptr;
			for(const Tool &t : tools)if(t.name == toolName->asString())tool = &t;
			if(!tool)return error(id, -32602, "Unknown tool: " + toolName->asString());
			ToolResult tr;
			try { tr = tool->handler(arguments ? *arguments : empty); }
			catch(const ToolInputError &e) { tr = ToolResult::error(std::string("invalid arguments: ") + e.what()); }
			catch(const std::exception &e) { tr = ToolResult::error(std::string("tool failed: ") + e.what()); }
			Json text = Json::makeObject();
			text.set("type", "text").set("text", tr.text);
			Json r = Json::makeObject();
			r.set("content", Json::makeArray().push(text));
			if(!tr.structured.isNull())r.set("structuredContent", tr.structured);
			r.set("isError", tr.isError);
			return result(id, r, modern);
		}
		return error(id, -32601, "Method not found: " + method);
	}

	Json result(const Json &id, Json r, bool modern) const
	{
		if(modern)
		{
			Json ordered = Json::makeObject();
			ordered.set("resultType", "complete");
			for(const auto &kv : r.asObject())ordered.set(kv.first, kv.second);
			Json m = Json::makeObject();
			m.set("io.modelcontextprotocol/serverInfo", serverInfo());
			ordered.set("_meta", m);
			r = ordered;
		}
		Json out = Json::makeObject();
		out.set("jsonrpc", "2.0").set("id", id).set("result", r);
		return out;
	}

	std::string name;
	std::string version;
	std::string instructions;
	std::vector<Tool> tools;
}; //end class Server

} //end namespace mcp
