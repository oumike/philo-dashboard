// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The pieces of the feeds (src/feeds.h) that don't need a network: request
// URLs, the retry schedule, and parsers for the services the built-in
// widgets use. Text out of here is ASCII, ready for the device fonts.
namespace philo {

std::string urlEncode(std::string_view s);

// Feeds refresh no faster than this, whatever a widget asks for.
constexpr uint32_t kMinFeedSec = 30;
// And no slower than this (a week), so intervals in ms fit 32 bits.
constexpr uint32_t kMaxFeedSec = 7 * 24 * 3600;
// After failures in a row: 15 s, 30 s, 60 s, ... but never past the feed's
// own interval.
uint32_t retryDelaySec(uint32_t everySec, int failures);

// "Friendly" status text for a failed fetch: "Not found", "HTTP 503", ...
std::string httpError(int status);

// ---- Open-Meteo (no key) -----------------------------------------------------

struct Place {
  double lat = 0, lon = 0;
  std::string name;
};
// "42.36,-71.06" gives a place without a lookup.
bool parseCoords(std::string_view text, Place& out);
// "Boston, MA": looks up "Boston" and prefers a result in "MA" (region,
// country or country code).
std::string geocodeUrl(std::string_view city);
bool parseGeocode(std::string_view json, std::string_view city, Place& out, std::string& err);

constexpr int kForecastDays = 7;
struct Weather {
  double temp = 0;
  int code = 0;  // WMO weather code
  int days = 0;
  char dayName[kForecastDays][4] = {};  // "Mon"
  int dayCode[kForecastDays] = {};
  double high[kForecastDays] = {}, low[kForecastDays] = {};
};
std::string forecastUrl(const Place& p, bool celsius);
bool parseForecast(std::string_view json, Weather& out, std::string& err);
const char* weatherText(int code);   // "Partly cloudy"
const char* weatherShort(int code);  // "Cloud", for narrow columns
// "2026-12-04" -> "Fri"; "" when it isn't a date.
const char* weekdayOf(std::string_view isoDate);

// ---- Yahoo Finance chart (no key) --------------------------------------------

struct Quote {
  std::string symbol;
  double price = 0, prevClose = 0;
  std::vector<float> closes;  // today's, oldest first, gaps left out
  double changePct() const { return prevClose > 0 ? (price / prevClose - 1) * 100 : 0; }
};
// intraday: today's 5-minute closes too (for a chart); else just the price.
std::string quoteUrl(std::string_view symbol, bool intraday);
bool parseQuote(std::string_view json, Quote& out, std::string& err);

// ---- GitHub (no token: 60 requests an hour) ----------------------------------

struct GithubUser {
  std::string login;
  int repos = 0, followers = 0;
};
std::string githubUserUrl(std::string_view user);
bool parseGithubUser(std::string_view json, GithubUser& out, std::string& err);
std::string githubOpenPrsUrl(std::string_view user);
bool parseSearchCount(std::string_view json, int& out, std::string& err);
std::string githubEventsUrl(std::string_view user);
// One line per event, newest first: "Pushed to octocat/hello".
bool parseGithubEvents(std::string_view json, std::vector<std::string>& out, size_t max, std::string& err);

}  // namespace philo
