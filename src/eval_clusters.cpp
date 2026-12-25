// Intrinsic evaluation of the clusters of a brain: are they concepts?
//
// Usage: ./eval_clusters <brainfile> [groundtruth.tsv] [super_groundtruth.tsv]
//
// Per level: number of clusters, signature / content size, sources per cluster.
//
// With ground truth (word <TAB> topics, see tools_gen_concept_corpus.py):
//  purity      for clusters with >= 2 known signature words: share of the known signature words that belong to the
//              majority topic (polysemous words count for all their topics), weighted by the number of known words
//  coverage    share of the ground truth words that occur in the signature of any cluster on level >= 2
//  conceptF1   for every topic the best cluster (F1 of its signature words against the topic words), mean over topics
//  senses      for polysemous words: mean number of different majority topics of the clusters that contain them
//  abstraction (with a super topic ground truth, e.g. tools_gen_hierarchy_corpus.py): among the known signature words
//              that do NOT belong to the majority topic of a cluster, the share that belongs to the same super topic.
//              Abstraction means that a cluster takes in sibling topics. Chance: the same for random words.
//
// Without ground truth (e.g. Wikipedia):
//  coherence   mean pairwise PPMI cosine of the (at most 20 strongest) content-bearing signature words of a cluster,
//              compared with random word groups of the same size (baseline). Content-bearing = has a PPMI vector and
//              occurs in at most 10% of the documents.

#include <vectorspace.hpp>

#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>

using std::cout;
using std::endl;
using std::string;
using std::vector;

int main(int argc, char *args[])
{
	Logger::setLogLevel(Logger::Error);
	if(argc < 2)
	{
		cout<<"Usage: "<<args[0]<<" <brainfile> [groundtruth.tsv]"<<endl;
		return 1;
	}

	Brain brain(5);
	{
		std::ifstream in(args[1], std::ios::binary);
		if(!in || !brain.load(in))
		{
			cout<<"Could not load "<<args[1]<<endl;
			return 1;
		}
	}
	const WordContainer &wc = brain.getWc();
	const auto &levels = brain.getBrainLevels();

	// ground truth
	std::map<std::size_t, std::set<string>> topicsOf;
	std::map<string, std::set<std::size_t>> wordsOfTopic;
	if(argc > 2)
	{
		std::ifstream in(args[2]);
		string line;
		while(std::getline(in, line))
		{
			std::size_t tab = line.find('\t');
			if(tab == string::npos)continue;
			WordIndex w = wc.getExistingIndex(line.substr(0, tab));
			if(w == wc.getEmptyWordIndex())continue;
			std::stringstream ss(line.substr(tab + 1));
			string topic;
			while(std::getline(ss, topic, ','))
			{
				topicsOf[w.id].insert(topic);
				wordsOfTopic[topic].insert(w.id);
			}
		}
	}
	// optional super topic of every topic: from a second ground truth file, by majority over the shared words
	std::map<string, string> superOf;
	if(argc > 3)
	{
		std::map<std::size_t, string> superOfWord;
		std::ifstream in(args[3]);
		string line;
		while(std::getline(in, line))
		{
			std::size_t tab = line.find('\t');
			if(tab == string::npos)continue;
			WordIndex w = wc.getExistingIndex(line.substr(0, tab));
			if(w != wc.getEmptyWordIndex())superOfWord[w.id] = line.substr(tab + 1);
		}
		std::map<string, std::map<string, int>> votes;
		for(auto &kv : topicsOf)
			for(const string &t : kv.second)
				if(superOfWord.count(kv.first))votes[t][superOfWord[kv.first]]++;
		for(auto &kv : votes)
		{
			int best = -1;
			for(auto &s2 : kv.second)if(s2.second > best){ best = s2.second; superOf[kv.first] = s2.first; }
		}
	}
	const bool hasTruth = !topicsOf.empty();
	vector<std::size_t> truthWords;
	for(auto &kv : topicsOf)truthWords.push_back(kv.first);

	// strongest signature words of a cluster (by content weight)
	auto signatureByWeight = [&](ClusterIndex c)
	{
		const auto &cluster = brain.getCc()[c];
		vector<std::pair<double, std::size_t>> words;
		for(WordIndex w : cluster->getSignature())
		{
			auto it = cluster->findContent(w);
			double weight = (it != cluster->getContent().cend()) ? it->frequency * it->percentage : 0.0;
			words.push_back({weight, w.id});
		}
		std::sort(words.begin(), words.end(), [](const auto &a, const auto &b){ return a.first > b.first || (a.first == b.first && a.second < b.second); });
		vector<std::size_t> result;
		for(auto &p : words)result.push_back(p.second);
		return result;
	};

	VectorSpace space;
	if(!hasTruth)space.build(brain);
	const double documents = std::max<double>(1.0, brain.getDocuments().size());
	auto contentBearing = [&](std::size_t w)
	{
		if(!space.hasVector(WordIndex(w)))return false;
		auto it = brain.getWordDocuments().find(w);
		return it != brain.getWordDocuments().end() && it->second.size() <= 0.1 * documents;
	};
	auto coherence = [&](const vector<std::size_t> &words)
	{
		double sum = 0, n = 0;
		for(std::size_t i = 0; i < words.size(); ++i)
			for(std::size_t j = i + 1; j < words.size(); ++j)
			{
				sum += space.cosine(WordIndex(words[i]), WordIndex(words[j]));
				n += 1;
			}
		return n > 0 ? sum / n : 0.0;
	};
	vector<std::size_t> pool;
	if(!hasTruth)for(std::size_t w = 1; w < wc.getWords().size(); ++w)if(brain.getWordFrequency(WordIndex(w)) >= 3 && contentBearing(w))pool.push_back(w);

	cout<<std::left<<std::setw(6)<<"level"<<std::right<<std::setw(9)<<"clusters"<<std::setw(8)<<"sig"<<std::setw(9)<<"content"<<std::setw(9)<<"sources";
	if(hasTruth)cout<<std::setw(9)<<"purity"<<std::setw(9)<<"chance"<<std::setw(10)<<"clusters*";
	if(hasTruth && !superOf.empty())cout<<std::setw(13)<<"abstraction"<<std::setw(9)<<"chance";
	else cout<<std::setw(11)<<"coherence"<<std::setw(10)<<"baseline"<<std::setw(10)<<"clusters*";
	cout<<endl;

	std::set<std::size_t> coveredWords;
	std::map<string, double> bestF1;
	std::map<std::size_t, std::set<string>> sensesOf;
	std::mt19937 rng(1);

	for(std::size_t l = 0; l < levels.size(); ++l)
	{
		const auto &clusters = levels[l].getAllClusters();
		double sig = 0, content = 0, sources = 0;
		double puritySum = 0, purityWeight = 0, evaluated = 0, randomPuritySum = 0;
		double siblingWords = 0, otherWords = 0, randomSibling = 0, randomOther = 0;
		double coherenceSum = 0, baselineSum = 0;
		for(ClusterIndex c : clusters)
		{
			const auto &cluster = brain.getCc()[c];
			sig += cluster->getSignature().size();
			content += cluster->getContent().size();
			sources += cluster->getSources().size();

			if(hasTruth)
			{
				vector<std::size_t> known;
				for(WordIndex w : cluster->getSignature())if(topicsOf.count(w.id))known.push_back(w.id);
				if(l >= 1)for(std::size_t w : known)coveredWords.insert(w);
				if(known.size() < 2)continue;
				std::map<string, double> votes;
				for(std::size_t w : known)for(const string &t : topicsOf[w])votes[t] += 1;
				string majority;
				double best = -1;
				for(auto &kv : votes)if(kv.second > best){ best = kv.second; majority = kv.first; }
				puritySum += best;
				purityWeight += known.size();
				evaluated += 1;
				for(std::size_t w : known)if(topicsOf[w].size() > 1 && topicsOf[w].count(majority))sensesOf[w].insert(majority);

				// abstraction: words outside the majority topic that belong to a sibling topic (same super topic)
				if(!superOf.empty())
				{
					auto countSiblings = [&](const vector<std::size_t> &words, const string &main, double &sibling, double &other)
					{
						for(std::size_t w : words)
						{
							if(topicsOf[w].count(main))continue;
							other += 1;
							for(const string &t : topicsOf[w])if(superOf[t] == superOf[main]){ sibling += 1; break; }
						}
					};
					countSiblings(known, majority, siblingWords, otherWords);
					std::uniform_int_distribution<std::size_t> pickWord(0, truthWords.size() - 1);
					vector<std::size_t> random;
					random.push_back(known[0]); // keep the majority topic of a real cluster, draw the other words at random
					for(std::size_t i = 1; i < known.size(); ++i)random.push_back(truthWords[pickWord(rng)]);
					countSiblings(random, majority, randomSibling, randomOther);
				}

				// chance level: the same number of random ground truth words
				{
					std::uniform_int_distribution<std::size_t> pick(0, truthWords.size() - 1);
					std::map<string, double> randomVotes;
					for(std::size_t i = 0; i < known.size(); ++i)for(const string &t : topicsOf[truthWords[pick(rng)]])randomVotes[t] += 1;
					double randomBest = 0;
					for(auto &kv : randomVotes)randomBest = std::max(randomBest, kv.second);
					randomPuritySum += randomBest;
				}
				for(auto &kv : votes)
				{
					double precision = kv.second / known.size();
					double recall = kv.second / wordsOfTopic[kv.first].size();
					double f1 = 2 * precision * recall / (precision + recall);
					bestF1[kv.first] = std::max(bestF1[kv.first], f1);
				}
			}
			else
			{
				vector<std::size_t> words;
				for(std::size_t w : signatureByWeight(c))
				{
					if(contentBearing(w))words.push_back(w);
					if(words.size() >= 20)break;
				}
				if(words.size() < 2 || pool.size() < words.size())continue;
				vector<std::size_t> random;
				std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
				for(std::size_t i = 0; i < words.size(); ++i)random.push_back(pool[pick(rng)]);
				coherenceSum += coherence(words);
				baselineSum += coherence(random);
				evaluated += 1;
			}
		}
		double n = std::max<double>(1.0, clusters.size());
		cout<<std::left<<std::setw(6)<<("L" + std::to_string(l + 1))<<std::right<<std::setw(9)<<clusters.size()<<std::fixed<<std::setprecision(1)
			<<std::setw(8)<<sig / n<<std::setw(9)<<content / n<<std::setprecision(2)<<std::setw(9)<<sources / n;
		if(hasTruth)cout<<std::setprecision(3)<<std::setw(9)<<(purityWeight > 0 ? puritySum / purityWeight : 0.0)
			<<std::setw(9)<<(purityWeight > 0 ? randomPuritySum / purityWeight : 0.0)<<std::setw(10)<<static_cast<std::size_t>(evaluated);
		if(hasTruth && !superOf.empty())cout<<std::setw(13)<<(otherWords > 0 ? siblingWords / otherWords : 0.0)<<std::setw(9)<<(randomOther > 0 ? randomSibling / randomOther : 0.0);
		else cout<<std::setprecision(3)<<std::setw(11)<<(evaluated > 0 ? coherenceSum / evaluated : 0.0)<<std::setw(10)<<(evaluated > 0 ? baselineSum / evaluated : 0.0)<<std::setw(10)<<static_cast<std::size_t>(evaluated);
		cout<<endl;
	}

	if(hasTruth)
	{
		double f1 = 0;
		for(auto &kv : wordsOfTopic)f1 += bestF1[kv.first];
		f1 /= std::max<std::size_t>(1, wordsOfTopic.size());
		double senses = 0, polysemous = 0;
		for(auto &kv : topicsOf)
		{
			if(kv.second.size() < 2)continue;
			polysemous += 1;
			senses += sensesOf[kv.first].size();
		}
		cout<<std::setprecision(3)<<"coverage "<<static_cast<double>(coveredWords.size()) / topicsOf.size()
			<<"  conceptF1 "<<f1<<"  senses "<<(polysemous > 0 ? senses / polysemous : 0.0)<<" (of 2)"<<endl;
	}
	return 0;
}
