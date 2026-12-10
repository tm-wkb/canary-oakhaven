/**
 * Oakhaven (tm-wkb/canary-oakhaven): non-blocking HTTP client for Lua.
 * See oakhaven_http.hpp.
 */

#include "server/network/oakhaven/oakhaven_http.hpp"

#include "lib/di/container.hpp"
#include "lib/thread/thread_pool.hpp"

namespace {
	std::once_flag curlInitFlag;

	struct ResponseBuffer {
		std::string data;
		bool truncated = false;
	};
}

OakhavenHttp::OakhavenHttp() :
	state(std::make_shared<State>()) {
	std::call_once(curlInitFlag, [] { curl_global_init(CURL_GLOBAL_ALL); });
}

OakhavenHttp &OakhavenHttp::getInstance() {
	return inject<OakhavenHttp>();
}

size_t OakhavenHttp::writeCallback(char* data, size_t size, size_t nmemb, void* userp) {
	auto* buffer = static_cast<ResponseBuffer*>(userp);
	const size_t realSize = size * nmemb;
	const size_t room = MAX_RESPONSE_BYTES > buffer->data.size() ? MAX_RESPONSE_BYTES - buffer->data.size() : 0;
	if (realSize > room) {
		buffer->truncated = true;
		buffer->data.append(data, room);
		return 0; // stop the transfer: the response is too large
	}
	buffer->data.append(data, realSize);
	return realSize;
}

uint32_t OakhavenHttp::post(const std::string &url, const std::string &jsonBody, uint32_t timeoutMs) {
	if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
		return 0;
	}
	timeoutMs = std::clamp<uint32_t>(timeoutMs, 100, MAX_TIMEOUT_MS);

	uint32_t id;
	{
		std::scoped_lock lock { state->lock };
		if (state->results.size() >= MAX_PENDING) {
			return 0;
		}
		id = ++state->nextId;
		if (id == 0) {
			id = ++state->nextId;
		}
		state->results[id] = Result {};
	}

	// Values only: the shared state, the id and copies of the strings.
	g_threadPool().detach_task([sharedState = state, id, url, jsonBody, timeoutMs] {
		Result result;
		result.done = true;

		CURL* curl = curl_easy_init();
		if (!curl) {
			result.body = "curl_easy_init failed";
		} else {
			ResponseBuffer buffer;
			curl_slist* headers = nullptr;
			headers = curl_slist_append(headers, "content-type: application/json");
			headers = curl_slist_append(headers, "accept: application/json");
			curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
			curl_easy_setopt(curl, CURLOPT_POST, 1L);
			curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
			curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(jsonBody.size()));
			curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
			curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(timeoutMs));
			curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(std::min<uint32_t>(timeoutMs, 3000)));
			curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
			curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &OakhavenHttp::writeCallback);
			curl_easy_setopt(curl, CURLOPT_WRITEDATA, static_cast<void*>(&buffer));
			curl_easy_setopt(curl, CURLOPT_USERAGENT, "canary-oakhaven");

			const CURLcode res = curl_easy_perform(curl);
			if (res == CURLE_OK) {
				curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &result.status);
				result.body = std::move(buffer.data);
			} else if (buffer.truncated) {
				result.body = "response too large";
			} else {
				result.body = curl_easy_strerror(res);
			}
			curl_slist_free_all(headers);
			curl_easy_cleanup(curl);
		}

		std::scoped_lock lock { sharedState->lock };
		auto it = sharedState->results.find(id);
		if (it != sharedState->results.end()) {
			it->second = std::move(result);
		}
	});
	return id;
}

std::optional<OakhavenHttp::Result> OakhavenHttp::take(uint32_t id) {
	std::scoped_lock lock { state->lock };
	auto it = state->results.find(id);
	if (it == state->results.end()) {
		return std::nullopt;
	}
	if (!it->second.done) {
		return Result {};
	}
	Result result = std::move(it->second);
	state->results.erase(it);
	return result;
}
