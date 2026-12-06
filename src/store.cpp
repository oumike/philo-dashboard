// SPDX-License-Identifier: GPL-3.0-or-later
#include "store.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_random.h>

#include <algorithm>

namespace store {
namespace {
constexpr const char* kNs = "philo";
}

void wipe(std::string& s) {
  std::fill(s.begin(), s.end(), '\0');
  s.clear();
}

bool load(philo::Config& out) {
  out = philo::defaultConfig();
  Preferences p;
  if (!p.begin(kNs, true)) return false;
  String json = p.getString("config", "");
  p.end();
  if (json.isEmpty()) return false;
  philo::Config c;
  std::string err;
  std::string s(json.c_str());
  const bool ok = philo::fromJson(s, c, err);
  wipe(s);
  if (!ok) {
    Serial.printf("[store] saved config unreadable (%s), using defaults\n", err.c_str());
    return false;
  }
  out = std::move(c);
  return true;
}

void save(const philo::Config& c) {
  std::string json = philo::toJson(c, true);
  Preferences p;
  if (p.begin(kNs, false)) {
    p.putString("config", json.c_str());
    p.end();
  }
  wipe(json);
}

std::string apPassword() {
  Preferences p;
  p.begin(kNs, false);
  String pw = p.getString("appw", "");
  if (pw.length() != 8) {
    char b[9];
    snprintf(b, sizeof b, "%08lu", static_cast<unsigned long>(esp_random() % 100000000UL));
    pw = b;
    p.putString("appw", pw);
  }
  p.end();
  return pw.c_str();
}

}  // namespace store
