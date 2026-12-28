#pragma once

// The WhAI tools of the MCP server: the only file that connects the protocol layer (server.hpp, json.hpp) with WhAI
// (searchservice.hpp). It validates the arguments (trust boundary), calls the search service and converts the
// results to JSON. All tools are read-only.
#include <searchservice.hpp>
#include <server.hpp>

#include <string>

namespace mcp
{

struct WhaiToolConfig
{
	AdaptiveGate gate{};                // parameters of the adaptive gate
	std::string defaultGate = "none";   // gate of search when the client gives none (benchmark/gate/result.md)
	std::string brainfile{};            // file name, for brain_info
	std::string brainSha256{};
	std::string couplingReport{};       // output of tools_measure_coupling.py, if given
	std::string version{};
};

inline const char* whaiNote()
{
	return "Results are lexical matches with exact provenance. WhAI does not model negation or polarity: a passage that "
		"matches the query may confirm or contradict it. Read and cite the passages themselves.";
}

inline Json toJson(const SearchService::Passage &p, std::size_t rank)
{
	Json j = Json::makeObject();
	if(rank)j.set("rank", rank);
	j.set("file", p.file).set("paragraph", p.paragraph).set("text", p.text).set("verified", p.verified).set("sha256", p.sha256);
	if(rank)j.set("score", p.score);
	if(!p.url.empty())j.set("url", p.url);
	return j;
}

inline Json schema(const std::string &json)
{
	return Json::parse(json);
}

inline void registerWhaiTools(Server &server, const SearchService &service, const WhaiToolConfig &config)
{
	const Json readOnly = schema(R"({"readOnlyHint":true,"destructiveHint":false,"idempotentHint":true,"openWorldHint":false})");

	Tool search;
	search.name = "search";
	search.title = "Search with provenance";
	search.description = "Finds the passages (paragraphs of the source files) that best match a query. Sources are first "
		"routed by the query words, then BM25 ranks the paragraphs of the routed sources. Every passage comes with its "
		"source file, paragraph number, original text and SHA-256. The gate decides how many sources are searched: "
		"'none' searches all paragraphs, 'adaptive' narrows the search only when the routing votes agree (fewer "
		"candidates; in the pre-registered test as accurate as 'none' on Q&A and titles, not shown on everyday "
		"descriptions), 'fixed' uses the 'routes' best sources. Default: " + config.defaultGate + ". " + std::string(whaiNote());
	search.inputSchema = schema(std::string(R"({"type":"object","properties":{)")
		+ R"("query":{"type":"string","minLength":1,"maxLength":2000,"description":"Search text, a question or a description"},)"
		+ R"("passages":{"type":"integer","minimum":1,"maximum":50,"default":10,"description":"Number of passages"},)"
		+ R"("sources":{"type":"integer","minimum":1,"maximum":50,"default":10,"description":"Number of ranked sources to list"},)"
		+ R"("gate":{"type":"string","enum":["adaptive","none","fixed"],"default":")" + config.defaultGate + R"(","description":"none: all paragraphs; adaptive: narrow only when the routing votes agree; fixed: the 'routes' best sources"},)"
		+ R"("routes":{"type":"integer","minimum":1,"maximum":50,"default":3,"description":"Number of sources for gate=fixed"},)"
		+ R"("routing":{"type":"string","enum":[)" + (service.hasClusterRouting() ? R"("words","clusters")" : R"("words")") + R"(],"default":"words","description":"How sources are routed: by the raw query words or by WhAI clusters"})"
		+ R"(},"required":["query"],"additionalProperties":false})");
	search.annotations = readOnly;
	search.handler = [&service, config](const Json &args)
	{
		Arguments a(args, {"query", "passages", "sources", "gate", "routes", "routing"});
		SearchService::Options o;
		const std::string query = a.string("query", true, 1, 2000);
		o.passages = static_cast<std::size_t>(a.integer("passages", false, 1, 50, 10));
		o.sources = static_cast<std::size_t>(a.integer("sources", false, 1, 50, 10));
		const std::string gate = a.string("gate", false, 1, 16, config.defaultGate);
		if(gate == "adaptive"){ o.gate.mode = SearchService::GateSpec::Mode::Adaptive; o.gate.adaptive = config.gate; }
		else if(gate == "none")o.gate.mode = SearchService::GateSpec::Mode::None;
		else if(gate == "fixed")o.gate.mode = SearchService::GateSpec::Mode::Fixed;
		else throw ToolInputError("gate must be adaptive, none or fixed");
		if(a.raw("routes") && gate != "fixed")throw ToolInputError("routes is only used with gate=fixed");
		o.gate.routes = static_cast<std::size_t>(a.integer("routes", false, 1, 50, 3));
		const std::string routing = a.string("routing", false, 1, 16, "words");
		if(routing == "words")o.routing = SearchService::Routing::Words;
		else if(routing == "clusters" && service.hasClusterRouting())o.routing = SearchService::Routing::Clusters;
		else throw ToolInputError(service.hasClusterRouting() ? "routing must be words or clusters" : "routing must be words (cluster routing is not enabled on this server)");

		const SearchService::Result r = service.search(query, o);
		Json g = Json::makeObject();
		g.set("mode", gate).set("gated", r.gate.gated);
		if(r.gate.gated)g.set("routes", r.gate.routes);
		g.set("entropy_norm", r.gate.entropyNorm).set("top_share", r.gate.topShare).set("reason", r.gate.reason);
		Json sources = Json::makeArray();
		for(const auto &s : r.sources)
		{
			Json j = Json::makeObject();
			j.set("file", s.file);
			if(!s.title.empty())j.set("title", s.title);
			if(!s.url.empty())j.set("url", s.url);
			j.set("routing_score", s.score).set("routed", s.routed);
			sources.push(j);
		}
		Json passages = Json::makeArray();
		for(std::size_t i = 0; i < r.passages.size(); ++i)passages.push(toJson(r.passages[i], i + 1));
		Json out = Json::makeObject();
		out.set("query", query).set("routing", routing).set("gate", g)
			.set("candidate_paragraphs", r.candidateParagraphs).set("total_paragraphs", r.totalParagraphs)
			.set("sources", sources).set("passages", passages).set("note", whaiNote());
		return ToolResult::ok(out);
	};
	server.addTool(search);

	Tool passage;
	passage.name = "get_passage";
	passage.title = "Read a paragraph";
	passage.description = "Returns one paragraph of a source file by its number (as given by search), optionally with "
		"up to 3 neighboring paragraphs on each side, each with its SHA-256.";
	passage.inputSchema = schema(R"({"type":"object","properties":{"file":{"type":"string","minLength":1,"maxLength":255,"description":"Source file name as returned by search"},"paragraph":{"type":"integer","minimum":1,"description":"1-based paragraph number"},"context":{"type":"integer","minimum":0,"maximum":3,"default":0,"description":"Neighboring paragraphs on each side"}},"required":["file","paragraph"],"additionalProperties":false})");
	passage.annotations = readOnly;
	passage.handler = [&service](const Json &args)
	{
		Arguments a(args, {"file", "paragraph", "context"});
		const std::string file = a.string("file", true, 1, 255);
		if(file.find('/') != std::string::npos || file.find('\\') != std::string::npos)throw ToolInputError("file must be a file name without a path");
		const auto paragraph = static_cast<std::size_t>(a.integer("paragraph", true, 1, 1000000000));
		const auto context = static_cast<std::size_t>(a.integer("context", false, 0, 3, 0));
		std::vector<SearchService::Passage> ps;
		std::string error;
		if(!service.passages(file, paragraph, context, ps, error))return ToolResult::error(error);
		Json list = Json::makeArray();
		for(const auto &p : ps)list.push(toJson(p, 0));
		Json out = Json::makeObject();
		out.set("file", file).set("requested_paragraph", paragraph).set("passages", list);
		return ToolResult::ok(out);
	};
	server.addTool(passage);

	Tool sources;
	sources.name = "list_sources";
	sources.title = "List the sources";
	sources.description = "Lists the source files of the knowledge base with title, URL and number of paragraphs, page by page.";
	sources.inputSchema = schema(R"({"type":"object","properties":{"offset":{"type":"integer","minimum":0,"default":0},"limit":{"type":"integer","minimum":1,"maximum":200,"default":50}},"additionalProperties":false})");
	sources.annotations = readOnly;
	sources.handler = [&service](const Json &args)
	{
		Arguments a(args, {"offset", "limit"});
		const auto offset = static_cast<std::size_t>(a.integer("offset", false, 0, 1000000000, 0));
		const auto limit = static_cast<std::size_t>(a.integer("limit", false, 1, 200, 50));
		Json list = Json::makeArray();
		for(const auto &s : service.listSources(offset, limit))
		{
			Json j = Json::makeObject();
			j.set("file", s.file);
			if(!s.title.empty())j.set("title", s.title);
			if(!s.url.empty())j.set("url", s.url);
			j.set("paragraphs", s.paragraphs);
			list.push(j);
		}
		Json out = Json::makeObject();
		out.set("total", service.sourceCount()).set("offset", offset).set("sources", list);
		return ToolResult::ok(out);
	};
	server.addTool(sources);

	Tool info;
	info.name = "brain_info";
	info.title = "About this knowledge base";
	info.description = "Size of the knowledge base, the loaded brainfile and its hash, the gate parameters, and the "
		"coupling report if one was measured.";
	info.inputSchema = schema(R"({"type":"object","additionalProperties":false})");
	info.annotations = readOnly;
	info.handler = [&service, config](const Json &args)
	{
		Arguments a(args, {});
		const SearchService::Info i = service.info();
		Json gate = Json::makeObject();
		gate.set("tau", config.gate.tau).set("h_max", config.gate.hMax).set("r_max", config.gate.rMax);
		Json out = Json::makeObject();
		out.set("server_version", config.version).set("brainfile", config.brainfile).set("brainfile_sha256", config.brainSha256)
			.set("sources", i.sources).set("paragraphs", i.paragraphs).set("tokens", i.tokens)
			.set("brain_levels", i.levels).set("clusters", i.clusters).set("cluster_routing", i.clusterRouting)
			.set("default_gate", config.defaultGate).set("adaptive_gate", gate);
		if(!config.couplingReport.empty())out.set("coupling_report", config.couplingReport);
		out.set("note", whaiNote());
		return ToolResult::ok(out);
	};
	server.addTool(info);
}

} //end namespace mcp
