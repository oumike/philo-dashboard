// SPDX-License-Identifier: GPL-3.0-or-later
// Current conditions and a forecast row, from Open-Meteo (no key needed).
#include <cmath>
#include <memory>

#include "feed_data.h"
#include "feeds.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

constexpr uint32_t kForecastSec = 15 * 60;
constexpr uint32_t kGeocodeSec = 24 * 60 * 60;

struct DayCell {
  lv_obj_t *name, *high, *cond;
};

struct State {
  std::string city;
  bool celsius = false;
  feeds::Handle geo, forecast;
  uint32_t geoVer = 0, forecastVer = 0;
  bool haveData = false;
  lv_obj_t *temp, *cond, *range;
  std::vector<DayCell> days;
};

void showProblem(State& s, const std::string& why) {
  if (s.haveData) return;  // stale weather beats an error
  lv_label_set_text(s.cond, why.c_str());
  lv_obj_set_style_text_color(s.cond, color::dim(), 0);
}

void watchForecast(State& s, const philo::Place& p) {
  s.forecast = feeds::subscribe({philo::forecastUrl(p, s.celsius), kForecastSec});
}

void show(State& s, const philo::Weather& w) {
  s.haveData = true;
  char b[48];
  snprintf(b, sizeof b, "%ld°", lround(w.temp));
  lv_label_set_text(s.temp, b);
  lv_label_set_text(s.cond, philo::weatherText(w.code));
  lv_obj_set_style_text_color(s.cond, color::accent(), 0);
  if (w.days > 0) {
    snprintf(b, sizeof b, "High %ld  Low %ld", lround(w.high[0]), lround(w.low[0]));
    lv_label_set_text(s.range, b);
  }
  for (size_t i = 0; i < s.days.size(); ++i) {
    if (int(i) >= w.days) break;
    lv_label_set_text(s.days[i].name, w.dayName[i]);
    snprintf(b, sizeof b, "%ld°", lround(w.high[i]));
    lv_label_set_text(s.days[i].high, b);
    lv_label_set_text(s.days[i].cond, philo::weatherShort(w.dayCode[i]));
  }
}

void tick(State& s) {
  feeds::Snapshot snap;
  if (s.geo && feeds::latest(s.geo, s.geoVer, snap)) {
    philo::Place p;
    std::string err;
    if (feeds::read(snap, err, [&](const std::string& j, std::string& e) { return philo::parseGeocode(j, s.city, p, e); })) {
      watchForecast(s, p);
      s.geo.reset();
    } else {
      showProblem(s, err);
    }
  }
  if (s.forecast && feeds::latest(s.forecast, s.forecastVer, snap)) {
    philo::Weather w;
    std::string err;
    if (feeds::read(snap, err, [&](const std::string& j, std::string& e) { return philo::parseForecast(j, w, e); }))
      show(s, w);
    else showProblem(s, err);
  }
}

Tick weatherWidget(lv_obj_t* card, const Ctx& c) {
  auto s = std::make_shared<State>();
  s->city = c.str("city");
  s->celsius = c.str("units") == "C";
  column(card, c.small() ? 4 : 10);
  header(card, c, s->city.c_str());
  lv_obj_t* top = row(card);
  // The big number shrinks when the forecast row wouldn't fit under it
  // (portrait quarter is wide but short). Digits leave ~8px of their line
  // height empty, which the landscape quarter relies on.
  const int forecastH = lv_font_get_line_height(&lv_font_montserrat_20) + lv_font_get_line_height(&philo_num_48) +
                        lv_font_get_line_height(&lv_font_montserrat_16);
  const bool roomy = c.h >= lv_font_get_line_height(titleFont(c)) + lv_font_get_line_height(&philo_num_180) + forecastH + 2 * 10 - 8;
  s->temp = label(top, c.small() || !roomy ? &philo_num_96 : &philo_num_180, color::text(), "--");
  lv_obj_t* side = box(top);
  lv_obj_set_size(side, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(side, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(side, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  const lv_font_t* f = c.small() ? &lv_font_montserrat_16 : &lv_font_montserrat_24;
  s->cond = label(side, f, color::dim(), "Loading...");
  s->range = label(side, f, color::dim(), "");
  if (c.small()) {
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  } else {
    lv_obj_t* fc = row(card, 4);
    lv_obj_set_flex_grow(fc, 1);
    lv_obj_set_flex_align(fc, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    const int n = std::min<int>(c.num("days"), c.w > 680 ? 7 : 5);
    for (int i = 0; i < n; ++i) {
      lv_obj_t* d = box(fc);
      lv_obj_set_size(d, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(d, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_flex_align(d, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      s->days.push_back({label(d, &lv_font_montserrat_20, color::dim(), ""),
                         label(d, &philo_num_48, color::text(), "--"),
                         label(d, &lv_font_montserrat_16, color::dim(), "")});
    }
  }

  philo::Place p;
  if (philo::parseCoords(s->city, p)) watchForecast(*s, p);
  else s->geo = feeds::subscribe({philo::geocodeUrl(s->city), kGeocodeSec});
  return [s]() { tick(*s); };
}

}  // namespace

PHILO_WIDGET("weather", "Weather", "Conditions and forecast from Open-Meteo", kAllSizes,
             R"([{"key":"city","label":"City (Portland, ME) or lat,lon","type":"text","default":"Boston, MA"},
                 {"key":"units","label":"Units","type":"select","choices":["F","C"],"default":"F"},
                 {"key":"days","label":"Forecast days","type":"number","min":1,"max":7,"default":7}])",
             weatherWidget);
