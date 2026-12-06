// SPDX-License-Identifier: GPL-3.0-or-later
// Prices from Yahoo Finance for the chosen symbols, with today's chart of the
// first. Quotes may be delayed by the exchange.
#include <algorithm>
#include <cctype>
#include <memory>
#include <string>
#include <vector>

#include "feed_data.h"
#include "feeds.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

constexpr uint32_t kQuoteSec = 5 * 60;

std::vector<std::string> symbols(const std::string& list) {
  std::vector<std::string> out;
  std::string cur;
  for (char ch : list + ",") {
    if (ch == ',' || ch == ' ') {
      if (!cur.empty() && out.size() < 8) out.push_back(cur);
      cur.clear();
    } else if (cur.size() < 12) {
      cur += char(toupper(uint8_t(ch)));
    }
  }
  if (out.empty()) out.push_back("SPY");
  return out;
}

struct Line {
  feeds::Handle feed;
  uint32_t ver = 0;
  bool have = false;
  lv_obj_t* text = nullptr;
};

struct State {
  std::vector<Line> lines;  // [0] is the main symbol
  lv_obj_t *px, *chg, *note;
  lv_obj_t* chart = nullptr;
  lv_chart_series_t* ser = nullptr;
};

void plot(State& s, const philo::Quote& q) {
  if (!s.chart || q.closes.size() < 2) return;
  float lo = q.prevClose > 0 ? q.prevClose : q.closes[0], hi = lo;
  for (float v : q.closes) {
    lo = std::min(lo, v);
    hi = std::max(hi, v);
  }
  const float pad = std::max((hi - lo) * 0.1f, hi * 0.001f);
  lv_chart_set_axis_range(s.chart, LV_CHART_AXIS_PRIMARY_Y, int((lo - pad) * 100), int((hi + pad) * 100));
  lv_chart_set_point_count(s.chart, q.closes.size());
  for (size_t i = 0; i < q.closes.size(); ++i) lv_chart_set_value_by_id(s.chart, s.ser, i, int(q.closes[i] * 100));
  lv_chart_refresh(s.chart);
}

void tick(State& s) {
  char b[48];
  for (size_t i = 0; i < s.lines.size(); ++i) {
    Line& l = s.lines[i];
    feeds::Snapshot snap;
    if (!feeds::latest(l.feed, l.ver, snap)) continue;
    philo::Quote q;
    std::string err;
    const bool ok = feeds::read(snap, err, [&](const std::string& j, std::string& e) { return philo::parseQuote(j, q, e); });
    if (i == 0) {
      if (ok) {
        l.have = true;
        snprintf(b, sizeof b, "%.2f", q.price);
        lv_label_set_text(s.px, b);
        snprintf(b, sizeof b, "%+.2f%%", q.changePct());
        lv_label_set_text(s.chg, b);
        lv_obj_set_style_text_color(s.chg, q.changePct() >= 0 ? color::good() : color::bad(), 0);
        lv_label_set_text(s.note, "");
        plot(s, q);
      } else if (!l.have) {
        lv_label_set_text(s.note, err.c_str());
      }
    } else if (ok) {
      l.have = true;
      snprintf(b, sizeof b, "%.2f  %+.2f%%", q.price, q.changePct());
      lv_label_set_text(l.text, b);
      lv_obj_set_style_text_color(l.text, q.changePct() >= 0 ? color::good() : color::bad(), 0);
    } else if (!l.have) {
      lv_label_set_text(l.text, err.c_str());
      lv_obj_set_style_text_color(l.text, color::dim(), 0);
    }
  }
}

Tick stocksWidget(lv_obj_t* card, const Ctx& c) {
  const std::vector<std::string> syms = symbols(c.str("symbols"));
  auto s = std::make_shared<State>();
  column(card, 8);
  header(card, c, "Markets");
  lv_obj_t* main = row(card);
  label(main, c.small() ? &lv_font_montserrat_28 : &lv_font_montserrat_40, color::text(), syms[0].c_str());
  s->px = label(main, c.small() ? &philo_num_48 : &philo_num_96, color::text(), "--");
  if (c.small()) {
    lv_obj_set_flex_flow(main, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(main, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  }
  s->chg = label(card, &philo_num_48, color::good(), "");
  s->note = label(card, &lv_font_montserrat_16, color::dim(), "Loading...");
  lv_label_set_long_mode(s->note, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(s->note, LV_PCT(100));

  if (!c.small()) {
    lv_obj_t* chart = s->chart = lv_chart_create(card);
    lv_obj_set_width(chart, LV_PCT(100));
    lv_obj_set_flex_grow(chart, 1);
    lv_obj_set_style_min_height(chart, 80, 0);
    if (c.big()) lv_obj_set_style_max_height(chart, c.h / 2, 0);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, 2);
    lv_chart_set_div_line_count(chart, 3, 0);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chart, 0, 0);
    lv_obj_set_style_line_color(chart, color::raised(), LV_PART_MAIN);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(chart, 4, LV_PART_ITEMS);
    s->ser = lv_chart_add_series(chart, color::accent(), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_values(chart, s->ser, LV_CHART_POINT_NONE);
  }

  s->lines.resize(c.big() ? syms.size() : 1);
  for (size_t i = 0; i < s->lines.size(); ++i) {
    s->lines[i].feed = feeds::subscribe({philo::quoteUrl(syms[i], i == 0 && s->chart), kQuoteSec});
    if (i == 0) continue;
    lv_obj_t* r = row(card);
    label(r, &lv_font_montserrat_28, color::text(), syms[i].c_str());
    s->lines[i].text = label(r, &lv_font_montserrat_28, color::dim(), "--");
  }
  return [s]() { tick(*s); };
}

}  // namespace

PHILO_WIDGET("stocks", "Stocks", "Prices and today's chart from Yahoo Finance, refreshed every 5 minutes", kAllSizes,
             R"([{"key":"symbols","label":"Symbols, comma separated","type":"text","default":"AAPL,MSFT,NVDA,TSLA,SPY,AMZN"}])",
             stocksWidget);
