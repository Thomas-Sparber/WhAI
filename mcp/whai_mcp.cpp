// whai_mcp: WhAI as a Model Context Protocol server over stdio (search with provenance).
//
// Usage: ./whai_mcp <brainfile> [--corpus <dir>] [--sources <sources.tsv>] [--coupling-report <file>] [--clusters]
//                   [--gate none|adaptive] [--tau T] [--h-max H] [--r-max R]
//
//   --corpus dir        directory with the original source files (default: the paths stored in the brain)
//   --sources file      titles and URLs: sources.tsv of "whai crawl-list" or file<TAB>url<TAB>title
//   --coupling-report   output of tools_measure_coupling.py, shown by brain_info
//   --clusters          also offer routing through the WhAI clusters (builds the cluster index at start)
//   --gate              default gate of search (none; the adaptive gate failed one pre-registered hypothesis,
//                       benchmark/gate/result.md)
//   --tau, --h-max, --r-max   parameters of the adaptive gate (frozen by the tune run: 0.5, 0.8, 20)
//
// The client starts the server as a subprocess and talks JSON-RPC on stdin / stdout, one message per line.
// Logs go to stderr only. The server exits when stdin is closed.
#include <whai_tools.hpp>

#include <fstream>
#include <iostream>
#include <sstream>

int main(int argc, char *args[])
{
	// stdout carries only MCP messages: everything WhAI logs goes to stderr
	Logger::setLogStream(&std::cerr);
	Logger::setLogLevel(Logger::Error);
	if(argc < 2)
	{
		std::cerr<<"Usage: "<<args[0]<<" <brainfile> [--corpus dir] [--sources sources.tsv] [--coupling-report file] [--clusters] [--gate none|adaptive] [--tau T] [--h-max H] [--r-max R]"<<std::endl;
		return 1;
	}
	const std::string brainfile = args[1];
	std::string corpus, sourcesFile, couplingFile;
	bool clusters = false;
	mcp::WhaiToolConfig config;
	config.version = "0.1.0";
	// frozen by the tune run (docs/mcp-server.md, benchmark/gate/)
	config.gate = AdaptiveGate{0.5, 0.8, 20};
	for(int i = 2; i < argc; ++i)
	{
		const std::string a(args[i]);
		auto next = [&]() -> std::string
		{
			if(i + 1 >= argc){ std::cerr<<a<<" needs a value"<<std::endl; std::exit(1); }
			return args[++i];
		};
		if(a == "--corpus")corpus = next();
		else if(a == "--sources")sourcesFile = next();
		else if(a == "--coupling-report")couplingFile = next();
		else if(a == "--clusters")clusters = true;
		else if(a == "--gate")
		{
			config.defaultGate = next();
			if(config.defaultGate != "none" && config.defaultGate != "adaptive"){ std::cerr<<"--gate must be none or adaptive"<<std::endl; return 1; }
		}
		else if(a == "--tau")config.gate.tau = std::stod(next());
		else if(a == "--h-max")config.gate.hMax = std::stod(next());
		else if(a == "--r-max")config.gate.rMax = static_cast<std::size_t>(std::stoul(next()));
		else { std::cerr<<"Unknown option "<<a<<std::endl; return 1; }
	}

	std::cerr<<"whai_mcp: loading "<<brainfile<<std::endl;
	std::string error;
	auto service = SearchService::fromBrainfile(brainfile, clusters, error);
	if(!service){ std::cerr<<"whai_mcp: "<<error<<std::endl; return 1; }
	if(!corpus.empty())service->setCorpusDir(corpus);
	if(!sourcesFile.empty() && !service->loadSources(sourcesFile, error)){ std::cerr<<"whai_mcp: "<<error<<std::endl; return 1; }
	if(!couplingFile.empty())
	{
		std::ifstream in(couplingFile);
		if(!in){ std::cerr<<"whai_mcp: could not read "<<couplingFile<<std::endl; return 1; }
		std::stringstream ss;
		ss<<in.rdbuf();
		config.couplingReport = ss.str();
	}
	{
		std::ifstream in(brainfile, std::ios::binary);
		config.brainSha256 = sha256Hex(in);
	}
	config.brainfile = SearchService::baseName(brainfile);

	mcp::Server server("whai", config.version,
		"WhAI is a local knowledge base with exact provenance. Use search to find passages, get_passage to read a "
		"paragraph and its neighbors, list_sources to see what the knowledge base contains. Cite file and paragraph. "
		+ std::string(mcp::whaiNote()));
	mcp::registerWhaiTools(server, *service, config);
	std::cerr<<"whai_mcp: ready, "<<service->sourceCount()<<" sources, "<<service->info().paragraphs<<" paragraphs"<<std::endl;
	std::ios::sync_with_stdio(false);
	server.run(std::cin, std::cout);
	return 0;
}
