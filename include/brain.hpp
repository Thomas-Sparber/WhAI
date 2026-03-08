#pragma once

#include <brainlevel.hpp>
#include <clustercontainer.hpp>
#include <logger.hpp>
#include <texttokenizer.hpp>
#include <wordcontainer.hpp>

#include <cstdint>
#include <vector>

class Brain
{

public:
	Brain(std::size_t levels) :
		wc(),
		cc(),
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

	const WordContainer& getWc() const
	{
		return wc;
	}

	const ClusterContainer& getCc() const
	{
		return cc;
	}

	std::vector<ClusterIndex> createClusters(const std::vector<WordIndex> &wordIndices)
	{
		return levels[0].createClusters(wordIndices, cc);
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
		levels[levels.size() - 1].setClusters(abstractedClusters, cc);

		Logger::WRITE_TO_LOG(Logger::Debug, "Brain finished dreaming. Level 1: ",levels[0].getAllClusters().size()," clusters, Level ",levels.size(),": ",levels[levels.size()-1].getAllClusters().size()," clusters");

		levels[0].cleanupClusters(cc);
	}

	std::vector<WordVectorComponent> createVectorForWord(WordIndex word) const
	{
		return levels[levels.size() - 1].createVectorForWord(word, cc);
	}

	void train(const std::string &text, size_t batchSize = 20)
	{
		const std::vector<std::string> &sentences = TextTokenizer::tokenizeSentence(text);
		for(size_t i = 0; i < sentences.size(); ++i)
		{
			std::vector<std::string> tokens = TextTokenizer::tokenize(sentences[i]);
			std::vector<WordIndex> indices = wc.getIndices(tokens);
			createClusters(indices);

			if((i + 1) % batchSize == 0)
			{
				Logger::WRITE_TO_LOG(Logger::Info, "Short nap after ", i + 1, " sentences...");
				dream(); 
			}
		}

		dream();

		const std::vector<ClusterIndex> &highestLevelClusters = levels[levels.size()-1].getAllClusters();

		Logger::WRITE_TO_LOG(Logger::Info, "Training finished. All highest level clusters: ",highestLevelClusters.size());
		for(ClusterIndex cluster : highestLevelClusters)Logger::WRITE_TO_LOG(Logger::Info, " - ",cc[cluster]->to_string(wc, cc));
	}

	std::vector<BrainLevel>& getBrainLevels()
	{
		return levels;
	}

	void save(std::ostream &out) const
	{
		const char magic[4] = {'B', 'R', 'N', '1'};
		out.write(magic, 4);

		std::uint64_t numWords = wc.getWords().size();
		out.write(reinterpret_cast<const char*>(&numWords), sizeof(numWords));
		for(const std::string& w : wc.getWords())
		{
			std::uint64_t len = w.size();
			out.write(reinterpret_cast<const char*>(&len), sizeof(len));
			out.write(w.data(), len);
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
			std::string w(len, '\0');
			in.read(&w[0], len);
			wc.add(w);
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
			allClusters[i]->load(in, cc);
		}

		std::uint64_t numLevels;
		in.read(reinterpret_cast<char*>(&numLevels), sizeof(numLevels));
		levels.clear();
		levels.resize(numLevels);

		for(std::uint64_t l = 0; l < numLevels; ++l)
		{
			levels[l].load(in, cc);
		}

		Logger::WRITE_TO_LOG(Logger::Info, "Brain successfully loaded");
		return true;
	}

private:
	WordContainer wc;
	ClusterContainer cc;
	std::vector<BrainLevel> levels;

}; //end class Brain