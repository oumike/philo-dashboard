// SPDX-License-Identifier: GPL-3.0-or-later
#include "feed_data.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace philo {
namespace {

std::string trim(std::string_view s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(uint8_t(s[a]))) ++a;
  while (b > a && std::isspace(uint8_t(s[b - 1]))) --b;
  return std::string(s.substr(a, b - a));
}

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(uint8_t(c)));
  return s;
}

// What follows the comma in "Boston, MA", lower case.
std::string placeHint(std::string_view city) {
  const size_t comma = city.find(',');
  return comma == std::string_view::npos ? "" : lower(trim(city.substr(comma + 1)));
}

const char* usStateCode(const std::string& state) {
  static const char* const kStates[][2] = {
      {"alabama", "al"},       {"alaska", "ak"},        {"arizona", "az"},        {"arkansas", "ar"},
      {"california", "ca"},    {"colorado", "co"},      {"connecticut", "ct"},    {"delaware", "de"},
      {"florida", "fl"},       {"georgia", "ga"},       {"hawaii", "hi"},         {"idaho", "id"},
      {"illinois", "il"},      {"indiana", "in"},       {"iowa", "ia"},           {"kansas", "ks"},
      {"kentucky", "ky"},      {"louisiana", "la"},     {"maine", "me"},          {"maryland", "md"},
      {"massachusetts", "ma"}, {"michigan", "mi"},      {"minnesota", "mn"},      {"mississippi", "ms"},
      {"missouri", "mo"},      {"montana", "mt"},       {"nebraska", "ne"},       {"nevada", "nv"},
      {"new hampshire", "nh"}, {"new jersey", "nj"},    {"new mexico", "nm"},     {"new york", "ny"},
      {"north carolina", "nc"}, {"north dakota", "nd"}, {"ohio", "oh"},           {"oklahoma", "ok"},
      {"oregon", "or"},        {"pennsylvania", "pa"},  {"rhode island", "ri"},   {"south carolina", "sc"},
      {"south dakota", "sd"},  {"tennessee", "tn"},     {"texas", "tx"},          {"utah", "ut"},
      {"vermont", "vt"},       {"virginia", "va"},      {"washington", "wa"},     {"west virginia", "wv"},
      {"wisconsin", "wi"},     {"wyoming", "wy"},       {"district of columbia", "dc"},
  };
  for (auto& s : kStates)
    if (state == s[0]) return s[1];
  return "";
}

bool parse(std::string_view json, JsonDocument& d, std::string& err, const JsonDocument* filter = nullptr) {
  const DeserializationError e = filter ? deserializeJson(d, json.data(), json.size(), DeserializationOption::Filter(*filter))
                                        : deserializeJson(d, json.data(), json.size());
  if (e != DeserializationError::Ok) {
    err = "Bad reply from the service";
    return false;
  }
  return true;
}

std::string capitalized(std::string s) {
  if (!s.empty()) s[0] = char(std::toupper(uint8_t(s[0])));
  return s;
}

}  // namespace

std::string urlEncode(std::string_view s) {
  static const char* const kHex = "0123456789ABCDEF";
  std::string out;
  for (char ch : s) {
    const uint8_t c = uint8_t(ch);
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += char(c);
    } else {
      out += '%';
      out += kHex[c >> 4];
      out += kHex[c & 15];
    }
  }
  return out;
}

uint32_t retryDelaySec(uint32_t everySec, int failures) {
  const uint32_t every = std::clamp(everySec, kMinFeedSec, kMaxFeedSec);
  if (failures <= 0) return every;
  const uint32_t d = 15u << std::min(failures - 1, 12);
  return std::min(d, every);
}

std::string httpError(int status) {
  switch (status) {
    case 0: return "No connection";
    case 401: return "Not authorized";
    case 403: return "Refused (rate limit?)";
    case 404: return "Not found";
    case 429: return "Rate limited";
    default: break;
  }
  return (status >= 500 ? "Service error " : "HTTP ") + std::to_string(status);
}

// ---- Open-Meteo ----------------------------------------------------------------

bool parseCoords(std::string_view text, Place& out) {
  const std::string s = trim(text);
  const char* p = s.c_str();
  char* end = nullptr;
  const double lat = std::strtod(p, &end);
  if (end == p) return false;
  while (*end == ' ') ++end;
  if (*end != ',') return false;
  p = end + 1;
  const double lon = std::strtod(p, &end);
  if (end == p) return false;
  while (*end == ' ') ++end;
  if (*end || std::fabs(lat) > 90 || std::fabs(lon) > 180) return false;
  out.lat = lat;
  out.lon = lon;
  out.name = s;
  return true;
}

std::string geocodeUrl(std::string_view city) {
  const size_t comma = city.find(',');
  const std::string name = trim(city.substr(0, comma));
  return "https://geocoding-api.open-meteo.com/v1/search?name=" + urlEncode(name) +
         (placeHint(city).empty() ? "&count=1" : "&count=10") + "&language=en&format=json";
}

bool parseGeocode(std::string_view json, std::string_view city, Place& out, std::string& err) {
  JsonDocument d;
  if (!parse(json, d, err)) return false;
  JsonArrayConst results = d["results"];
  if (results.isNull() || results.size() == 0) {
    err = "Place not found";
    return false;
  }
  const std::string hint = placeHint(city);
  JsonObjectConst pick = results[0];
  if (!hint.empty())
    for (JsonObjectConst r : results) {
      const std::string admin = lower(r["admin1"] | ""), country = lower(r["country"] | ""),
                        code = lower(r["country_code"] | "");
      if (hint == admin || hint == country || hint == code || hint == usStateCode(admin)) {
        pick = r;
        break;
      }
    }
  if (pick["latitude"].isNull() || pick["longitude"].isNull()) {
    err = "Place not found";
    return false;
  }
  out.lat = pick["latitude"];
  out.lon = pick["longitude"];
  out.name = pick["name"] | "";
  return true;
}

std::string forecastUrl(const Place& p, bool celsius) {
  char b[320];
  snprintf(b, sizeof b,
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min"
           "&timezone=auto&forecast_days=%d%s",
           p.lat, p.lon, kForecastDays, celsius ? "" : "&temperature_unit=fahrenheit");
  return b;
}

bool parseForecast(std::string_view json, Weather& out, std::string& err) {
  JsonDocument d;
  if (!parse(json, d, err)) return false;
  if (d["error"] | false) {
    err = d["reason"] | "Weather service error";
    return false;
  }
  JsonObjectConst cur = d["current"];
  if (cur.isNull() || !cur["temperature_2m"].is<double>()) {
    err = "No current weather";
    return false;
  }
  out = Weather{};
  out.temp = cur["temperature_2m"];
  out.code = cur["weather_code"] | 0;
  JsonObjectConst daily = d["daily"];
  JsonArrayConst t = daily["time"], c = daily["weather_code"], hi = daily["temperature_2m_max"],
                 lo = daily["temperature_2m_min"];
  for (size_t i = 0; i < t.size() && out.days < kForecastDays; ++i) {
    if (!hi[i].is<double>() || !lo[i].is<double>()) break;
    snprintf(out.dayName[out.days], sizeof out.dayName[0], "%s", weekdayOf(t[i] | ""));
    out.dayCode[out.days] = c[i] | 0;
    out.high[out.days] = hi[i];
    out.low[out.days] = lo[i];
    ++out.days;
  }
  return true;
}

const char* weatherText(int code) {
  switch (code) {
    case 0: return "Clear";
    case 1: return "Mostly clear";
    case 2: return "Partly cloudy";
    case 3: return "Overcast";
    case 45: case 48: return "Fog";
    case 51: case 53: case 55: return "Drizzle";
    case 56: case 57: return "Freezing drizzle";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66: case 67: return "Freezing rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: case 81: case 82: return "Showers";
    case 85: case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96: case 99: return "Storm, hail";
    default: return "Unknown";
  }
}

const char* weatherShort(int code) {
  if (code <= 1) return "Sun";
  if (code == 2) return "Partly";
  if (code == 3) return "Cloud";
  if (code == 45 || code == 48) return "Fog";
  if (code >= 51 && code <= 57) return "Drizzle";
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return "Rain";
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "Snow";
  if (code >= 95) return "Storm";
  return "?";
}

const char* weekdayOf(std::string_view iso) {
  static const char* const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  int y, m, d;
  const std::string s(iso.substr(0, 10));
  if (s.size() != 10 || sscanf(s.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31)
    return "";
  // Days since 1970-01-01 (a Thursday), as Howard Hinnant's days_from_civil.
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long days = long(era) * 146097 + doe - 719468;
  return kDays[((days % 7) + 11) % 7];
}

// ---- Yahoo Finance -------------------------------------------------------------

std::string quoteUrl(std::string_view symbol, bool intraday) {
  return "https://query1.finance.yahoo.com/v8/finance/chart/" + urlEncode(symbol) +
         (intraday ? "?range=1d&interval=5m" : "?range=1d&interval=1d");
}

bool parseQuote(std::string_view json, Quote& out, std::string& err) {
  JsonDocument filter;
  filter["chart"]["error"] = true;
  JsonObject r = filter["chart"]["result"].add<JsonObject>();
  r["meta"]["symbol"] = true;
  r["meta"]["regularMarketPrice"] = true;
  r["meta"]["chartPreviousClose"] = true;
  r["meta"]["previousClose"] = true;
  r["indicators"]["quote"].add<JsonObject>()["close"] = true;
  JsonDocument d;
  if (!parse(json, d, err, &filter)) return false;
  JsonVariantConst e = d["chart"]["error"];
  if (!e.isNull()) {
    err = e["description"] | "Unknown symbol";
    return false;
  }
  JsonObjectConst res = d["chart"]["result"][0];
  JsonObjectConst meta = res["meta"];
  if (!meta["regularMarketPrice"].is<double>()) {
    err = "No price";
    return false;
  }
  out = Quote{};
  out.symbol = meta["symbol"] | "";
  out.price = meta["regularMarketPrice"];
  out.prevClose = meta["chartPreviousClose"].is<double>() ? meta["chartPreviousClose"] : meta["previousClose"] | 0.0;
  for (JsonVariantConst v : res["indicators"]["quote"][0]["close"].as<JsonArrayConst>())
    if (v.is<double>()) out.closes.push_back(v.as<float>());
  return true;
}

// ---- GitHub ----------------------------------------------------------------------

namespace {

bool githubFailed(const JsonDocument& d, std::string& err, const char* notFound) {
  if (d["message"].isNull()) return false;
  const std::string m = d["message"] | "";
  err = m == "Not Found" ? notFound : m.rfind("API rate limit", 0) == 0 ? "Rate limited" : m.substr(0, 60);
  return true;
}

}  // namespace

std::string githubUserUrl(std::string_view user) { return "https://api.github.com/users/" + urlEncode(user); }

bool parseGithubUser(std::string_view json, GithubUser& out, std::string& err) {
  JsonDocument d;
  if (!parse(json, d, err)) return false;
  if (githubFailed(d, err, "User not found")) return false;
  out.login = d["login"] | "";
  out.repos = d["public_repos"] | 0;
  out.followers = d["followers"] | 0;
  return true;
}

std::string githubOpenPrsUrl(std::string_view user) {
  return "https://api.github.com/search/issues?per_page=1&q=" + urlEncode("is:pr is:open author:" + std::string(user));
}

bool parseSearchCount(std::string_view json, int& out, std::string& err) {
  JsonDocument filter;
  filter["total_count"] = true;
  filter["message"] = true;
  JsonDocument d;
  if (!parse(json, d, err, &filter)) return false;
  if (githubFailed(d, err, "Not found")) return false;
  out = d["total_count"] | 0;
  return true;
}

std::string githubEventsUrl(std::string_view user) {
  return "https://api.github.com/users/" + urlEncode(user) + "/events/public?per_page=15";
}

bool parseGithubEvents(std::string_view json, std::vector<std::string>& out, size_t max, std::string& err) {
  JsonDocument filter;
  filter["message"] = true;
  JsonDocument d;
  if (!json.empty() && json.front() == '[') {
    JsonObject e = filter.to<JsonArray>().add<JsonObject>();
    e["type"] = true;
    e["repo"]["name"] = true;
    e["payload"]["action"] = true;
    e["payload"]["ref_type"] = true;
  }
  if (!parse(json, d, err, &filter)) return false;
  if (!d.is<JsonArray>()) {
    if (!githubFailed(d, err, "User not found")) err = "Bad reply from the service";
    return false;
  }
  out.clear();
  for (JsonObjectConst e : d.as<JsonArrayConst>()) {
    if (out.size() >= max) break;
    const std::string type = e["type"] | "", repo = e["repo"]["name"] | "?";
    const std::string action = capitalized(e["payload"]["action"] | "");
    const std::string ref = e["payload"]["ref_type"] | "";
    std::string line;
    if (type == "PushEvent") line = "Pushed to " + repo;
    else if (type == "PullRequestEvent") line = (action.empty() ? "Updated" : action) + " PR in " + repo;
    else if (type == "IssuesEvent") line = (action.empty() ? "Updated" : action) + " issue in " + repo;
    else if (type == "IssueCommentEvent") line = "Commented in " + repo;
    else if (type == "PullRequestReviewEvent") line = "Reviewed PR in " + repo;
    else if (type == "PullRequestReviewCommentEvent") line = "Commented on PR in " + repo;
    else if (type == "WatchEvent") line = "Starred " + repo;
    else if (type == "ForkEvent") line = "Forked " + repo;
    else if (type == "CreateEvent") line = ref == "repository" ? "Created " + repo : "New " + ref + " in " + repo;
    else if (type == "DeleteEvent") line = "Deleted " + ref + " in " + repo;
    else if (type == "ReleaseEvent") line = "Released " + repo;
    else if (type == "PublicEvent") line = "Made " + repo + " public";
    else if (type == "GollumEvent") line = "Edited wiki of " + repo;
    else if (type == "MemberEvent") line = "Member change in " + repo;
    else line = type.substr(0, type.size() > 5 ? type.size() - 5 : type.size()) + " in " + repo;
    out.push_back(line);
  }
  return true;
}

}  // namespace philo
