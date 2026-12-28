// Hypotheses for the search service (include/searchservice.hpp, used by the MCP server):
//  1. SHA-256 matches the FIPS test vectors, incremental and one-shot give the same digest
//  2. the adaptive gate: one dominant source -> 1 route; spread votes -> no gate; tau and rMax act at their edges;
//     no votes -> no gate
//  3. provenance: every passage names its file and paragraph number (after the training filter), its text is the
//     original line, the hash is the hash of that text; a changed file is detected (verified = false, token fallback)
//  4. with a fixed gate of 3 the service returns the same passages as whai_search (words and clusters routing)
//  5. the same request gives the same result (determinism); paragraph lookup and source list are consistent
#include <searchservice.hpp>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <unistd.h>

#define CHECK(cond) do { if(!(cond)) { Logger::WRITE_TO_LOG(Logger::Error, "Check failed: " #cond); return 1; } } while(0)

using std::string;
using std::vector;

static vector<std::pair<string, std::size_t>> whaiSearch(const string &brainfile, const string &query, const string &method)
{
	const string cmd = "./whai_search '" + brainfile + "' '" + query + "' --method " + method + " --routes 3 --passages 5";
	vector<std::pair<string, std::size_t>> out;
	FILE *p = popen(cmd.c_str(), "r");
	if(!p)return out;
	char buffer[4096];
	const std::regex line(R"(^\[\d+\] (\S+), paragraph (\d+))");
	while(fgets(buffer, sizeof(buffer), p))
	{
		std::smatch m;
		const string s(buffer);
		if(std::regex_search(s, m, line))out.push_back({m[1].str(), static_cast<std::size_t>(std::stoul(m[2].str()))});
	}
	pclose(p);
	return out;
}

int main(int /*argc*/, char */*args*/[])
{
	Logger::setLogLevel(Logger::Error);

	// 1
	CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
	CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	CHECK(sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
	{
		const string big(100003, 'x');
		Sha256 inc;
		for(std::size_t i = 0; i < big.size(); i += 777)inc.update(big.substr(i, 777));
		std::istringstream in(big);
		const string a = inc.hex();
		CHECK(a == sha256Hex(big) && a == sha256Hex(in));
	}

	// 2
	{
		AdaptiveGate g;
		g.tau = 0.5; g.hMax = 0.9; g.rMax = 20;
		GateDecision d = decideAdaptiveGate({10.0, 0.5, 0.5, 0.2}, g);
		CHECK(d.gated && d.routes == 1 && d.topShare > 0.8);
		d = decideAdaptiveGate(vector<double>(10, 1.0), g);
		CHECK(!d.gated && d.entropyNorm > 0.999);
		d = decideAdaptiveGate({4, 3, 2, 1}, AdaptiveGate{0.7, 1.01, 20});
		CHECK(d.gated && d.routes == 2);                       // 0.4, 0.7 -> 2
		d = decideAdaptiveGate({4, 3, 2, 1}, AdaptiveGate{1.0, 1.01, 20});
		CHECK(d.gated && d.routes == 4);
		d = decideAdaptiveGate({4, 3, 2, 1}, AdaptiveGate{1.0, 1.01, 2});
		CHECK(d.gated && d.routes == 2 && d.reason.find("capped") != string::npos);
		d = decideAdaptiveGate({}, g);
		CHECK(!d.gated && d.reason.find("no routing votes") != string::npos);
		d = decideAdaptiveGate({5.0}, AdaptiveGate{0.5, 0.9, 20});
		CHECK(d.gated && d.routes == 1 && d.entropyNorm == 0.0);
		CHECK(std::abs(normalizedVoteEntropy({1, 1}) - 1.0) < 1e-12);
	}

	// corpus: three sources, one short line (filtered by training), one CRLF line
	char tmpl[] = "/tmp/whai_test_service_XXXXXX";
	const string dir = mkdtemp(tmpl);
	const vector<std::pair<string, vector<string>>> corpus = {
		{"heart.txt", {"The heart pumps blood through the arteries and veins of the body, and the cardiac muscle contracts in a steady rhythm every second.",
			"short line.",
			"A heart attack happens when an artery that supplies the cardiac muscle with oxygen is blocked by a clot, and chest pain follows.\r",
			"Doctors listen to the heart with a stethoscope and record its electrical activity with an electrocardiogram to find arrhythmias."}},
		{"coffee.txt", {"Coffee beans are roasted before brewing, and the roasting temperature changes the bitterness and the aroma of the final cup.",
			"Espresso is brewed by forcing hot water through finely ground coffee beans under high pressure, which creates a thick crema."}},
		{"rail.txt", {"The train left the station late in the morning, and the passengers waited on the platform for the delayed connection to the city.",
			"Railway signals control the movement of every train on the line so that two trains never occupy the same block of track."}}};
	auto brain = std::make_unique<Brain>(5);
	for(const auto &[file, lines] : corpus)
	{
		std::ofstream out(dir + "/" + file);
		for(const string &l : lines)out<<l<<"\n";
		out.close();
		for(const string &l : lines)if(l.length() > 100 && l.find('.') != string::npos)brain->train(l, dir + "/" + file);
	}
	const string brainfile = dir + "/brainfile";
	{
		std::ofstream out(brainfile, std::ios::binary);
		brain->save(out);
	}
	brain.reset();
	string error;
	auto service = SearchService::fromBrainfile(brainfile, true, error);
	CHECK(service != nullptr);
	CHECK(service->sourceCount() == 3);
	CHECK(service->info().paragraphs == 7);

	// 3
	SearchService::Options o;
	o.gate.mode = SearchService::GateSpec::Mode::None;
	auto r = service->search("cardiac muscle clot chest pain", o);
	CHECK(!r.passages.empty());
	CHECK(r.passages[0].file == "heart.txt" && r.passages[0].paragraph == 2);   // the short line is not a paragraph
	CHECK(r.passages[0].verified);
	CHECK(r.passages[0].text == corpus[0].second[2].substr(0, corpus[0].second[2].size() - 1));   // without the \r
	CHECK(r.passages[0].sha256 == sha256Hex(r.passages[0].text));
	CHECK(!r.gate.gated && r.candidateParagraphs == 7 && r.totalParagraphs == 7);
	for(const auto &p : r.passages)CHECK(p.verified);

	// 5
	{
		auto r2 = service->search("cardiac muscle clot chest pain", o);
		CHECK(r2.passages.size() == r.passages.size());
		for(std::size_t i = 0; i < r.passages.size(); ++i)CHECK(r2.passages[i].file == r.passages[i].file && r2.passages[i].paragraph == r.passages[i].paragraph && r2.passages[i].score == r.passages[i].score);
		vector<SearchService::Passage> ps;
		CHECK(service->passages("heart.txt", 2, 1, ps, error));
		CHECK(ps.size() == 3 && ps[0].paragraph == 1 && ps[1].paragraph == 2 && ps[2].paragraph == 3);
		CHECK(ps[1].sha256 == r.passages[0].sha256);
		ps.clear();
		CHECK(!service->passages("heart.txt", 4, 0, ps, error) && error.find("out of range") != string::npos);
		CHECK(!service->passages("../etc/passwd", 1, 0, ps, error) && error.find("unknown source") != string::npos);
		auto list = service->listSources(0, 10);
		CHECK(list.size() == 3 && list[0].paragraphs + list[1].paragraphs + list[2].paragraphs == 7);
		CHECK(service->listSources(2, 10).size() == 1 && service->listSources(0, 1).size() == 1);
	}

	// adaptive gate in the service: a query that only one source can answer is routed to 1 source
	{
		SearchService::Options a;
		a.gate.mode = SearchService::GateSpec::Mode::Adaptive;
		a.gate.adaptive = AdaptiveGate{0.5, 0.95, 20};
		auto ra = service->search("espresso crema pressure", a);
		CHECK(ra.gate.gated && ra.gate.routes == 1);
		CHECK(!ra.sources.empty() && ra.sources[0].file == "coffee.txt" && ra.sources[0].routed);
		CHECK(ra.candidateParagraphs == 2);
		for(const auto &p : ra.passages)CHECK(p.file == "coffee.txt");
		auto none = service->search("zzzunknownword", a);
		CHECK(!none.gate.gated && none.passages.empty());
	}

	// 4
	for(const auto &[method, routing] : vector<std::pair<string, SearchService::Routing>>{{"words", SearchService::Routing::Words}, {"clusters", SearchService::Routing::Clusters}})
	{
		for(const string query : {"cardiac muscle oxygen", "coffee beans roasted", "train signals track", "heart rhythm electrocardiogram"})
		{
			SearchService::Options f;
			f.routing = routing;
			f.gate.mode = SearchService::GateSpec::Mode::Fixed;
			f.gate.routes = 3;
			f.passages = 5;
			auto rs = service->search(query, f);
			auto ref = whaiSearch(brainfile, query, method);
			CHECK(!ref.empty());
			CHECK(ref.size() == rs.passages.size());
			for(std::size_t i = 0; i < ref.size(); ++i)CHECK(ref[i].first == rs.passages[i].file && ref[i].second == rs.passages[i].paragraph);
		}
	}

	// 3 (changed file): the text no longer matches the trained tokens
	{
		std::ofstream out(dir + "/coffee.txt");
		out<<"This file was replaced after training, so its paragraphs no longer match what the brain has learned at all.\n";
		out.close();
		service->setCorpusDir(dir);
		auto rc = service->search("espresso crema pressure", o);
		CHECK(!rc.passages.empty() && rc.passages[0].file == "coffee.txt" && !rc.passages[0].verified);
		CHECK(rc.passages[0].text.find("crema") != string::npos);
		CHECK(rc.passages[0].sha256 == sha256Hex(rc.passages[0].text));
	}

	for(const auto &[file, lines] : corpus)std::remove((dir + "/" + file).c_str());
	std::remove(brainfile.c_str());
	rmdir(dir.c_str());
	Logger::WRITE_TO_LOG(Logger::Status, "Passed");
	return 0;
}
