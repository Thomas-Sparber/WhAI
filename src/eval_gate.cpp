// Evaluation of the routing gate of the search service (docs/mcp-server.md): BM25 without gate, the fixed gate of 3
// sources, and the adaptive gate on a grid of (tau, h_max).
//
// Usage: ./eval_gate <brainfile> <queries.tsv> [--group] [--tau a,b,..] [--h-max a,b,..] [--r-max R] [--clusters] > out.tsv
//
// queries.tsv: <target><TAB><text>. The target is a source file name, or with --group the group of the source files
// (the part before "__", e.g. "asthma" for asthma__wikipedia.txt and asthma__medlineplus.txt).
// Output, one line per query and arm: query, target, arm, rank (rank of the target among the distinct sources of the
// first 100 passages, 1000 = not found), gated, routes, candidate paragraphs, total paragraphs, entropy_norm.
// Arms: bm25, fixed3, adaptive(tau,h_max) for every grid point; with --clusters also fixed3_clusters.
#include <searchservice.hpp>

#include <iostream>
#include <sstream>

using std::string;
using std::vector;

static vector<double> parseList(const string &s)
{
	vector<double> v;
	std::stringstream ss(s);
	string x;
	while(std::getline(ss, x, ','))v.push_back(std::stod(x));
	return v;
}

int main(int argc, char *args[])
{
	if(argc < 3){ std::cerr<<"usage: eval_gate <brainfile> <queries.tsv> [--group] [--tau list] [--h-max list] [--r-max R] [--clusters]"<<std::endl; return 1; }
	Logger::setLogStream(&std::cerr);
	Logger::setLogLevel(Logger::Error);
	bool group = false, clusters = false;
	vector<double> taus = {0.1, 0.2, 0.3, 0.5, 0.7}, hMaxs = {0.6, 0.7, 0.8, 0.9, 1.01};
	std::size_t rMax = 20;
	for(int i = 3; i < argc; ++i)
	{
		const string a(args[i]);
		if(a == "--group")group = true;
		else if(a == "--clusters")clusters = true;
		else if(a == "--tau" && i + 1 < argc)taus = parseList(args[++i]);
		else if(a == "--h-max" && i + 1 < argc)hMaxs = parseList(args[++i]);
		else if(a == "--r-max" && i + 1 < argc)rMax = static_cast<std::size_t>(std::stoul(args[++i]));
		else { std::cerr<<"unknown option "<<a<<std::endl; return 1; }
	}
	string error;
	auto service = SearchService::fromBrainfile(args[1], clusters, error);
	if(!service){ std::cerr<<error<<std::endl; return 1; }
	auto keyOf = [&](const string &file)
	{
		if(!group)return file;
		const std::size_t p = file.find("__");
		return p == string::npos ? file : file.substr(0, p);
	};

	struct Arm { string name; SearchService::Options options; };
	vector<Arm> arms;
	{
		SearchService::Options o;
		o.passages = 100;
		o.sources = 1;
		o.gate.mode = SearchService::GateSpec::Mode::None;
		arms.push_back({"bm25", o});
		o.gate.mode = SearchService::GateSpec::Mode::Fixed;
		o.gate.routes = 3;
		arms.push_back({"fixed3", o});
		if(clusters){ o.routing = SearchService::Routing::Clusters; arms.push_back({"fixed3_clusters", o}); o.routing = SearchService::Routing::Words; }
		o.gate.mode = SearchService::GateSpec::Mode::Adaptive;
		for(double t : taus)for(double h : hMaxs)
		{
			o.gate.adaptive = AdaptiveGate{t, h, rMax};
			std::ostringstream name;
			name<<"adaptive("<<t<<","<<h<<")";
			arms.push_back({name.str(), o});
		}
	}

	std::cout<<"query\ttarget\tarm\trank\tgated\troutes\tcandidates\ttotal\tentropy_norm\n";
	std::ifstream in(args[2]);
	string line;
	std::size_t qn = 0;
	while(std::getline(in, line))
	{
		const std::size_t tab = line.find('\t');
		if(tab == string::npos)continue;
		const string target = line.substr(0, tab), text = line.substr(tab + 1);
		for(const Arm &arm : arms)
		{
			const auto r = service->search(text, arm.options);
			std::size_t rank = 1000;
			vector<string> seen;
			for(const auto &p : r.passages)
			{
				const string k = keyOf(p.file);
				if(std::find(seen.begin(), seen.end(), k) != seen.end())continue;
				seen.push_back(k);
				if(k == target){ rank = seen.size(); break; }
			}
			std::cout<<qn<<"\t"<<target<<"\t"<<arm.name<<"\t"<<rank<<"\t"<<r.gate.gated<<"\t"<<r.gate.routes<<"\t"
				<<r.candidateParagraphs<<"\t"<<r.totalParagraphs<<"\t"<<r.gate.entropyNorm<<"\n";
		}
		++qn;
	}
	return 0;
}
