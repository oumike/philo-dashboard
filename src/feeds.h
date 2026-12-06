// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Web data for widgets. A background task fetches each subscribed URL over
// HTTPS every so often (lib/core feed_data.h has the schedule) while Wi-Fi is
// up; widgets poll latest() from their Tick and never wait on the network.
// Widgets asking for the same URL and headers share one fetch.
namespace feeds {

using Headers = std::vector<std::pair<std::string, std::string>>;

// One HTTP exchange. prepare hooks may rewrite all of it just before sending.
struct Call {
  std::string url;
  std::string method = "GET";  // GET, POST, PROPFIND or REPORT
  std::string body;            // sent when not empty
  Headers headers;
};

struct Request {
  std::string url;
  uint32_t everySec = 600;  // at least philo::kMinFeedSec
  Headers headers;
  std::string method = "GET", body;
  size_t maxBytes = 0;  // reply size cap; 0 = 256KB
  // Feeds are shared by key; it defaults to url + headers and must be set
  // (and unique for what the hooks do) when prepare or digest is.
  std::string key;
  // Run in the feeds task before each fetch (e.g. put the current time window
  // in the URL or refresh a token). false skips the fetch and reports err.
  std::function<bool(Call&, std::string& err)> prepare;
  // Run in the feeds task on every reply, so big bodies get boiled down off
  // the UI thread. For a 2xx reply: true keeps the rewritten body, false makes
  // err the fetch error. For other replies err, when set, replaces the HTTP error.
  std::function<bool(int status, std::string& body, std::string& err)> digest;
};

struct Snapshot {
  uint32_t version = 0;  // goes up with every finished fetch, ok or not
  int status = 0;        // HTTP status; 0 when it never got an answer
  std::shared_ptr<const std::string> body;  // last good body (2xx), kept across failures
  std::string error;     // why the last fetch failed; empty when it worked
  uint32_t fetchedMs = 0;  // millis() of the last good body
  bool ok() const { return error.empty() && body; }
};

class Feed;
// The fetch lasts as long as some widget holds its handle; after the last one
// lets go the feed and its data are kept a few minutes (not fetched), so a UI
// rebuild such as a rotation shows them again without a new fetch.
using Handle = std::shared_ptr<Feed>;

struct Reply {
  int status = 0;     // 0 when it never got an answer
  std::string error;  // empty for a 2xx reply
  std::string body;   // also kept for error replies (services explain there)
};
// One blocking exchange; for background tasks only, never the UI thread.
Reply request(const Call& c, size_t maxBytes = 0);

void begin();
Handle subscribe(const Request& r);
// True, with out filled in, when the feed has finished a fetch since
// `version` (start at 0); version is moved along.
bool latest(const Handle& h, uint32_t& version, Snapshot& out);
// Fetches every feed whose key starts with prefix as soon as possible.
void refresh(const std::string& prefix);

// Runs parse(body, err) on the snapshot's body. On failure err is the most
// useful reason: the service's own message when it sent one, else the fetch
// error. A failed fetch with an older good body still parses (stale data).
template <class Parse>
bool read(const Snapshot& s, std::string& err, Parse parse) {
  err.clear();
  if (s.body && parse(*s.body, err)) return true;
  if (!s.error.empty() && (err.empty() || err == "Bad reply from the service")) err = s.error;
  if (err.empty()) err = "No data";
  return false;
}

}  // namespace feeds
