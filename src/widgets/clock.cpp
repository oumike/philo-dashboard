// SPDX-License-Identifier: GPL-3.0-or-later
// The time (from NTP; made up until it arrives) and the date.
#include <Arduino.h>

#include <ctime>

#include "net.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

Tick clockWidget(lv_obj_t* card, const Ctx& c) {
  const bool h24 = c.flag("hour24"), secs = c.flag("seconds");
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* time = label(card, numFont(secs ? "12:59:59" : "12:59", c.w, c.h * 7 / 10), color::text());
  const lv_font_t* df = c.small() ? &lv_font_montserrat_20 : c.big() ? &lv_font_montserrat_40 : &lv_font_montserrat_28;
  lv_obj_t* date = label(card, df, color::dim());
  lv_obj_t* note = c.small() ? nullptr : label(card, &lv_font_montserrat_16, color::warn());
  const bool small = c.small();
  return [=]() {
    struct tm t;
    const bool real = net::timeSet();
    if (real) {
      time_t now = ::time(nullptr);
      localtime_r(&now, &t);
    } else {
      // Made-up time until NTP answers, so the layout still looks right.
      const uint32_t s = millis() / 1000 + (10 * 60 + 8) * 60;
      t = {};
      t.tm_hour = (s / 3600) % 24;
      t.tm_min = (s / 60) % 60;
      t.tm_sec = s % 60;
      t.tm_wday = 3;
      t.tm_mday = 14;
    }
    char b[40];
    const int h = h24 ? t.tm_hour : (t.tm_hour % 12 ? t.tm_hour % 12 : 12);
    if (secs)
      snprintf(b, sizeof b, h24 ? "%02d:%02d:%02d" : "%d:%02d:%02d", h, t.tm_min, t.tm_sec);
    else
      snprintf(b, sizeof b, h24 ? "%02d:%02d" : "%d:%02d", h, t.tm_min);
    lv_label_set_text(time, b);
    strftime(b, sizeof b, small ? "%a %b %e" : "%A, %B %e", &t);
    lv_label_set_text(date, b);
    if (note) lv_label_set_text(note, real ? "" : "Waiting for network time");
  };
}

}  // namespace

PHILO_WIDGET("clock", "Clock", "The time and date", kAllSizes,
             R"([{"key":"hour24","label":"24-hour clock","type":"bool","default":false},
                 {"key":"seconds","label":"Show seconds","type":"bool","default":false}])",
             clockWidget);
