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
		levels(levels)
	{}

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

	void createClusters(const std::vector<WordIndex> &wordIndices, SourceIndex source, std::size_t attentionWindowSize=14, std::size_t chunkSize=1000)
	{
		for(std::size_t i = 0; i < wordIndices.size(); i += chunkSize)
		{
			std::size_t startOffset = (i == 0) ? 0 : (attentionWindowSize / 2);
			auto startIt = wordIndices.begin() + i - startOffset;
			auto endIt = wordIndices.begin() + std::min(i + chunkSize, wordIndices.size());
			
			std::vector<WordIndex> subset(startIt, endIt);

			levels[0].createClusters(subset, source, attentionWindowSize, cc, wc);

			if(wordIndices.size() > chunkSize)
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
			const std::vector<ClusterIndex> abstractedClusters = levels[i].dream(isLevel0, wc, cc);

			levels[i + 1].insertClusters(abstractedClusters, cc);
		}

		Logger::WRITE_TO_LOG(Logger::Debug, "Brain level ",levels.size()," is dreaming...");
		const std::vector<ClusterIndex> abstractedClusters = levels[levels.size() - 1].dream(false, wc, cc);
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

		createClusters(indices, sourceIndex);

		dream();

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
		const char magic[4] = {'B', 'R', 'N', '1'};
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
		if(magic[0] != 'B' || magic[1] != 'R' || magic[2] != 'N' || magic[3] != '1') {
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
			wc.add(w);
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
	WordContainer wc;
	ClusterContainer cc;
	SourceContainer sc;
	std::vector<BrainLevel> levels;

}; //end class Brain