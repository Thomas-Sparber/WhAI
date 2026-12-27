#pragma once

#include <brainlevel.hpp>
#include <clustercontainer.hpp>
#include <logger.hpp>
#include <sourcecontainer.hpp>
#include <textfunctions.hpp>
#include <wordcontainer.hpp>

#include <codecvt>
#include <cstdint>
#include <vector>

class Brain
{

public:
	Brain(std::size_t levels) :
		wc(),
		cc(),
		sc(),
		levels(levels),
		wordFrequencies(),
		totalWordFrequency(0),
		wordBigrams(),
		cooccurrence(),
		documents(),
		wordDocuments(),
		wordTrigrams(),
		documentTokens(),
		dreamOptions()
	{}

	// How dreaming is applied. The defaults reproduce the original behavior.
	struct DreamOptions
	{
		DreamOptions() :
			deferred(false),
			minPairSources(1),
			crossSourceOnly(false),
			pass(),
			stopwordDocumentFrequency(0.0),
			twoStage(false),
			twoPassCollection(true),
			storeClusterSuccessors(true),
			syntacticWeight(-1.0)
		{}

		bool deferred;              // train() only collects level 0 clusters; dreaming happens once in dreamDeferred()
		std::size_t minPairSources; // dreamDeferred(): level 0 clusters (word pairs) from fewer sources are dropped before dreaming
		bool crossSourceOnly;       // never merge two clusters that share a source
		BrainLevel::DreamPassOptions pass; // candidate search and stopping of each dreaming pass
		double stopwordDocumentFrequency;  // > 0: stopwords = words in more than this share of the documents (instead of the elbow)
		bool twoStage;              // dreamDeferred(): dream, describe every word by the higher clusters that contain it,
		                            // then dream again from level 0 and compare clusters by these concept vectors
		bool twoPassCollection;     // deferred + minPairSources > 1: train() keeps only the token sequences; dreamDeferred()
		                            // first counts the sources of every word pair and creates level 0 clusters only for the
		                            // pairs that pass the filter (same result, much less memory)
		bool storeClusterSuccessors; // false: clusters keep no successor table (only Brain::generate() of the old model needs it)
		double syntacticWeight;     // >= 0: weight of the syntactic tokens in the content similarity of dreamDeferred() (see pass)
	};

	bool collectsLazily() const
	{
		return dreamOptions.deferred && dreamOptions.minPairSources > 1 && dreamOptions.twoPassCollection;
	}

	// Pass 1 of the two-pass collection: the word pairs (same attention window as createClusters) that occur in at
	// least minSources different sources. Counted via a sorted list of (pair, source), which is exact even if the
	// documents of a source are not contiguous.
	std::unordered_set<std::uint64_t> pairsFromSources(std::size_t minSources, std::size_t attentionWindowSize = 14) const
	{
		std::vector<std::pair<std::uint64_t, std::uint32_t>> occurrences;
		for(const Document &d : documents)
		{
			const std::uint64_t begin = d.offset, end = d.offset + d.length;
			for(std::uint64_t i = begin; i < end; ++i)
			{
				for(std::uint64_t j = i + 1; j < end && j <= i + attentionWindowSize / 2; ++j)
				{
					std::size_t a = documentTokens[i], b = documentTokens[j];
					if(b < a)std::swap(a, b);
					occurrences.push_back({pairKey(a, b), static_cast<std::uint32_t>(d.source.id)});
				}
			}
			// keep the list small: remove duplicates now and then
			if(occurrences.size() > 50000000)
			{
				std::sort(occurrences.begin(), occurrences.end());
				occurrences.erase(std::unique(occurrences.begin(), occurrences.end()), occurrences.end());
			}
		}
		std::sort(occurrences.begin(), occurrences.end());
		occurrences.erase(std::unique(occurrences.begin(), occurrences.end()), occurrences.end());

		std::unordered_set<std::uint64_t> result;
		for(std::size_t i = 0; i < occurrences.size();)
		{
			std::size_t j = i;
			while(j < occurrences.size() && occurrences[j].first == occurrences[i].first)++j;
			if(j - i >= minSources)result.insert(occurrences[i].first);
			i = j;
		}
		Logger::WRITE_TO_LOG(Logger::Info, "Two-pass collection: ",result.size()," word pairs occur in at least ",minSources," sources");
		return result;
	}

	// Syntactic tokens: tokens made of punctuation only, and English closed-class words (articles, prepositions,
	// pronouns, conjunctions, auxiliaries) in any capitalization. Unlike the stopwords by document frequency, this set
	// does not depend on the corpus, so frequent topic words stay content words.
	std::shared_ptr<const std::unordered_set<WordIndex>> syntacticTokenSet() const
	{
		static const std::unordered_set<std::string> closedClass = {"a", "an", "the", "and", "or", "but", "nor", "of", "in", "on",
			"at", "to", "for", "from", "by", "with", "without", "into", "onto", "over", "under", "about", "as", "than", "then",
			"that", "this", "these", "those", "it", "its", "is", "are", "was", "were", "be", "been", "being", "am", "do", "does",
			"did", "has", "have", "had", "not", "no", "so", "if", "while", "because", "which", "who", "whom", "whose", "what",
			"when", "where", "why", "how", "i", "you", "he", "she", "we", "they", "me", "him", "her", "us", "them", "my", "your",
			"his", "our", "their", "there", "here", "also", "very", "can", "could", "will", "would", "shall", "should", "may",
			"might", "must", "s", "'s", "up", "out", "off", "such", "all", "any", "each", "both", "some", "other"};
		auto result = std::make_shared<std::unordered_set<WordIndex>>();
		for(std::size_t w = 1; w < wc.getWords().size(); ++w)
		{
			const std::string &word = wc[WordIndex(w)];
			if(word.empty())continue;
			const bool punctuation = std::all_of(word.begin(), word.end(), [](unsigned char c){ return std::ispunct(c) != 0; });
			std::string lower = word;
			std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c){ return std::tolower(c); });
			if(punctuation || closedClass.count(lower))result->insert(WordIndex(w));
		}
		return result;
	}

	// Words that occur in more than the given share of the documents
	std::shared_ptr<const std::unordered_set<WordIndex>> stopwordsByDocumentFrequency(double share) const
	{
		auto result = std::make_shared<std::unordered_set<WordIndex>>();
		const double limit = share * static_cast<double>(documents.size());
		for(const auto &[word, docs] : wordDocuments)
		{
			if(static_cast<double>(docs.size()) > limit)result->insert(WordIndex(word));
		}
		return result;
	}

	// Concept vector of every word: the clusters of level >= 2 that contain the word, weighted with its share of the cluster content
	std::shared_ptr<const std::vector<BrainLevel::SparseVector>> conceptVectors() const
	{
		auto vectors = std::make_shared<std::vector<BrainLevel::SparseVector>>(wc.getWords().size());
		std::uint32_t dimension = 0;
		for(std::size_t l = 1; l < levels.size(); ++l)
		{
			for(ClusterIndex c : levels[l].getAllClusters())
			{
				const auto &content = cc[c]->getContent();
				double total = 0;
				for(const ConnectedWord &cw : content)total += cw.frequency * cw.percentage;
				for(const ConnectedWord &cw : content)
				{
					if(total > 0 && cw.word.id < vectors->size())(*vectors)[cw.word.id].push_back({dimension, static_cast<float>(cw.frequency * cw.percentage / total)});
				}
				++dimension;
			}
		}
		for(auto &v : *vectors)
		{
			double norm = 0;
			for(auto &e : v)norm += static_cast<double>(e.second) * e.second;
			norm = std::sqrt(norm);
			for(auto &e : v)e.second = norm > 0 ? static_cast<float>(e.second / norm) : 0.0f;
		}
		Logger::WRITE_TO_LOG(Logger::Info, "Concept vectors: ",dimension," dimensions (clusters of level >= 2)");
		return vectors;
	}

	BrainLevel::DreamPassOptions passOptions() const
	{
		BrainLevel::DreamPassOptions p = dreamOptions.pass;
		p.crossSourceOnly = p.crossSourceOnly || dreamOptions.crossSourceOnly;
		// the one big pass over the whole corpus needs it to fit into memory; the original dreaming after every
		// paragraph does not, and stays exactly the original algorithm
		p.releaseIntermediateClusters = p.releaseIntermediateClusters || dreamOptions.deferred;
		return p;
	}

	void setDreamOptions(const DreamOptions &options)
	{
		dreamOptions = options;
	}

	const DreamOptions& getDreamOptions() const
	{
		return dreamOptions;
	}

	// Dreams over everything that was collected with DreamOptions::deferred.
	// Level 0 clusters whose word pair was seen in fewer than minPairSources sources are dropped first:
	// they describe one single text and cannot become a cross-document concept.
	void dreamDeferred()
	{
		if(collectsLazily())
		{
			// pass 2: level 0 clusters only for the pairs that pass the source filter
			const std::unordered_set<std::uint64_t> kept = pairsFromSources(dreamOptions.minPairSources);
			const std::function<bool(WordIndex, WordIndex)> filter = [&kept](WordIndex a, WordIndex b)
			{
				return a < b ? kept.count(pairKey(a.id, b.id)) > 0 : kept.count(pairKey(b.id, a.id)) > 0;
			};
			for(const Document &d : documents)
			{
				std::vector<WordIndex> indices;
				indices.reserve(d.length);
				for(std::uint64_t i = d.offset; i < d.offset + d.length; ++i)indices.push_back(WordIndex(documentTokens[i]));
				createClusters(indices, d.source, 14, 1000, &filter);
			}
		}

		if(dreamOptions.syntacticWeight >= 0)
		{
			dreamOptions.pass.syntacticTokens = syntacticTokenSet();
			dreamOptions.pass.syntacticWeight = static_cast<float>(dreamOptions.syntacticWeight);
			Logger::WRITE_TO_LOG(Logger::Info, "Syntactic tokens weighted with ",dreamOptions.syntacticWeight,": ",dreamOptions.pass.syntacticTokens->size()," words");
		}
		if(dreamOptions.stopwordDocumentFrequency > 0)
		{
			dreamOptions.pass.stopwords = stopwordsByDocumentFrequency(dreamOptions.stopwordDocumentFrequency);
			Logger::WRITE_TO_LOG(Logger::Info, "Stopwords by document frequency > ",dreamOptions.stopwordDocumentFrequency,": ",dreamOptions.pass.stopwords->size()," words");
		}
		if(dreamOptions.minPairSources > 1)
		{
			std::vector<ClusterIndex> kept;
			for(ClusterIndex c : levels[0].getAllClusters())
			{
				if(cc[c]->getSources().size() >= dreamOptions.minPairSources)kept.push_back(c);
			}
			Logger::WRITE_TO_LOG(Logger::Info, "Deferred dreaming: ",kept.size()," of ",levels[0].getAllClusters().size()," level 0 clusters come from at least ",dreamOptions.minPairSources," sources");
			levels[0].setClusters(kept, cc);
		}

		if(!dreamOptions.twoStage)
		{
			dream();
			return;
		}

		// stage 1
		const std::vector<ClusterIndex> levelZero = levels[0].getAllClusters();
		dream();

		// stage 2: describe the words by the concepts of stage 1, then dream again from level 0
		dreamOptions.pass.wordVectors = conceptVectors();
		for(std::size_t l = 1; l < levels.size(); ++l)levels[l].setClusters({}, cc);
		levels[0].setClusters(levelZero, cc);
		if(!getenv("WHAI_NO_STAGE_CLEANUP"))cleanup(); // the stage 1 clusters are only needed through the concept vectors: free them before stage 2
		Logger::WRITE_TO_LOG(Logger::Info, "Stage 2: dreaming again over ",levels[0].getAllClusters().size()," level 0 clusters with concept vectors");
		dream();
		dreamOptions.pass.wordVectors.reset();
	}

	WordIndex getWordIndex(const std::string &token)
	{
		return wc.getIndex(token);
	}

	std::vector<WordIndex> getWordIndices(const std::vector<std::string> &tokens)
	{
		return wc.getIndices(tokens);
	}

	SourceIndex getSourceIndex(const std::string &source)
	{
		return sc.getIndex(source);
	}

	const WordContainer& getWc() const
	{
		return wc;
	}

	const ClusterContainer& getCc() const
	{
		return cc;
	}

	const SourceContainer& getSc() const
	{
		return sc;
	}

	// How often a word was seen during training (unigram prior for generation)
	double getWordFrequency(WordIndex word) const
	{
		return word.id < wordFrequencies.size() ? static_cast<double>(wordFrequencies[word.id]) : 0.0;
	}

	double getTotalWordFrequency() const
	{
		return static_cast<double>(totalWordFrequency);
	}

	const std::vector<BrainLevel>& getBrainLevels() const
	{
		return levels;
	}

	// Exact adjacent word pair counts: word -> (next word -> count). Sentence boundaries are not special-cased,
	// punctuation tokens are words like any other.
	const std::unordered_map<std::size_t, std::unordered_map<std::size_t, std::uint32_t>>& getWordBigrams() const
	{
		return wordBigrams;
	}

	// Distance weighted co-occurrence counts inside a window of +-cooccurrenceWindow words: word -> (context word -> weight).
	// Symmetric. This is the raw material of the word vector space (see vectorspace.hpp).
	const std::unordered_map<std::size_t, std::unordered_map<std::size_t, float>>& getCooccurrences() const
	{
		return cooccurrence;
	}

	static constexpr std::size_t cooccurrenceWindow = 5;

	static std::uint64_t pairKey(std::size_t w1, std::size_t w2)
	{
		return (static_cast<std::uint64_t>(w1) << 32) | static_cast<std::uint64_t>(w2);
	}

	// Exact trigram counts: pairKey(word1, word2) -> (next word -> count)
	const std::unordered_map<std::uint64_t, std::unordered_map<std::size_t, std::uint32_t>>& getWordTrigrams() const
	{
		return wordTrigrams;
	}

	// Every training call (usually one paragraph) is one document. Documents are the units of topic retrieval
	// and of provenance: "this word was boosted because of document X from source Y".
	struct Document
	{
		Document() :
			source(),
			length(0),
			offset(0)
		{}

		Document(SourceIndex s, std::uint32_t l, std::uint64_t o) :
			source(s),
			length(l),
			offset(o)
		{}

		SourceIndex source;
		std::uint32_t length;
		std::uint64_t offset; // position of the first token in getDocumentTokens()
	};

	// The token sequences of all documents, concatenated (word ids)
	const std::vector<std::uint32_t>& getDocumentTokens() const
	{
		return documentTokens;
	}

	const std::vector<Document>& getDocuments() const
	{
		return documents;
	}

	// word -> (document id, count), document ids ascending
	const std::unordered_map<std::size_t, std::vector<std::pair<std::uint32_t, std::uint32_t>>>& getWordDocuments() const
	{
		return wordDocuments;
	}

	// Updates only the exact statistics (word counts, bigrams, co-occurrences, documents) and skips cluster creation
	// and dreaming. Fast, used for experiments with the vector space and for tests.
	void trainStatistics(const std::string &text, const std::string &source = "statistics")
	{
		std::vector<WordIndex> indices = wc.getIndices(tokenizeText(text));
		updateStatistics(indices, sc.getIndex(source));
	}

	void createClusters(const std::vector<WordIndex> &wordIndices, SourceIndex source, std::size_t attentionWindowSize=14, std::size_t chunkSize=1000,
		const std::function<bool(WordIndex, WordIndex)> *pairFilter = nullptr)
	{
		for(std::size_t i = 0; i < wordIndices.size(); i += chunkSize)
		{
			std::size_t startOffset = (i == 0) ? 0 : (attentionWindowSize / 2);
			auto startIt = wordIndices.begin() + i - startOffset;
			auto endIt = wordIndices.begin() + std::min(i + chunkSize, wordIndices.size());
			
			std::vector<WordIndex> subset(startIt, endIt);

			levels[0].createClusters(subset, source, attentionWindowSize, cc, wc, pairFilter, dreamOptions.storeClusterSuccessors);

			if(wordIndices.size() > chunkSize && !dreamOptions.deferred)
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "Short nap after ",chunkSize," chunks...");
				dream();
			}
		}
	}

	void dream()
	{
		for(std::size_t i = 0; i < levels.size() - 1; ++i)
		{
			Logger::WRITE_TO_LOG(Logger::Debug, "Brain level ",(i+1)," is dreaming...");
			bool isLevel0 = (i == 0);
			const std::vector<ClusterIndex> abstractedClusters = levels[i].dream(isLevel0, wc, cc, passOptions());

			levels[i + 1].insertClusters(abstractedClusters, cc);
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "Brain level ",levels.size()," is dreaming...");
		const std::vector<ClusterIndex> abstractedClusters = levels[levels.size() - 1].dream(false, wc, cc, passOptions());
		levels[levels.size() - 1].insertClusters(abstractedClusters, cc);

		Logger::WRITE_TO_LOG(Logger::Debug, "Brain finished dreaming.");

		for(std::size_t i = 0; i < levels.size(); ++i)
		{
			Logger::WRITE_TO_LOG(Logger::Debug, "Level ",i+1,": ",levels[i].getAllClusters().size()," clusters");
		}

		// Only clear Level 0 if higher levels have absorbed the knowledge
		if(levels.size() > 1)
		{
			bool hasHigherLevelClusters = false;
			for(std::size_t i = 1; i < levels.size(); ++i)
			{
				if(!levels[i].getAllClusters().empty())
				{
					hasHigherLevelClusters = true;
					break;
				}
			}

			if(hasHigherLevelClusters)
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "Clearing Level 0 (knowledge migrated to higher levels)");
				levels[0].clearClusters(cc);
			}
			else
			{
				Logger::WRITE_TO_LOG(Logger::Debug, "Keeping Level 0 (higher levels still empty)");
			}
		}
	}

	std::vector<WordVectorComponent> createVectorForWord(WordIndex word) const
	{
		// Use the highest non-empty level
		for(int l = levels.size() - 1; l >= 0; --l)
		{
			if(!levels[l].getAllClusters().empty())
			{
				return levels[l].createVectorForWord(word, cc);
			}
		}
		// Fallback: empty vector
		return std::vector<WordVectorComponent>();
	}

	std::map<WordIndex,double> getNextVotes(WordIndex currentWordIdx, std::vector<std::vector<WordVectorComponent>> &activations) const
	{
		std::map<WordIndex,double> totalVotes;

		for(int l = levels.size() - 1; l >= 0; --l)
		{
			std::vector<WordVectorComponent> activation = levels[l].createVectorForWord(currentWordIdx, cc);

			if(activations[l].size() != activation.size())
			{
				activations[l] = activation;
			}
			else
			{
				for(std::size_t i = 0; i < activation.size(); ++i)
				{
					activations[l][i].length = (activations[l][i].length * 0.8) + activation[i].length;
				}
			}

			std::map<WordIndex, double> levelVotes = levels[l].predictNext(currentWordIdx, activations[l], cc);

			if (!levelVotes.empty())
			{
				double levelWeight = std::pow(2.0, l); 
				
				for(auto const& [nextWord, weight] : levelVotes)
				{
					totalVotes[nextWord] += weight * levelWeight;
				}
			}
		}

		return totalVotes;
	}

	std::string generate(std::string seed, std::size_t length) const
	{
		WordIndex currentWordIdx = wc.getExistingIndex(seed);
		if(currentWordIdx == wc.getEmptyWordIndex())return "Seed unknown: " + seed;

		std::string output = seed;
		std::vector<std::vector<WordVectorComponent>> activations(levels.size());
		std::vector<WordIndex> recentWords;

		for(std::size_t i = 0; i < length; ++i)
		{
			std::map<WordIndex,double> totalVotes = getNextVotes(currentWordIdx, activations);
			if(totalVotes.empty())break;

			// Repetition penalty: scale down recently seen words.
			// Punctuation tokens (single non-alpha chars) are excluded from the
			// recent-words window so they don't absorb penalty budget.
			for(std::size_t ri = 0; ri < recentWords.size(); ++ri)
			{
				WordIndex recent = recentWords[ri];
				if(totalVotes.count(recent) > 0)
				{
					// Stronger penalty for the most recent words
					double penalty = 0.05 + 0.05 * (static_cast<double>(ri) / recentWords.size());
					totalVotes[recent] *= penalty;
				}
			}

			currentWordIdx = getBestWord(totalVotes);
			if(currentWordIdx == wc.getEmptyWordIndex())break;
			
			output += " " + wc[currentWordIdx];

			// Only track content words in the recency window (skip punctuation)
			const std::string &nextWordStr = wc[currentWordIdx];
			bool isPunct = (nextWordStr.size() == 1 && !std::isalnum(static_cast<unsigned char>(nextWordStr[0])));
			if(!isPunct)
			{
				recentWords.push_back(currentWordIdx);
				if(recentWords.size() > 10)recentWords.erase(recentWords.begin());
			}
		}

		return output;
	}

	WordIndex getBestWord(const std::map<WordIndex, double> &totalVotes) const
	{
		if(totalVotes.empty())return wc.getEmptyWordIndex();

		double totalWeight = 0;
		for(auto const& [_, weight] : totalVotes)totalWeight += weight;

		double randomValue = (double)rand() / RAND_MAX * totalWeight;
		double currentSum = 0;

		for(auto const& [word, weight] : totalVotes)
		{
			currentSum += weight;
			if(currentSum >= randomValue)return word;
		}
		return totalVotes.begin()->first;
	}

	void train(const std::string &text, const std::string &source)
	{
		auto startTime = std::chrono::steady_clock::now();

		std::vector<std::string> tokens = tokenizeText(text);
		Logger::WRITE_TO_LOG(Logger::Debug, tokens.size()," tokens");

		std::vector<WordIndex> indices = wc.getIndices(tokens);
		SourceIndex sourceIndex = sc.getIndex(source);

		updateStatistics(indices, sourceIndex);

		if(!collectsLazily())createClusters(indices, sourceIndex);

		if(!dreamOptions.deferred)dream();

		auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime).count();
		float wps = (tokens.size() * 1000.0f) / elapsedMs;
		Logger::setKPI("Words/sec", wps);

		const std::vector<ClusterIndex> &highestLevelClusters = levels[levels.size()-1].getAllClusters();

		for(std::size_t i = 1; i < levels.size(); ++i)
		{
			Logger::setKPICounter(std::to_string(i+1) + "-Clusters", levels[i].getAllClusters().size());
		}

		Logger::WRITE_TO_LOG(Logger::Info, "Training finished. All highest level clusters: ",highestLevelClusters.size());
		//for(ClusterIndex cluster : highestLevelClusters)Logger::WRITE_TO_LOG(Logger::Info, " - ",cc[cluster]->to_string(wc));
	}

	std::vector<BrainLevel>& getBrainLevels()
	{
		return levels;
	}

	void cleanup()
	{
		std::vector<std::shared_ptr<Cluster>> &allClusters = cc.getClusters();

		std::vector<bool> isAlive(allClusters.size(), false);

		for(const BrainLevel &level : levels)
		{
			for(ClusterIndex idx : level.getAllClusters())
			{
				isAlive[idx.id] = true;
			}
		}

		std::unordered_map<ClusterIndex, ClusterIndex> replacements;
		std::size_t backCounter = allClusters.size() - 1;
		
		for(std::size_t i = 0; i < allClusters.size() && i < backCounter; ++i)
		{
			if(!isAlive[i])
			{
				while(backCounter > i && !isAlive[backCounter])
				{
					--backCounter;
				}
				
				if(backCounter > i)
				{
					std::swap(allClusters[i], allClusters[backCounter]);
					replacements[ClusterIndex(backCounter)] = ClusterIndex(i);
					isAlive[i] = true;
					isAlive[backCounter] = false;
					--backCounter;
				}
			}
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "Starting cleanup: ", replacements.size(), " clusters moved.");

		for(BrainLevel &level : levels)
		{
			level.cleanup(replacements, cc);
		}

		while(!allClusters.empty() && !isAlive.back())
		{
			allClusters.pop_back();
			isAlive.pop_back();
		}
	}

	void save(std::ostream &out)
	{
		const char magic[4] = {'B', 'R', 'N', '7'};
		out.write(magic, 4);

		std::uint64_t numWords = wc.getWords().size();
		out.write(reinterpret_cast<const char*>(&numWords), sizeof(numWords));
		for(const std::string &w : wc.getWords())
		{
			std::uint64_t num_chars = w.size();
			std::uint64_t byte_size = num_chars * sizeof(char);
			out.write(reinterpret_cast<const char*>(&num_chars), sizeof(num_chars));
			out.write(reinterpret_cast<const char*>(w.data()), byte_size);
		}

		std::uint64_t numFreq = wordFrequencies.size();
		out.write(reinterpret_cast<const char*>(&numFreq), sizeof(numFreq));
		out.write(reinterpret_cast<const char*>(wordFrequencies.data()), numFreq * sizeof(std::uint64_t));
		out.write(reinterpret_cast<const char*>(&totalWordFrequency), sizeof(totalWordFrequency));

		std::uint64_t numBigramWords = wordBigrams.size();
		out.write(reinterpret_cast<const char*>(&numBigramWords), sizeof(numBigramWords));
		for(const auto &[word, successors] : wordBigrams)
		{
			std::uint64_t w = word;
			std::uint64_t n = successors.size();
			out.write(reinterpret_cast<const char*>(&w), sizeof(w));
			out.write(reinterpret_cast<const char*>(&n), sizeof(n));
			for(const auto &[next, count] : successors)
			{
				std::uint64_t nx = next;
				out.write(reinterpret_cast<const char*>(&nx), sizeof(nx));
				out.write(reinterpret_cast<const char*>(&count), sizeof(count));
			}
		}

		std::uint64_t numCoWords = cooccurrence.size();
		out.write(reinterpret_cast<const char*>(&numCoWords), sizeof(numCoWords));
		for(const auto &[word, contexts] : cooccurrence)
		{
			std::uint64_t w = word;
			std::uint64_t n = contexts.size();
			out.write(reinterpret_cast<const char*>(&w), sizeof(w));
			out.write(reinterpret_cast<const char*>(&n), sizeof(n));
			for(const auto &[ctx, weight] : contexts)
			{
				std::uint64_t cx = ctx;
				out.write(reinterpret_cast<const char*>(&cx), sizeof(cx));
				out.write(reinterpret_cast<const char*>(&weight), sizeof(weight));
			}
		}

		std::uint64_t numTrigramKeys = wordTrigrams.size();
		out.write(reinterpret_cast<const char*>(&numTrigramKeys), sizeof(numTrigramKeys));
		for(const auto &[key, successors] : wordTrigrams)
		{
			std::uint64_t n = successors.size();
			out.write(reinterpret_cast<const char*>(&key), sizeof(key));
			out.write(reinterpret_cast<const char*>(&n), sizeof(n));
			for(const auto &[next, count] : successors)
			{
				std::uint64_t nx = next;
				out.write(reinterpret_cast<const char*>(&nx), sizeof(nx));
				out.write(reinterpret_cast<const char*>(&count), sizeof(count));
			}
		}

		std::uint64_t numDocuments = documents.size();
		out.write(reinterpret_cast<const char*>(&numDocuments), sizeof(numDocuments));
		for(const Document &d : documents)
		{
			std::uint64_t s = d.source.id;
			out.write(reinterpret_cast<const char*>(&s), sizeof(s));
			out.write(reinterpret_cast<const char*>(&d.length), sizeof(d.length));
			out.write(reinterpret_cast<const char*>(&d.offset), sizeof(d.offset));
		}
		std::uint64_t numTokens = documentTokens.size();
		out.write(reinterpret_cast<const char*>(&numTokens), sizeof(numTokens));
		out.write(reinterpret_cast<const char*>(documentTokens.data()), numTokens * sizeof(std::uint32_t));
		std::uint64_t numWordDocs = wordDocuments.size();
		out.write(reinterpret_cast<const char*>(&numWordDocs), sizeof(numWordDocs));
		for(const auto &[word, docs] : wordDocuments)
		{
			std::uint64_t w = word;
			std::uint64_t n = docs.size();
			out.write(reinterpret_cast<const char*>(&w), sizeof(w));
			out.write(reinterpret_cast<const char*>(&n), sizeof(n));
			out.write(reinterpret_cast<const char*>(docs.data()), n * sizeof(std::pair<std::uint32_t, std::uint32_t>));
		}

		std::uint64_t numSources = sc.getSources().size();
		out.write(reinterpret_cast<const char*>(&numSources), sizeof(numSources));
		for(const std::string &w : sc.getSources())
		{
			std::uint64_t num_chars = w.size();
			std::uint64_t byte_size = num_chars * sizeof(char);
			out.write(reinterpret_cast<const char*>(&num_chars), sizeof(num_chars));
			out.write(reinterpret_cast<const char*>(w.data()), byte_size);
		}
		
		std::uint64_t totalClusters = cc.getClusters().size();
		out.write(reinterpret_cast<const char*>(&totalClusters), sizeof(totalClusters));

		for(std::shared_ptr<Cluster> cluster : cc.getClusters())
		{
			cluster->save(out);
		}

		std::uint64_t numLevels = levels.size();
		out.write(reinterpret_cast<const char*>(&numLevels), sizeof(numLevels));

		for(const auto& level : levels)
		{
			level.save(out);
		}

		Logger::WRITE_TO_LOG(Logger::Info, "Brain successfully saved");
	}

	bool load(std::istream &in)
	{
		char magic[4];
		in.read(magic, 4);
		if(magic[0] != 'B' || magic[1] != 'R' || magic[2] != 'N' || magic[3] != '7') {
			Logger::WRITE_TO_LOG(Logger::Error, "Invalid file format!");
			return false;
		}

		std::uint64_t numWords;
		in.read(reinterpret_cast<char*>(&numWords), sizeof(numWords));
		wc.clear();
		for(std::uint64_t i = 0; i < numWords; ++i)
		{
			std::uint64_t len;
			in.read(reinterpret_cast<char*>(&len), sizeof(len));
			std::string w;
			w.resize(len);
			in.read(reinterpret_cast<char*>(&w[0]), len * sizeof(char));
			if(i == 0 && w.empty())continue; // index 0 is the empty word, WordContainer::clear() already created it
			wc.add(w);
		}

		std::uint64_t numFreq;
		in.read(reinterpret_cast<char*>(&numFreq), sizeof(numFreq));
		wordFrequencies.assign(numFreq, 0);
		in.read(reinterpret_cast<char*>(wordFrequencies.data()), numFreq * sizeof(std::uint64_t));
		in.read(reinterpret_cast<char*>(&totalWordFrequency), sizeof(totalWordFrequency));

		std::uint64_t numBigramWords;
		in.read(reinterpret_cast<char*>(&numBigramWords), sizeof(numBigramWords));
		wordBigrams.clear();
		for(std::uint64_t i = 0; i < numBigramWords; ++i)
		{
			std::uint64_t w, n;
			in.read(reinterpret_cast<char*>(&w), sizeof(w));
			in.read(reinterpret_cast<char*>(&n), sizeof(n));
			auto &successors = wordBigrams[w];
			for(std::uint64_t j = 0; j < n; ++j)
			{
				std::uint64_t nx;
				std::uint32_t count;
				in.read(reinterpret_cast<char*>(&nx), sizeof(nx));
				in.read(reinterpret_cast<char*>(&count), sizeof(count));
				successors[nx] = count;
			}
		}

		std::uint64_t numCoWords;
		in.read(reinterpret_cast<char*>(&numCoWords), sizeof(numCoWords));
		cooccurrence.clear();
		for(std::uint64_t i = 0; i < numCoWords; ++i)
		{
			std::uint64_t w, n;
			in.read(reinterpret_cast<char*>(&w), sizeof(w));
			in.read(reinterpret_cast<char*>(&n), sizeof(n));
			auto &contexts = cooccurrence[w];
			for(std::uint64_t j = 0; j < n; ++j)
			{
				std::uint64_t cx;
				float weight;
				in.read(reinterpret_cast<char*>(&cx), sizeof(cx));
				in.read(reinterpret_cast<char*>(&weight), sizeof(weight));
				contexts[cx] = weight;
			}
		}

		std::uint64_t numTrigramKeys;
		in.read(reinterpret_cast<char*>(&numTrigramKeys), sizeof(numTrigramKeys));
		wordTrigrams.clear();
		for(std::uint64_t i = 0; i < numTrigramKeys; ++i)
		{
			std::uint64_t key, n;
			in.read(reinterpret_cast<char*>(&key), sizeof(key));
			in.read(reinterpret_cast<char*>(&n), sizeof(n));
			auto &successors = wordTrigrams[key];
			for(std::uint64_t j = 0; j < n; ++j)
			{
				std::uint64_t nx;
				std::uint32_t count;
				in.read(reinterpret_cast<char*>(&nx), sizeof(nx));
				in.read(reinterpret_cast<char*>(&count), sizeof(count));
				successors[nx] = count;
			}
		}

		std::uint64_t numDocuments;
		in.read(reinterpret_cast<char*>(&numDocuments), sizeof(numDocuments));
		documents.assign(numDocuments, Document());
		for(Document &d : documents)
		{
			std::uint64_t s;
			in.read(reinterpret_cast<char*>(&s), sizeof(s));
			in.read(reinterpret_cast<char*>(&d.length), sizeof(d.length));
			in.read(reinterpret_cast<char*>(&d.offset), sizeof(d.offset));
			d.source = SourceIndex(s);
		}
		std::uint64_t numTokens;
		in.read(reinterpret_cast<char*>(&numTokens), sizeof(numTokens));
		documentTokens.assign(numTokens, 0);
		in.read(reinterpret_cast<char*>(documentTokens.data()), numTokens * sizeof(std::uint32_t));
		std::uint64_t numWordDocs;
		in.read(reinterpret_cast<char*>(&numWordDocs), sizeof(numWordDocs));
		wordDocuments.clear();
		for(std::uint64_t i = 0; i < numWordDocs; ++i)
		{
			std::uint64_t w, n;
			in.read(reinterpret_cast<char*>(&w), sizeof(w));
			in.read(reinterpret_cast<char*>(&n), sizeof(n));
			auto &docs = wordDocuments[w];
			docs.resize(n);
			in.read(reinterpret_cast<char*>(docs.data()), n * sizeof(std::pair<std::uint32_t, std::uint32_t>));
		}

		std::uint64_t numSources;
		in.read(reinterpret_cast<char*>(&numSources), sizeof(numSources));
		sc.clear();
		for(std::uint64_t i = 0; i < numSources; ++i)
		{
			std::uint64_t len;
			in.read(reinterpret_cast<char*>(&len), sizeof(len));
			std::string w;
			w.resize(len);
			in.read(reinterpret_cast<char*>(&w[0]), len * sizeof(char));
			if(i == 0 && w.empty())continue; // index 0 is the empty source, SourceContainer::clear() already created it
			sc.add(w);
		}

		std::uint64_t totalClusters;
		in.read(reinterpret_cast<char*>(&totalClusters), sizeof(totalClusters));
		std::vector<std::shared_ptr<Cluster>> allClusters;
		allClusters.reserve(totalClusters);
		for(std::uint64_t i = 0; i < totalClusters; ++i)
		{
			allClusters.push_back(std::make_shared<Cluster>());
		}

		cc.setClusters(allClusters);

		for(std::uint64_t i = 0; i < totalClusters; ++i)
		{
			allClusters[i]->load(in);
		}

		std::uint64_t numLevels;
		in.read(reinterpret_cast<char*>(&numLevels), sizeof(numLevels));
		levels.clear();
		levels.resize(numLevels);

		for(std::uint64_t l = 0; l < numLevels; ++l)
		{
			levels[l].load(in, cc);
		}

		Logger::WRITE_TO_LOG(Logger::Info, "Brain successfully loaded, ",numWords," words, ",numSources," sources, ",totalClusters," clusters");
		return true;
	}

private:
	void updateStatistics(const std::vector<WordIndex> &indices, SourceIndex source)
	{
		if(!indices.empty())
		{
			std::uint32_t doc = static_cast<std::uint32_t>(documents.size());
			documents.push_back({source, static_cast<std::uint32_t>(indices.size()), documentTokens.size()});
			for(WordIndex w : indices)documentTokens.push_back(static_cast<std::uint32_t>(w.id));
			std::unordered_map<std::size_t, std::uint32_t> counts;
			for(WordIndex w : indices)++counts[w.id];
			for(const auto &[w, n] : counts)wordDocuments[w].push_back({doc, n});
		}

		for(WordIndex w : indices)
		{
			if(wordFrequencies.size() <= w.id)wordFrequencies.resize(wc.getWords().size() + 1, 0);
			++wordFrequencies[w.id];
			++totalWordFrequency;
		}
		updateBigramsAndCooccurrences(indices);
	}

	void updateBigramsAndCooccurrences(const std::vector<WordIndex> &indices)
	{
		for(std::size_t i = 1; i < indices.size(); ++i)
		{
			++wordBigrams[indices[i-1].id][indices[i].id];
		}
		for(std::size_t i = 2; i < indices.size(); ++i)
		{
			++wordTrigrams[pairKey(indices[i-2].id, indices[i-1].id)][indices[i].id];
		}

		for(std::size_t i = 0; i < indices.size(); ++i)
		{
			for(std::size_t d = 1; d <= cooccurrenceWindow && i + d < indices.size(); ++d)
			{
				float weight = 1.0f / static_cast<float>(d);
				cooccurrence[indices[i].id][indices[i + d].id] += weight;
				cooccurrence[indices[i + d].id][indices[i].id] += weight;
			}
		}
	}

	WordContainer wc;
	ClusterContainer cc;
	SourceContainer sc;
	std::vector<BrainLevel> levels;
	std::vector<std::uint64_t> wordFrequencies;
	std::uint64_t totalWordFrequency = 0;
	std::unordered_map<std::size_t, std::unordered_map<std::size_t, std::uint32_t>> wordBigrams;
	std::unordered_map<std::size_t, std::unordered_map<std::size_t, float>> cooccurrence;
	std::vector<Document> documents;
	std::unordered_map<std::size_t, std::vector<std::pair<std::uint32_t, std::uint32_t>>> wordDocuments;
	std::unordered_map<std::uint64_t, std::unordered_map<std::size_t, std::uint32_t>> wordTrigrams;
	std::vector<std::uint32_t> documentTokens;
	DreamOptions dreamOptions;

}; //end class Brain