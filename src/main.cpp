// SPDX-License-Identifier: GPL-3.0-or-later
// Philo: a desktop dashboard for the M5Stack Tab5.
#include <Arduino.h>
#include <lvgl.h>

#include "app.h"
#include "board.h"
#include "calendars.h"
#include "display.h"
#include "feeds.h"
#include "moshi.h"
#include "net.h"
#include "ota.h"
#include "scripts.h"
#include "ui/ui.h"
#include "web.h"

// Lua widgets run on the loop task.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

void setup() {
  Serial.begin(115200);
  Serial.printf("\n[philo] v%s on %s\n", PHILO_VERSION, board::name());
  board::begin();
  scripts::begin();  // registers Lua widgets before the config is checked
  calendars::begin();  // accounts, before widgets subscribe
  moshi::begin();      // moshi-hook hosts and the device key, likewise
  app::begin();
  const philo::Config& c = app::cfg();
  display::begin(c.rotation == philo::kRotationAuto ? 0 : c.rotation);
  ui::begin();
  lv_timer_handler();  // first frame before the backlight comes on
  display::brightness(c.brightness);
  net::begin(c.ssid, c.pass, c.tz);
  web::begin();
  feeds::begin();
  ota::begin();
}

void loop() {
  net::loop();
  web::loop();
  ui::loop();
  lv_timer_handler();
  app::loop();
  delay(5);
}
