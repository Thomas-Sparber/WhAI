#include <brain.hpp>

#include <sstream>

using std::shared_ptr;
using std::string;
using std::stringstream;
using std::vector;

int main(int /*argc*/, char */*args*/[])
{
	Brain brain1(1);

	vector<string> tokens = tokenizeText("a b c d");
	vector<WordIndex> indices = brain1.getWordIndices(tokens);
	SourceIndex sourceIndex = brain1.getSourceIndex("test");
	brain1.createClusters(indices, sourceIndex);

	stringstream ss;
	brain1.save(ss);

	Logger::WRITE_TO_LOG(Logger::Info, "Brain size: ",ss.str().size()," bytes");

	Brain brain2(1);
	brain2.load(ss);

	vector<shared_ptr<Cluster>> clusters1 = brain1.getCc().getClusters();
	vector<shared_ptr<Cluster>> clusters2 = brain2.getCc().getClusters();

	if(clusters1.size() != clusters2.size())
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",clusters1.size()," != ",clusters2.size());
		return 1;
	}

	for(size_t i = 0; i < clusters1.size(); ++i)
	{
		shared_ptr<Cluster> c1 = clusters1[i];
		shared_ptr<Cluster> c2 = clusters2[i];

		vector<WordIndex> references1 = c1->getReferences();
		vector<WordIndex> references2 = c2->getReferences();

		if(references1.size() != references2.size())
		{
			Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",references1.size()," != ",references2.size());
			return 1;
		}

		for(size_t w = 0; w < references1.size(); ++w)
		{
			if(references1[w] != references2[w])
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",references1[w]," != ",references2[w]);
				return 1;
			}
		}

		vector<ConnectedWord> content1 = c1->getContent();
		vector<ConnectedWord> content2 = c2->getContent();

		if(content1.size() != content2.size())
		{
			Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",content1.size()," != ",content2.size());
			return 1;
		}

		for(size_t w = 0; w < content1.size(); ++w)
		{
			if(content1[w].word != content2[w].word)
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",content1[w].word," != ",content2[w].word);
				return 1;
			}

			if(content1[w].frequency != content2[w].frequency)
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",content1[w].frequency," != ",content2[w].frequency);
				return 1;
			}
		}

		vector<NextWord> nextWords1 = c1->getNextWords();
		vector<NextWord> nextWords2 = c2->getNextWords();

		if(nextWords1.size() != nextWords2.size())
		{
			Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",nextWords1.size()," != ",nextWords2.size());
			return 1;
		}

		for(size_t w = 0; w < nextWords1.size(); ++w)
		{
			if(nextWords1[w].word != nextWords2[w].word)
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",nextWords1[w].word," != ",nextWords2[w].word);
				return 1;
			}

			if(nextWords1[w].nextWord != nextWords2[w].nextWord)
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",nextWords1[w].nextWord," != ",nextWords2[w].nextWord);
				return 1;
			}

			if(nextWords1[w].frequency != nextWords2[w].frequency)
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",nextWords1[w].frequency," != ",nextWords2[w].frequency);
				return 1;
			}
		}

		vector<Source> sources1 = c1->getSources();
		vector<Source> sources2 = c2->getSources();

		if(sources1.size() != sources2.size())
		{
			Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",sources1.size()," != ",sources2.size());
			return 1;
		}

		for(size_t w = 0; w < sources1.size(); ++w)
		{
			if(sources1[w].source != sources2[w].source)
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",sources1[w].source," != ",sources2[w].source);
				return 1;
			}

			if(sources1[w].frequency != sources2[w].frequency)
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",sources1[w].frequency," != ",sources2[w].frequency);
				return 1;
			}
		}
	}

	const std::vector<BrainLevel> levels1 = brain1.getBrainLevels();
	const std::vector<BrainLevel> levels2 = brain2.getBrainLevels();

	if(levels1.size() != levels2.size())
	{
		Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",levels1.size()," != ",levels2.size());
		return 1;
	}

	for(size_t i = 0; i < levels1.size(); ++i)
	{
		vector<ClusterIndex> levelClusters1 = levels1[i].getAllClusters();
		vector<ClusterIndex> levelClusters2 = levels2[i].getAllClusters();

		if(levelClusters1.size() != levelClusters2.size())
		{
			Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",levelClusters1.size()," != ",levelClusters2.size());
			return 1;
		}

		for(size_t w = 0; w < levelClusters1.size(); ++w)
		{
			if(levelClusters1[w] != levelClusters2[w])
			{
				Logger::WRITE_TO_LOG(Logger::Error, "Failed, ",levelClusters1[w]," != ",levelClusters2[w]);
				return 1;
			}
		}
	}

	Logger::WRITE_TO_LOG(Logger::Status, "Passed");

	return 0;
}