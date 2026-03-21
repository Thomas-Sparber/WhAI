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
		Debug,
		Info,
		Warning,
		Error,
		Status,
		None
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

		std::wstring description;
		std::wstring lastMessage;
		std::wstring lastWarning;
		std::wstring lastError;
		std::string file;
		int line;
		std::chrono::time_point<std::chrono::system_clock> lastTime;
	}; //end struct ThreadStatus

	/**
	  * Returns current log level
	 **/
	inline static MessageType& getLogLevel()
	{
		static MessageType logLevel = MessageType::Debug;
		return logLevel;
	}

	/**
	  * Sets the log level. This means that messages
	  * with lower than the current log level are not
	  * written to the log stream.
	 **/
	inline static void setLogLevel(MessageType logLevel)
	{
		getLogLevel() = logLevel;
	}

	/**
	  * Returns the stream where to log files are written to
	 **/
	inline static std::wostream*& getLogStream()
	{
		static std::wostream *logStream = &std::wcout;
		return logStream;
	}

	/**
	  * This function sets the stream where the logs are written to.
	 **/
	inline static void setLogStream(std::wostream *stream)
	{
		getLogStream() = stream;
	}

	inline static std::mutex& getMessagesMutex()
	{
		static std::mutex messagesMutex;
		return messagesMutex;
	}

	inline static std::map<std::thread::id, ThreadStatus>& getThreadStatus()
	{
		static std::map<std::thread::id, ThreadStatus> threadStatus;
		return threadStatus;
	}

	inline static std::mutex& getKPIMutex()
	{
		static std::mutex kpiMutex;
		return kpiMutex;
	}

	inline static std::map<std::wstring, float>& getKPIs()
	{
		static std::map<std::wstring, float> kpis;
		return kpis;
	}

	inline static std::chrono::time_point<std::chrono::system_clock>& kpisLastPrinted()
	{
		static std::chrono::time_point<std::chrono::system_clock> last;
		return last;
	}

	inline static void printKPIs()
	{
		(*getLogStream())<<"\r";

		std::unique_lock<std::mutex> lock(getKPIMutex());

		bool first = true;
		for(auto [kpi, value] : getKPIs())
		{
			if(first)first = false;
			else (*getLogStream())<<"\t";

			(*getLogStream())<<kpi<<": "<<value;
		}

		(*getLogStream())<<std::flush;
		kpisLastPrinted() = std::chrono::system_clock::now();
	}

	inline static void setKPI(const std::wstring &name, float value, int averageOverLast=10)
	{
		auto it = getKPIs().find(name);

		if(it == getKPIs().end())
		{
			it = getKPIs().insert(std::make_pair(name, 0.0f)).first;
		}

		it->second = (it->second * averageOverLast + value) / (averageOverLast + 1);

		auto elapsed = std::chrono::system_clock::now() - kpisLastPrinted();
		if(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() >= 1000)
		{
			printKPIs();
		}
	}

	inline static void setKPICounter(const std::wstring &name, float value) {
		setKPI(name, value, 0);
	}

	/**
	  * Registers a thread with a description.
	 **/
	inline static void registerThread(const std::wstring &description)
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
	inline void do_log(MessageType type, const char *file, int line, const std::wstring &message)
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
				(*getLogStream())<<"\r";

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
			Logger::WRITE_TO_LOG(Logger::Warning, L"Log Stream failed. Resetting...");
		}
	}

	template<class T>
	inline void do_log(MessageType /*type*/, const char */*file*/, int /*line*/, std::wstringstream &ss, const T &t)
	{
		ss<<t;
	}

	template<class T>
	inline void do_log(MessageType /*type*/, const char */*file*/, int /*line*/, std::wstringstream &ss, const std::vector<T> &v)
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
	inline void do_log(MessageType type, const char *file, int line, std::wstringstream &ss, const T &t, const U &...u)
	{
		do_log(type, file, line, ss, t);
		do_log(type, file, line, ss, u...);
	}

	template<class ...U>
	inline void do_log(MessageType type, const char *file, int line, const U &...u)
	{
		std::wstringstream ss;
		do_log(type, file, line, ss, u...);
		do_log(type, file, line, ss.str());
	}

} // end namespace Logger