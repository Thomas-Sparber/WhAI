#include <brain.hpp>
#include <crawler.hpp>
#include <generator.hpp>
#include <htmltree.hpp>
#include <siteprofile.hpp>
#include <vectorspace.hpp>
#include <textfunctions.hpp>
#include <workqueue.hpp>

#include <algorithm>
#include <ctime>
#include <dirent.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using std::cout;
using std::endl;
using std::ifstream;
using std::map;
using std::ofstream;
using std::shared_ptr;
using std::sort;
using std::string;
using std::thread;
using std::vector;

// "--profile <name|file>": a built-in profile name or a profile file
static bool loadProfile(const string &nameOrFile, site::SiteProfile &profile)
{
	for(const auto &builtin : site::builtinProfileTexts())
	{
		if(builtin.first == nameOrFile){ profile = site::SiteProfile::fromString(builtin.second); return true; }
	}
	ifstream in(nameOrFile);
	if(!in){ cout<<"No built-in profile and no file named "<<nameOrFile<<endl; return false; }
	string error;
	if(!site::SiteProfile::parse(in, profile, error)){ cout<<nameOrFile<<": "<<error<<endl; return false; }
	return true;
}

static string fileLabel(string label)
{
	for(char &c : label)if(!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_' && c != '.')c = '_';
	return label.empty() ? string("page") : label;
}

// whai crawl-list <list> <outdir> [--profile name|file]... [--cache dir]
// whai extract <html file|url> [--profile name|file]
static int crawlTools(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Info);
	const string command(args[1]);
	Crawler crawler;
	string forcedProfile;
	int firstOption = command == "crawl-list" ? 4 : 3;
	for(int i = firstOption; i < argc; ++i)
	{
		const string a(args[i]);
		if(a == "--profile" && i + 1 < argc)
		{
			site::SiteProfile p;
			if(!loadProfile(args[++i], p))return 1;
			crawler.addProfile(p);
			forcedProfile = p.name;
		}
		else if(a == "--cache" && i + 1 < argc)crawler.setCacheDirectory(args[++i]);
		else { cout<<"Unknown option "<<a<<endl; return 1; }
	}

	if(command == "extract")
	{
		const string target(args[2]);
		site::ExtractedPage page;
		string profileName;
		if(target.rfind("http://", 0) == 0 || target.rfind("https://", 0) == 0)
		{
			CrawlerResult r = crawler.processUrl(target);
			cout<<"HTTP "<<r.status<<", profile "<<r.profile<<endl;
			page.title = r.title; page.paragraphs = r.texts; page.contentFound = r.contentFound;
			profileName = r.profile;
		}
		else
		{
			ifstream in(target, std::ios::binary);
			if(!in){ cout<<"Cannot read "<<target<<endl; return 1; }
			const string html((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			site::SiteProfile profile = forcedProfile.empty() ? site::builtinProfile("generic") : crawler.getProfiles().front();
			page = site::extract(site::parseHtml(html), profile);
			profileName = profile.name;
		}
		cout<<"profile: "<<profileName<<endl<<"title: "<<page.title<<endl<<"content root found: "<<(page.contentFound ? "yes" : "NO")<<endl
			<<"paragraphs: "<<page.paragraphs.size()<<endl<<endl;
		for(std::size_t i = 0; i < page.paragraphs.size(); ++i)cout<<"["<<i + 1<<"] "<<page.paragraphs[i]<<endl<<endl;
		return page.contentFound ? 0 : 2;
	}

	// crawl-list: every line "label<TAB>url" or "url"; '#' starts a comment
	ifstream list(args[2]);
	if(!list){ cout<<"Cannot read "<<args[2]<<endl; return 1; }
	const string outDir(args[3]);
	std::filesystem::create_directories(outDir);
	const string sourcesPath = outDir + "/sources.tsv";
	const bool newSources = !std::filesystem::exists(sourcesPath);
	ofstream sources(sourcesPath, std::ios::app);
	if(newSources)sources<<"file\turl\tprofile\tstatus\tcontent_found\tparagraphs\ttitle\n";
	string line;
	std::size_t ok = 0, failed = 0;
	while(std::getline(list, line))
	{
		if(!line.empty() && line.back() == '\r')line.pop_back();
		if(line.empty() || line[0] == '#')continue;
		string label, url = line;
		const std::size_t tab = line.find('\t');
		if(tab != string::npos){ label = line.substr(0, tab); url = line.substr(tab + 1); }
		CrawlerResult r = crawler.processUrl(url);
		const string file = fileLabel(label.empty() ? r.title : label) + ".txt";
		const bool good = r.status == 200 && r.contentFound && !r.texts.empty();
		sources<<file<<"\t"<<url<<"\t"<<r.profile<<"\t"<<r.status<<"\t"<<(r.contentFound ? 1 : 0)<<"\t"<<r.texts.size()<<"\t"<<r.title<<"\n";
		sources.flush();
		if(!good){ ++failed; Logger::WRITE_TO_LOG(Logger::Warning, "SKIPPED ",url," (HTTP ",r.status,", content root ",(r.contentFound ? "found" : "missing"),", ",r.texts.size()," paragraphs)"); continue; }
		ofstream out(outDir + "/" + file);
		for(string t : r.texts)
		{
			std::replace(t.begin(), t.end(), '\n', ' ');
			out<<t<<"\n";
		}
		++ok;
		Logger::WRITE_TO_LOG(Logger::Info, file,": ",r.texts.size()," paragraphs from ",url," (",r.profile,")");
	}
	Logger::WRITE_TO_LOG(Logger::Info, "crawl-list finished: ",ok," pages written, ",failed," skipped; sources in ",sourcesPath);
	return failed == 0 ? 0 : 3;
}

int main(int argc, char *args[])
{
	srand(static_cast<unsigned int>(time(nullptr)));

	if(argc >= 3 && (string(args[1]) == "extract" || (string(args[1]) == "crawl-list" && argc >= 4)))return crawlTools(argc, args);

	if(argc < 3)
	{
		cout<<"Usage: "<<args[0]<<" [command] [text]"<<endl;
		cout<<endl;
		cout<<"Available commands:"<<endl;
		cout<<" - train"<<endl;
		cout<<" - get-vector"<<endl;
		cout<<" - generate \"prompt\" [--seed N] [--length N] [--temperature T] [--beta B] [--sentence] [--explain]"<<endl;
		cout<<" - generate-legacy \"word\"    (old cluster bigram generation)"<<endl;
		cout<<" - train-corpus <directory> [--stats-only] [--dream-at-end] [--min-pair-sources N] [--cross-source]"<<endl;
		cout<<"       [--new-sources] [--candidates-per-word N] [--keep-frequent-words] [--no-elbow] [--cosine] [--min-score S] [--prefilter-candidates]"<<endl;
		cout<<"       [--stopword-df X] [--strip-content-stopwords] [--max-signature N] [--two-stage] [--ppmi-similarity]"<<endl;
		cout<<"       [--avoid-single-source] [--one-pass-collection] [--no-cluster-successors] [--concepts-from brainfile]"<<endl;
		cout<<"       [--clean-candidate-index] [--one-epoch-per-level] [--syntactic-weight W]"<<endl;
		cout<<"       (trains all *.txt files in sorted order, one paragraph per document)"<<endl;
		cout<<" - brain-stats brainfile   (clusters per level, words and sources per cluster)"<<endl;
		cout<<" - crawl [optional-max-links]"<<endl;
		cout<<" - crawl-list <list.tsv> <outdir> [--profile name|file]... [--cache dir]"<<endl;
		cout<<"       (downloads every URL of the list, one corpus file per page; lines: label<TAB>url; outdir/sources.tsv)"<<endl;
		cout<<" - extract <html file|url> [--profile name|file]   (shows the paragraphs a site profile extracts)"<<endl;
		cout<<"       built-in profiles: wikipedia, medlineplus, generic; profile files: see include/siteprofile.hpp"<<endl;
		return 1;
	}
	
	Brain brain(5);

	ifstream inBrainFile("brainfile", std::ios::binary);
	if(inBrainFile)brain.load(inBrainFile);

	string command(args[1]);
	string source = "commandline";
	string text(args[2]);
	
	ifstream in(text);
	DIR *isDirectory = opendir(text.c_str());
	if(isDirectory)closedir(isDirectory);
	if(in && !isDirectory)
	{
		source = text;
		text = string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
	}

	if(command == "train")
	{
		brain.train(text, source);

		ofstream outBrainFile("brainfile", std::ios::binary);
		brain.save(outBrainFile);
	}
	else if(command == "get-vector")
	{
		WordIndex index = brain.getWordIndex(text);
		vector<WordVectorComponent> wordVector = brain.createVectorForWord(index);

		bool first = true;
		cout<<text<<": [";
		for(const WordVectorComponent &v : wordVector)
		{
			if(first)first = false;
			else cout<<",";
			cout<<v.length;
		}
		cout<<"]"<<endl;

		vector<WordVectorComponent> sortedVector = wordVector;
		sort(sortedVector.begin(), sortedVector.end(), [](const WordVectorComponent &a, const WordVectorComponent &b)
		{
			return a.length > b.length;
		});

		if(sortedVector.size() >= 3)
		{
			cout<<"Peak clusters:"<<endl;
			for(size_t i = 0; i < 3; ++i)
			{
				cout<<" - {"<<sortedVector[i].length<<"} : "<<brain.getCc()[sortedVector[i].cluster]->to_short_string(brain.getWc())<<endl;
			}
		}
	}
	else if(command == "generate")
	{
		Generator::Options opt;
		bool explain = false;
		for(int i = 3; i < argc; ++i)
		{
			string a(args[i]);
			bool hasValue = (i + 1 < argc);
			if(a == "--seed" && hasValue)opt.randomSeed = static_cast<std::uint32_t>(atol(args[++i]));
			else if(a == "--length" && hasValue)opt.length = static_cast<std::size_t>(atoi(args[++i]));
			else if(a == "--temperature" && hasValue)opt.temperature = atof(args[++i]);
			else if(a == "--beta" && hasValue)opt.prediction.beta = atof(args[++i]);
			else if(a == "--sentence")opt.stopAtSentenceEnd = true;
			else if(a == "--explain")explain = true;
		}

		Generator generator(brain);
		Generator::Result result = generator.generate(text, opt);
		if(result.prompt.empty())
		{
			cout<<"Prompt unknown: "<<text<<endl;
			return 1;
		}
		cout<<"Generated: "<<result.text<<endl;
		if(explain)cout<<generator.explainResult(result);
	}
	else if(command == "brain-stats")
	{
		// text holds the content of the given file, so the brain is loaded again from the path
		Brain stats(5);
		ifstream statsIn(args[2], std::ios::binary);
		if(!statsIn || !stats.load(statsIn))
		{
			cout<<"Could not load "<<args[2]<<endl;
			return 1;
		}
		cout<<"level  clusters  avg-signature  avg-content  avg-sources  share>=2-sources  share>=5-sources"<<endl;
		for(std::size_t l = 0; l < stats.getBrainLevels().size(); ++l)
		{
			const vector<ClusterIndex> &clusters = stats.getBrainLevels()[l].getAllClusters();
			double signature = 0, content = 0, sources = 0, multi = 0, many = 0;
			for(ClusterIndex c : clusters)
			{
				const auto &cluster = stats.getCc()[c];
				signature += cluster->getSignature().size();
				content += cluster->getContent().size();
				std::size_t s = cluster->getSources().size();
				sources += s;
				if(s >= 2)multi += 1;
				if(s >= 5)many += 1;
			}
			double n = std::max<double>(1.0, clusters.size());
			cout<<"L"<<(l + 1)<<"  "<<clusters.size()<<"  "<<signature / n<<"  "<<content / n<<"  "<<sources / n<<"  "<<multi / n<<"  "<<many / n<<endl;
		}

		// coverage: share of the words seen at least 3 times that occur in the content / signature of any cluster
		vector<bool> inContent(stats.getWc().getWords().size(), false), inSignature(stats.getWc().getWords().size(), false);
		for(const auto &level : stats.getBrainLevels())
		{
			for(ClusterIndex c : level.getAllClusters())
			{
				for(const ConnectedWord &cw : stats.getCc()[c]->getContent())if(cw.word.id < inContent.size())inContent[cw.word.id] = true;
				for(WordIndex w : stats.getCc()[c]->getSignature())if(w.id < inSignature.size())inSignature[w.id] = true;
			}
		}
		double eligible = 0, coveredContent = 0, coveredSignature = 0;
		for(std::size_t w = 1; w < inContent.size(); ++w)
		{
			if(stats.getWordFrequency(WordIndex(w)) < 3)continue;
			eligible += 1;
			if(inContent[w])coveredContent += 1;
			if(inSignature[w])coveredSignature += 1;
		}
		cout<<"coverage of words seen >= 3 times ("<<eligible<<"): in content "<<coveredContent / std::max(1.0, eligible)<<", in signatures "<<coveredSignature / std::max(1.0, eligible)<<endl;
	}
	else if(command == "generate-legacy")
	{
		string generated = brain.generate(text, 20);
		cout<<"Generated: "<<generated<<endl;
	}
	else if(command == "train-corpus")
	{
		Logger::setLogLevel(getenv("WHAI_DEBUG") ? Logger::Debug : Logger::Info);
		bool statsOnly = false;
		bool ppmiSimilarity = false;
		string conceptsFrom;
		Brain::DreamOptions dreamOptions;
		for(int i = 3; i < argc; ++i)
		{
			string a(args[i]);
			if(a == "--stats-only")statsOnly = true;
			else if(a == "--dream-at-end")dreamOptions.deferred = true;
			else if(a == "--min-pair-sources" && i + 1 < argc)dreamOptions.minPairSources = static_cast<std::size_t>(atoi(args[++i]));
			else if(a == "--cross-source")dreamOptions.crossSourceOnly = true;
			else if(a == "--new-sources")dreamOptions.pass.requireNewSources = true;
			else if(a == "--candidates-per-word" && i + 1 < argc)dreamOptions.pass.candidatesPerWord = static_cast<std::size_t>(atoi(args[++i]));
			else if(a == "--keep-frequent-words")dreamOptions.pass.skipFrequentWords = false;
			else if(a == "--no-elbow")dreamOptions.pass.useElbow = false;
			else if(a == "--cosine")dreamOptions.pass.cosineSimilarity = true;
			else if(a == "--prefilter-candidates")dreamOptions.pass.prefilterCandidates = true;
			else if(a == "--stopword-df" && i + 1 < argc)dreamOptions.stopwordDocumentFrequency = atof(args[++i]);
			else if(a == "--strip-content-stopwords")dreamOptions.pass.stripContentStopwords = true;
			else if(a == "--syntactic-weight" && i + 1 < argc)dreamOptions.syntacticWeight = atof(args[++i]);
			else if(a == "--max-signature" && i + 1 < argc)dreamOptions.pass.maxSignature = static_cast<std::size_t>(atoi(args[++i]));
			else if(a == "--two-stage")dreamOptions.twoStage = true;
			else if(a == "--avoid-single-source")dreamOptions.pass.avoidSingleSourceMerge = true;
			else if(a == "--one-pass-collection")dreamOptions.twoPassCollection = false;
			else if(a == "--no-cluster-successors")dreamOptions.storeClusterSuccessors = false;
			else if(a == "--clean-candidate-index")dreamOptions.pass.cleanCandidateIndex = true;
			else if(a == "--one-epoch-per-level")dreamOptions.pass.maxEpochs = 1;
			else if(a == "--ppmi-similarity")ppmiSimilarity = true;
			else if(a == "--concepts-from" && i + 1 < argc)conceptsFrom = args[++i];
			else if(a == "--min-score" && i + 1 < argc)dreamOptions.pass.minScore = static_cast<float>(atof(args[++i]));
			else
			{
				cout<<"Unknown option "<<a<<endl;
				return 1;
			}
		}
		brain.setDreamOptions(dreamOptions);
		Logger::WRITE_TO_LOG(Logger::Info, "Dream options: deferred=",dreamOptions.deferred,", minPairSources=",dreamOptions.minPairSources,", crossSourceOnly=",dreamOptions.crossSourceOnly);

		vector<string> files;
		if(DIR *dir = opendir(args[2]))
		{
			while(dirent *entry = readdir(dir))
			{
				string name(entry->d_name);
				if(name.size() > 4 && name.substr(name.size() - 4) == ".txt")files.push_back(string(args[2]) + "/" + name);
			}
			closedir(dir);
		}
		sort(files.begin(), files.end());
		if(files.empty())
		{
			cout<<"No *.txt files in "<<args[2]<<endl;
			return 1;
		}

		for(const string &file : files)
		{
			ifstream fileIn(file);
			string content((std::istreambuf_iterator<char>(fileIn)), std::istreambuf_iterator<char>());
			std::size_t paragraphs = 0, start = 0;
			while(start < content.size())
			{
				std::size_t end = content.find('\n', start);
				if(end == string::npos)end = content.size();
				string paragraph = content.substr(start, end - start);
				start = end + 1;
				// Same filter as the crawler: real prose only
				if(paragraph.length() <= 100 || paragraph.find('.') == string::npos)continue;
				if(statsOnly)brain.trainStatistics(paragraph, file);
				else brain.train(paragraph, file);
				++paragraphs;
			}
			// Free clusters that were replaced while dreaming (keeps memory bounded on large corpora)
			if(!statsOnly && !dreamOptions.deferred && !getenv("WHAI_NO_INTERMEDIATE_CLEANUP"))brain.cleanup();
			Logger::WRITE_TO_LOG(Logger::Info, file,": ",paragraphs," paragraphs");
		}

		if(!conceptsFrom.empty() && !dreamOptions.deferred)
		{
			cout<<"--concepts-from needs --dream-at-end"<<endl;
			return 1;
		}
		if(!statsOnly && !conceptsFrom.empty())
		{
			// concepts of another brain (e.g. the previous epoch or a general brain) decide the similarity from the start.
			// The words are mapped by their text, so the other brain may have been trained on other data.
			auto vectors = std::make_shared<std::vector<BrainLevel::SparseVector>>(brain.getWc().getWords().size());
			std::size_t mapped = 0;
			{
				Brain other(5);
				ifstream otherIn(conceptsFrom, std::ios::binary);
				if(!otherIn || !other.load(otherIn))
				{
					cout<<"Could not load "<<conceptsFrom<<endl;
					return 1;
				}
				auto otherVectors = other.conceptVectors();
				for(std::size_t w = 1; w < vectors->size(); ++w)
				{
					WordIndex o = other.getWc().getExistingIndex(brain.getWc()[WordIndex(w)]);
					if(o == other.getWc().getEmptyWordIndex() || o.id >= otherVectors->size() || (*otherVectors)[o.id].empty())continue;
					(*vectors)[w] = (*otherVectors)[o.id];
					++mapped;
				}
			}
			Brain::DreamOptions withConcepts = brain.getDreamOptions();
			withConcepts.pass.wordVectors = vectors;
			brain.setDreamOptions(withConcepts);
			Logger::WRITE_TO_LOG(Logger::Info, "Concepts from ",conceptsFrom,": ",mapped," of ",vectors->size() - 1," words have a concept vector");
		}
		if(!statsOnly && dreamOptions.deferred && ppmiSimilarity)
		{
			// control for the concept vectors: compare clusters by the PPMI vectors of their content words
			VectorSpace space;
			space.build(brain);
			auto vectors = std::make_shared<std::vector<BrainLevel::SparseVector>>(brain.getWc().getWords().size());
			for(std::size_t w = 0; w < vectors->size(); ++w)
			{
				for(const auto &e : space.vectorOf(WordIndex(w)))(*vectors)[w].push_back({e.dimension, e.value});
			}
			Brain::DreamOptions withVectors = brain.getDreamOptions();
			withVectors.pass.wordVectors = vectors;
			brain.setDreamOptions(withVectors);
			Logger::WRITE_TO_LOG(Logger::Info, "Clusters are compared by PPMI vectors");
		}
		if(!statsOnly && dreamOptions.deferred)
		{
			Logger::WRITE_TO_LOG(Logger::Info, "Dreaming over the whole corpus...");
			brain.dreamDeferred();
		}
		if(!statsOnly)brain.cleanup();
		ofstream outBrainFile("brainfile", std::ios::binary);
		brain.save(outBrainFile);
	}
	else if(command == "crawl")
	{
		Logger::setLogLevel(Logger::Info);

		Crawler crawler;
		WorkQueue<CrawlerResult> workQueue;

		bool hasMaxLimit = false;
		std::size_t maxLimit = 0;
		if(argc > 2)
		{
			hasMaxLimit = true;
			maxLimit = atoi(args[2]);
		}

		{
			ifstream inCrawlerFile("crawlerfile", std::ios::binary);
			if(inCrawlerFile)crawler.load(inCrawlerFile);
		}

		bool running = true;
		std::size_t pagesParsed = 0;
		thread t([&crawler,&workQueue,&running]()
		{
			while(running)
			{
				const CrawlerResult &result = crawler.processNext();
				workQueue.push(result);
			}
		});

		while(!hasMaxLimit || pagesParsed < maxLimit)
		{
			CrawlerResult result;
			if(workQueue.pop(result))
			{
				size_t trainingChunks = 0;
				size_t totalChars = 0;
				size_t skippedChunks = 0;
				
				for(const std::string &text : result.texts)
				{
					// Filter: only train on text that looks like real content
					// - Must be at least 100 chars
					// - Must contain sentence-ending punctuation
					if(text.length() > 100 && 
					   (text.find('.') != std::string::npos || 
					    text.find('?') != std::string::npos ||
					    text.find('!') != std::string::npos))
					{
						brain.train(text, result.url);
						++trainingChunks;
						totalChars += text.length();
					}
					else
					{
						++skippedChunks;
					}
				}

				++pagesParsed;
				Logger::setKPICounter("Pages-parsed", pagesParsed);
				if(trainingChunks > 0 || skippedChunks > 0)
				{
					Logger::WRITE_TO_LOG(Logger::Info, "Page ",pagesParsed,": ",trainingChunks," trained, ",skippedChunks," skipped, ",totalChars," chars");
				}
			}
		}

		workQueue.setFinished();
		running = false;
		t.join();

		Logger::WRITE_TO_LOG(Logger::Info, "Crawling finished. Running final cleanup...");
		brain.cleanup();

		ofstream outCrawlerFile("crawlerfile", std::ios::binary);
		crawler.save(outCrawlerFile);

		ofstream outBrainFile("brainfile", std::ios::binary);
		brain.save(outBrainFile);
	}
	else
	{
		cout<<"Unknown command \""<<command<<"\""<<endl;
	}

	return 0;
}