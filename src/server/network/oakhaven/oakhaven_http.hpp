/**
 * Oakhaven (tm-wkb/canary-oakhaven): a small non-blocking HTTP client so Lua
 * scripts can ask Oakhaven's AI brain service (a separate program on the same
 * home network) what an AI adventurer should do next.
 *
 * Lua starts a request and gets an id back immediately; the request runs on
 * the shared thread pool; Lua polls for the result. The game loop never waits.
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
	#include <mutex>
	#include <optional>
	#include <string>
	#include <unordered_map>
#endif

class OakhavenHttp {
public:
	struct Result {
		bool done = false;
		long status = 0; // HTTP status, or 0 when the request failed
		std::string body; // response body, or the error text when status is 0
	};

	static constexpr size_t MAX_PENDING = 64;
	static constexpr size_t MAX_RESPONSE_BYTES = 64 * 1024;
	static constexpr uint32_t MAX_TIMEOUT_MS = 30000;

	OakhavenHttp();

	OakhavenHttp(const OakhavenHttp &) = delete;
	void operator=(const OakhavenHttp &) = delete;

	static OakhavenHttp &getInstance();

	// Starts a POST with a JSON body. Returns a request id, or 0 if refused
	// (bad URL, too many requests in flight).
	uint32_t post(const std::string &url, const std::string &jsonBody, uint32_t timeoutMs);

	// Pending: a Result with done = false. Finished: the Result, which is then
	// forgotten. Unknown id: std::nullopt.
	std::optional<Result> take(uint32_t id);

private:
	// Shared with worker tasks by shared_ptr, so a finishing request never
	// touches freed memory, even during shutdown.
	struct State {
		std::mutex lock;
		std::unordered_map<uint32_t, Result> results;
		uint32_t nextId = 0;
	};
	std::shared_ptr<State> state;

	static size_t writeCallback(char* data, size_t size, size_t nmemb, void* userp);
};

constexpr auto g_oakhavenHttp = OakhavenHttp::getInstance;
