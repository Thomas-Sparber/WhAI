#include <queue>
#include <mutex>
#include <condition_variable>
#include <string>

template <typename T>
class WorkQueue
{

public:
	WorkQueue(std::size_t s_maxSize=100) :
		maxSize(s_maxSize),
		queue(),
		mutex(),
		cond(),
		finished(false)
	{}

    void push(T item)
	{
        {
            std::unique_lock<std::mutex> lock(mutex);
			if(queue.size() >= maxSize)
			{
				cond.wait(lock, [this] { return queue.size() < maxSize || finished; });
			}

            queue.push(std::move(item));
        }
        cond.notify_one();
    }

    bool pop(T& item)
	{
		{
			std::unique_lock<std::mutex> lock(mutex);
			cond.wait(lock, [this] { return !queue.empty() || finished; });
			
			if(queue.empty()) return false;
			
			item = std::move(queue.front());
			queue.pop();
		}
		cond.notify_one();
        return true;
    }

    void setFinished()
	{
        {
            std::lock_guard<std::mutex> lock(mutex);
            finished = true;
        }
        cond.notify_all();
    }

private:
	std::size_t maxSize;
    std::queue<T> queue;
    std::mutex mutex;
    std::condition_variable cond;
    bool finished;

}; //end class WorkQueue