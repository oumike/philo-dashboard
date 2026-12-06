// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"

#include <Arduino.h>
#include <esp_random.h>

#include "board.h"
#include "display.h"
#include "net.h"
#include "store.h"
#include "ui/ui.h"

namespace app {
namespace {

philo::Config config;
bool saved = false;
philo::Pairing pair([]() -> uint32_t { return esp_random(); });
uint32_t restartAt = 0;
bool restartPending = false;

bool samePages(const philo::Config& a, const philo::Config& b) {
  if (a.pages.size() != b.pages.size()) return false;
  for (size_t i = 0; i < a.pages.size(); ++i) {
    const auto &x = a.pages[i].widgets, &y = b.pages[i].widgets;
    if (x.size() != y.size()) return false;
    for (size_t j = 0; j < x.size(); ++j)
      if (x[j].type != y[j].type || x[j].size != y[j].size || x[j].at != y[j].at || x[j].options != y[j].options)
        return false;
  }
  return true;
}

}  // namespace

void begin() { saved = store::load(config); }

void loop() {
  if (restartPending && int32_t(millis() - restartAt) >= 0) board::restart();
}

const philo::Config& cfg() { return config; }
bool configured() { return saved; }
philo::Pairing& pairing() { return pair; }

void apply(const philo::Config& next) {
  const philo::Config old = config;
  config = next;
  store::save(config);
  saved = true;
  if (old.ssid != config.ssid || old.pass != config.pass) net::connect(config.ssid, config.pass);
  if (old.tz != config.tz) net::setTimezone(config.tz);
  if (old.brightness != config.brightness) display::brightness(config.brightness);
  const bool layout = !samePages(old, config);
  if (old.rotation != config.rotation || layout || old.cycleSec != config.cycleSec || old.theme != config.theme ||
      old.bgOpacity != config.bgOpacity)
    ui::configChanged(layout);
}

void setWifi(const std::string& ssid, const std::string& pass) {
  philo::Config c = config;
  c.ssid = ssid;
  c.pass = pass;
  const bool same = c.ssid == config.ssid && c.pass == config.pass;
  apply(c);
  if (same) net::connect(ssid, pass);  // a retry
}

void setRotation(int rotation) {
  philo::Config c = config;
  c.rotation = rotation;
  apply(c);
}

void restartSoon(uint32_t ms) {
  restartAt = millis() + ms;
  restartPending = true;
}

}  // namespace app
