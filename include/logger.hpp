#pragma once

#include <chrono>
#include <iostream>
#include <map>
#include <mutex>
#include <string>
#include <sstream>
#include <thread>
#include <vector>

/**
  * This macro should be used for logging.
  * It automatically adds the filename and line
  * number and calls the right function.
 **/
#define WRITE_TO_LOG(a, ...) do_log(a, __FILE__, __LINE__, __VA_ARGS__)

/**
  * Logger provides functionalities to write to log files
  * and STDOUT. Logger also captures the filename and linenumber.
  * Logger is thread safe, allows to priorize logs over others.
 **/
namespace Logger
{

	/**
	  * MessageType is used to priorize a log message
	 **/
	enum MessageType
	{
		Debug = 1,
		Info = 2,
		Warning = 3,
		Error = 4,
		Status = 10,
		None = 99
	}; // end enum MessageType

	struct ThreadStatus
	{
		ThreadStatus() :
			description(),
			lastMessage(),
			lastWarning(),
			lastError(),
			file(),
			line(),
			lastTime()
		{}

		std::string description;
		std::string lastMessage;
		std::string lastWarning;
		std::string lastError;
		std::string file;
		int line;
		std::chrono::time_point<std::chrono::system_clock> lastTime;
	}; //end struct ThreadStatus

	/**
	  * Returns current log level
	 **/
	inline MessageType& getLogLevel()
	{
		static MessageType logLevel = MessageType::Debug;
		return logLevel;
	}

	/**
	  * Sets the log level. This means that messages
	  * with lower than the current log level are not
	  * written to the log stream.
	 **/
	inline void setLogLevel(MessageType logLevel)
	{
		MessageType &currentLevel = getLogLevel();
		currentLevel = logLevel;
	}

	/**
	  * Returns the stream where to log files are written to
	 **/
	inline std::ostream*& getLogStream()
	{
		static std::ostream *logStream = &std::cout;
		return logStream;
	}

	/**
	  * This function sets the stream where the logs are written to.
	 **/
	inline void setLogStream(std::ostream *stream)
	{
		getLogStream() = stream;
	}

	/**
	  * Returns the stream where to log files are written to
	 **/
	inline std::ostream*& getKPIStream()
	{
		static std::ostream *kpiStream = &std::cerr;
		return kpiStream;
	}

	/**
	  * This function sets the stream where the logs are written to.
	 **/
	inline void setKPIStream(std::ostream *stream)
	{
		getKPIStream() = stream;
	}

	inline std::mutex& getMessagesMutex()
	{
		static std::mutex messagesMutex;
		return messagesMutex;
	}

	inline std::map<std::thread::id, ThreadStatus>& getThreadStatus()
	{
		static std::map<std::thread::id, ThreadStatus> threadStatus;
		return threadStatus;
	}

	inline std::mutex& getKPIMutex()
	{
		static std::mutex kpiMutex;
		return kpiMutex;
	}

	inline std::map<std::string, float>& getKPIs()
	{
		static std::map<std::string, float> kpis;
		return kpis;
	}

	inline std::chrono::time_point<std::chrono::system_clock>& kpisLastPrinted()
	{
		static std::chrono::time_point<std::chrono::system_clock> last;
		return last;
	}

	inline void printKPIs()
	{
		(*getKPIStream())<<"\r";

		std::unique_lock<std::mutex> lock(getKPIMutex());

		bool first = true;
		for(auto [kpi, value] : getKPIs())
		{
			if(first)first = false;
			else (*getKPIStream())<<"\t";

			(*getKPIStream())<<kpi<<": "<<value;
		}

		(*getKPIStream())<<std::flush;
		kpisLastPrinted() = std::chrono::system_clock::now();
	}

	inline void setKPI(const std::string &name, float value, int averageOverLast=10)
	{
		auto it = getKPIs().find(name);

		if(it == getKPIs().end())
		{
			it = getKPIs().insert(std::make_pair(name, value)).first;
		}

		it->second = (it->second * averageOverLast + value) / (averageOverLast + 1);

		auto elapsed = std::chrono::system_clock::now() - kpisLastPrinted();
		if(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() >= 1000)
		{
			printKPIs();
		}
	}

	inline void setKPICounter(const std::string &name, float value) {
		setKPI(name, value, 0);
	}

	/**
	  * Registers a thread with a description.
	 **/
	inline void registerThread(const std::string &description)
	{
		std::thread::id thisId = std::this_thread::get_id();

		std::unique_lock<std::mutex> lock(getMessagesMutex());
		std::map<std::thread::id, ThreadStatus> &threadStatus = getThreadStatus();

		auto it = threadStatus.find(thisId);
		if(it == threadStatus.cend())
		{
			ThreadStatus status;
			status.description = description;
			threadStatus[thisId] = status;
		}
		else
		{
			it->second.description = description;
		}
	}

	/**
	  * This is the actual log function that priorizes and writes to log.
	 **/
	inline void do_log(MessageType type, const char *file, int line, const std::string &message)
	{
		bool resetRequired = false;

		{
			std::thread::id thisId = std::this_thread::get_id();

			//Find message map of KPI
			std::unique_lock<std::mutex> lock(getMessagesMutex());
			std::map<std::thread::id, ThreadStatus> &threadStatus = getThreadStatus();

			auto it = threadStatus.find(thisId);
			if(it == threadStatus.cend())
			{
				ThreadStatus status;
				threadStatus[thisId] = status;
				it = threadStatus.find(thisId);
			}

			ThreadStatus &status = it->second;

			status.lastTime = std::chrono::system_clock::now();
			status.lastMessage = message;
			status.file = file;
			status.line = line;

			//Check severity
			if(type >= getLogLevel() && type != None)
			{
				(*getKPIStream())<<"\r"<<std::flush;

				if(type == Status)
				{
					(*getLogStream())<<message<<std::endl;
				}
				else
				{
					const std::time_t time = std::chrono::system_clock::to_time_t(status.lastTime);

					switch(type)
					{
					case Debug:
						(*getLogStream())<<time<<" "<<file<<"("<<line<<") DEBUG: "<<message<<std::endl;
						break;
					case Info:
						(*getLogStream())<<time<<" "<<file<<"("<<line<<") INFO: "<<message<<std::endl;
						break;
					case Warning:
						(*getLogStream())<<time<<" "<<file<<"("<<line<<") WARN: "<<message<<std::endl;
						break;
					case Error:
						(*getLogStream())<<time<<" "<<file<<"("<<line<<") ERR: "<<message<<std::endl;
						break;
					default:
						break;
					}
				}

				if(getLogStream()->fail())
				{
					resetRequired = true;
				}

				printKPIs();
			}

			//Save last warnings and errors
			switch(type)
			{
			case Warning:
				status.lastWarning = message;
				break;
			case Error:
				status.lastError = message;
				break;
			default:
				break;
			}
		}
		
		if(resetRequired)
		{
			getLogStream()->clear();
			Logger::WRITE_TO_LOG(Logger::Warning, "Log Stream failed. Resetting...");
		}
	}

	template<class T>
	inline void do_log(MessageType /*type*/, const char */*file*/, int /*line*/, std::stringstream &ss, const T &t)
	{
		ss<<t;
	}

	template<class T>
	inline void do_log(MessageType /*type*/, const char */*file*/, int /*line*/, std::stringstream &ss, const std::vector<T> &v)
	{
		bool first = true;
		ss<<"[";
		for(const T &t : v)
		{
			if(first)first = false;
			else ss<<",";
			ss<<t;
		}
		ss<<"]";
	}

	template<class T, class ...U>
	inline void do_log(MessageType type, const char *file, int line, std::stringstream &ss, const T &t, const U &...u)
	{
		do_log(type, file, line, ss, t);
		do_log(type, file, line, ss, u...);
	}

	template<class ...U>
	inline void do_log(MessageType type, const char *file, int line, const U &...u)
	{
		std::stringstream ss;
		do_log(type, file, line, ss, u...);
		do_log(type, file, line, ss.str());
	}

} // end namespace Logger