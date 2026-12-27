#pragma once

#include <curl/curl.h>
#include <stdexcept>
#include <string>

struct HTTPRequest
{

	HTTPRequest() :
		method("GET"),
		url(),
		userAgent("AI")
	{}

	std::string method;
	std::string url;
	std::string userAgent;

}; //end struct HTTPRequest

struct HTTPResponse
{

	HTTPResponse() :
		responseString(),
		headerString(),
		responseCode(),
		elapsed()
	{}

	std::string responseString;
	std::string headerString;
	long responseCode;
	double elapsed;

}; //end struct HTTPResponse

struct HTTPInit
{

	static HTTPInit* init()
	{
		static HTTPInit i;
		return &i;
	}

private:
	HTTPInit()
	{
		curl_global_init(CURL_GLOBAL_ALL);
	}

}; //end struct HTTPInit

inline size_t writeFunction(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    std::string *data = static_cast<std::string*>(userdata);
    data->append(ptr, size * nmemb);
    return size * nmemb;
}

inline HTTPResponse doHTTPRequest(const HTTPRequest &r)
{
	HTTPResponse response;

	HTTPInit::init();

	CURL *curl = curl_easy_init();
	if(!curl)
	{
		throw std::runtime_error("CURL initialization failed");
	}

	curl_easy_setopt(curl, CURLOPT_URL, r.url.c_str());
	curl_easy_setopt(curl, CURLOPT_USERAGENT, r.userAgent.c_str());
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeFunction);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.responseString);
	curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, writeFunction);
	curl_easy_setopt(curl, CURLOPT_HEADERDATA, &response.headerString);
	
	curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 50L);
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
	curl_easy_setopt(curl, CURLOPT_COOKIEFILE, "");
	curl_easy_setopt(curl, CURLOPT_AUTOREFERER, 1L);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 1L);

	CURLcode res = curl_easy_perform(curl);

	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.responseCode);
	curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME, &response.elapsed);
	//char *url; curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &url);

	curl_easy_cleanup(curl);

	if(res == CURLE_OPERATION_TIMEDOUT)
	{
		throw std::runtime_error("Timeout after 10 seconds");
	}

	if(res != CURLE_OK)
	{
		throw std::runtime_error("CURL error: " + std::string(curl_easy_strerror(res)));
	}

	return response;
}

inline HTTPResponse httpGet(const std::string &url, const std::string &userAgent = "")
{
	HTTPRequest request;
	request.method = "GET";
	request.url = url;
	if(!userAgent.empty())request.userAgent = userAgent;

	return doHTTPRequest(request);
}
