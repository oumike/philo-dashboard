// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace philo {

namespace {

constexpr const char* kFormat = "philo-dashboard-backup";
constexpr int kVersion = 1;
constexpr std::string_view kPrefix = "philo-", kExt = ".json";
constexpr int64_t kMinClock = 1700000000;  // 2023: anything earlier is an unset clock

bool has(const std::vector<std::string>& v, const std::string& n) {
  return std::find(v.begin(), v.end(), n) != v.end();
}

}  // namespace

std::string backupToJson(const Config& c, const BackupMeta& m) {
  JsonDocument d;
  d["format"] = kFormat;
  d["version"] = kVersion;
  d["board"] = m.board;
  d["firmware"] = m.firmware;
  d["created"] = m.epochSec;
  JsonDocument cfg;
  deserializeJson(cfg, toJson(c, true));
  d["config"] = cfg;
  std::string out;
  serializeJsonPretty(d, out);
  return out;
}

bool backupFromJson(std::string_view json, Config& out, std::string& err) {
  if (json.size() > kMaxBackupBytes) {
    err = "Backup is over 16 KB";
    return false;
  }
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size()) != DeserializationError::Ok) {
    err = "Not valid JSON";
    return false;
  }
  const char* format = d["format"] | "";
  if (std::strcmp(format, kFormat) != 0 || !d["config"].is<JsonObject>()) {
    err = "Not a Philo dashboard backup";
    return false;
  }
  if ((d["version"] | 0) > kVersion) {
    err = "Backup is from newer firmware";
    return false;
  }
  std::string cfg;
  serializeJson(d["config"], cfg);
  // Over the defaults, not the current settings: a restore is the whole backup.
  Config c;
  if (!fromJson(cfg, c, err)) return false;
  out = std::move(c);
  return true;
}

std::string backupFileName(int64_t epochSec, const std::vector<std::string>& existing) {
  std::string base;
  if (epochSec >= kMinClock) {
    time_t t = static_cast<time_t>(epochSec);
    struct tm tm;
    gmtime_r(&t, &tm);
    char b[20];
    strftime(b, sizeof b, "%Y%m%d-%H%M%S", &tm);
    base = std::string(kPrefix) + b;
    std::string name = base + std::string(kExt);
    for (int n = 2; has(existing, name); ++n) name = base + "-" + std::to_string(n) + std::string(kExt);
    return name;
  }
  base = std::string(kPrefix) + "nodate-";
  std::string name;
  for (int n = 1; has(existing, name = base + std::to_string(n) + std::string(kExt)); ++n) {
  }
  return name;
}

bool validBackupName(std::string_view name) {
  if (name.size() <= kPrefix.size() + kExt.size() || name.size() > 64) return false;
  if (name.substr(0, kPrefix.size()) != kPrefix) return false;
  if (name.substr(name.size() - kExt.size()) != kExt) return false;
  for (char c : name) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                    c == '.' || c == '_' || c == '-';
    if (!ok) return false;
  }
  return name.find("..") == std::string_view::npos;
}

// Dated names sort by their stamp; the undated ones (clock unset) come after,
// highest number first.
void sortBackupNames(std::vector<std::string>& names) {
  auto undated = [](const std::string& s) { return s.compare(kPrefix.size(), 7, "nodate-") == 0; };
  auto number = [&](const std::string& s) { return std::atol(s.c_str() + kPrefix.size() + 7); };
  std::sort(names.begin(), names.end(), [&](const std::string& a, const std::string& b) {
    const bool ua = undated(a), ub = undated(b);
    if (ua != ub) return !ua;
    if (ua) return number(a) > number(b);
    return a > b;
  });
}

}  // namespace philo
