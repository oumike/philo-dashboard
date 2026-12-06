// SPDX-License-Identifier: GPL-3.0-or-later
// Upcoming events from an iCal link, a CalDAV server, Google Calendar or
// Microsoft 365 / Outlook.com (accounts are added on the web page's Layout
// tab). Up to six calendars merge into one list, each with its own colour. An
// agenda grouped by day; the full size adds a month grid.
#include <ctime>
#include <map>
#include <memory>
#include <set>
#include <vector>

#include "calendar.h"
#include "calendars.h"
#include "feeds.h"
#include "net.h"
#include "ui/theme.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;
using philo::cal::Event;

constexpr size_t kMaxShown = 200;

// One of the widget's calendars.
struct Feed {
  feeds::Handle handle;
  uint32_t ver = 0;
  int color = 0;
  philo::cal::Events events;
  bool have = false;
  std::string err;
};

struct State {
  std::vector<Feed> feeds;
  philo::cal::Events events;  // merged; Event::source indexes feeds
  bool have = false;
  std::string err;  // why the widget has no calendars at all
  bool h24 = false, small = false, waitingTime = false;
  int lastMinute = -1, gridDay = -1;
  bool dirty = true, gridDirty = true;
  lv_obj_t* agenda = nullptr;
  int agendaH = 0;
  lv_obj_t* grid = nullptr;
  int gridW = 0, gridH = 0;
  const lv_font_t *dayFont, *eventFont;
  int timeW = 0;
};

// Soft enough for the pastel look; day and night variants.
lv_color_t sourceColor(int i) {
  static const uint32_t day[philo::cal::kSourceColors] = {0x3d74ad, 0x2f8a63, 0xb85a63, 0xa87a22,
                                                          0x7a5fb0, 0x2a8a8f, 0xb86a3a, 0x5f6f80};
  static const uint32_t night[philo::cal::kSourceColors] = {0x9cc7ee, 0xa6dcc0, 0xf0a9b0, 0xf1d29a,
                                                            0xc9b6ee, 0x9fdcdc, 0xf3bf9a, 0xc4ced8};
  i = std::clamp(i, 0, philo::cal::kSourceColors - 1);
  return lv_color_hex(theme::night() ? night[i] : day[i]);
}

lv_color_t colorOf(const State& s, const Event& e) {
  return sourceColor(e.source < s.feeds.size() ? s.feeds[e.source].color : 0);
}

lv_obj_t* swatch(lv_obj_t* parent, lv_color_t c, int w, int h) {
  lv_obj_t* b = box(parent);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, w / 2, 0);
  lv_obj_set_style_bg_color(b, c, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  return b;
}

int64_t dayStart(int64_t t) {
  const time_t tt = time_t(t);
  struct tm lt;
  localtime_r(&tt, &lt);
  lt.tm_hour = lt.tm_min = lt.tm_sec = 0;
  lt.tm_isdst = -1;
  return int64_t(mktime(&lt));
}

std::string clockText(int64_t t, bool h24) {
  const time_t tt = time_t(t);
  struct tm lt;
  localtime_r(&tt, &lt);
  char b[16];
  if (h24) snprintf(b, sizeof b, "%02d:%02d", lt.tm_hour, lt.tm_min);
  else snprintf(b, sizeof b, "%d:%02d %s", lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
  return b;
}

std::string dayText(int64_t day, int64_t today, bool brief) {
  if (day == today) return "Today";
  if (day == dayStart(today + 36 * 3600)) return "Tomorrow";
  const time_t tt = time_t(day);
  struct tm lt;
  localtime_r(&tt, &lt);
  char b[40];
  strftime(b, sizeof b, brief ? "%a %b %e" : "%A, %B %e", &lt);
  return b;
}

// What goes in the time column for an event on `day`.
std::string whenText(const Event& e, int64_t day, int64_t now, bool h24) {
  if (e.allDay) return "All day";
  if (e.start <= now) return "Now";
  if (e.start < day) return e.end <= dayStart(day + 36 * 3600) ? "Until " + clockText(e.end, h24) : "All day";
  return clockText(e.start, h24);
}

lv_obj_t* text(lv_obj_t* parent, const lv_font_t* f, lv_color_t c, const std::string& s, int w) {
  lv_obj_t* l = label(parent, f, c, s.c_str());
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  if (w > 0) lv_obj_set_width(l, w);
  return l;
}

void renderNext(State& s, int64_t now) {
  lv_obj_clean(s.agenda);
  const int64_t today = dayStart(now);
  for (const Event& e : s.events) {
    if (e.end <= now) continue;
    const bool on = e.start <= now;
    const int64_t day = e.start < today ? today : dayStart(e.start);
    std::string when = on ? "Now" : dayText(day, today, true);
    if (!on && !e.allDay) when += "  " + clockText(e.start, s.h24);
    text(s.agenda, s.dayFont, on ? color::accent() : color::dim(), when, LV_PCT(100));
    lv_obj_t* r = row(s.agenda, 8);
    lv_obj_set_width(r, LV_PCT(100));
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    swatch(r, colorOf(s, e), 6, lv_font_get_line_height(s.eventFont) - 4);
    lv_obj_t* t = text(r, s.eventFont, on ? color::accent() : color::text(), e.title, 0);
    lv_obj_set_flex_grow(t, 1);
    return;
  }
  for (const Feed& f : s.feeds) {
    if (f.err.empty()) continue;
    text(s.agenda, s.dayFont, color::bad(), f.err, LV_PCT(100));
    return;
  }
  text(s.agenda, s.eventFont, color::dim(), "Nothing coming up", LV_PCT(100));
}

void renderAgenda(State& s, int64_t now) {
  lv_obj_clean(s.agenda);
  const int64_t today = dayStart(now);
  const int dayH = lv_font_get_line_height(s.dayFont) + 10, eventH = lv_font_get_line_height(s.eventFont) + 6;
  int used = 0, shown = 0;
  for (const Feed& f : s.feeds) {
    if (f.err.empty() || used + eventH > s.agendaH) continue;
    lv_obj_t* r = row(s.agenda, 12);
    lv_obj_set_width(r, LV_PCT(100));
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    swatch(r, sourceColor(f.color), 6, lv_font_get_line_height(s.dayFont) - 2);
    lv_obj_t* t = text(r, s.dayFont, color::bad(), f.err, 0);
    lv_obj_set_flex_grow(t, 1);
    used += eventH;
  }
  const bool errors = used > 0;
  int64_t lastDay = -1;
  for (const Event& e : s.events) {
    if (e.end <= now) continue;
    const int64_t day = e.start < today ? today : dayStart(e.start);
    const int need = eventH + (day != lastDay ? dayH : 0);
    if (used + need > s.agendaH) break;
    if (day != lastDay) {
      lv_obj_t* h = text(s.agenda, s.dayFont, day == today ? color::accent() : color::dim(), dayText(day, today, false), LV_PCT(100));
      if (shown || errors) lv_obj_set_style_pad_top(h, 10, 0);
      lastDay = day;
    }
    const bool on = !e.allDay && e.start <= now;
    lv_obj_t* r = row(s.agenda, 12);
    lv_obj_set_width(r, LV_PCT(100));
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    swatch(r, colorOf(s, e), 6, lv_font_get_line_height(s.eventFont) - 4);
    text(r, s.eventFont, on ? color::accent() : color::dim(), whenText(e, day, now, s.h24), s.timeW);
    lv_obj_t* t = text(r, s.eventFont, on ? color::accent() : color::text(), e.title, 0);
    lv_obj_set_flex_grow(t, 1);
    used += need;
    ++shown;
  }
  if (!shown) text(s.agenda, s.eventFont, color::dim(), "Nothing coming up", LV_PCT(100));
}

void renderGrid(State& s, int64_t now) {
  lv_obj_clean(s.grid);
  const time_t tt = time_t(now);
  struct tm lt;
  localtime_r(&tt, &lt);
  const int y = lt.tm_year + 1900, m = lt.tm_mon + 1;
  const int64_t first = philo::cal::localToUtc(y, m, 1, 0, 0, 0), next = philo::cal::localToUtc(y, m + 1, 1, 0, 0, 0);
  const time_t ft = time_t(first);
  struct tm fl;
  localtime_r(&ft, &fl);
  const int lead = fl.tm_wday;  // weeks start on Sunday
  const int daysIn =
      int(philo::cal::daysFromCivil(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1) - philo::cal::daysFromCivil(y, m, 1));
  std::map<int, std::vector<lv_color_t>> busy;  // day -> up to three source colours
  for (const Event& e : s.events) {
    for (int64_t d = std::max<int64_t>(dayStart(e.start), first); d < std::min<int64_t>(e.end, next); d = dayStart(d + 36 * 3600)) {
      const time_t dt = time_t(d);
      struct tm dl;
      localtime_r(&dt, &dl);
      std::vector<lv_color_t>& cs = busy[dl.tm_mday];
      const lv_color_t c = colorOf(s, e);
      bool seen = false;
      for (const lv_color_t& x : cs) seen = seen || lv_color_eq(x, c);
      if (!seen && cs.size() < 3) cs.push_back(c);
    }
  }

  char b[40];
  strftime(b, sizeof b, "%B %Y", &lt);
  lv_obj_t* title = text(s.grid, &lv_font_montserrat_28, color::text(), b, s.gridW);
  lv_obj_set_pos(title, 0, 0);
  const int top = lv_font_get_line_height(&lv_font_montserrat_28) + 12;
  const int rows = (lead + daysIn + 6) / 7;
  const int cw = s.gridW / 7, ch = std::min(cw, (s.gridH - top - 32) / rows);
  static const char* const wd[] = {"S", "M", "T", "W", "T", "F", "S"};
  for (int i = 0; i < 7; ++i) {
    lv_obj_t* l = label(s.grid, &lv_font_montserrat_16, color::dim(), wd[i]);
    lv_obj_set_width(l, cw);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(l, i * cw, top);
  }
  const lv_font_t* nf = ch >= 64 ? &lv_font_montserrat_28 : ch >= 48 ? &lv_font_montserrat_24 : &lv_font_montserrat_20;
  for (int d = 1; d <= daysIn; ++d) {
    const int slot = lead + d - 1;
    lv_obj_t* cell = box(s.grid);
    lv_obj_set_size(cell, cw - 6, ch - 6);
    lv_obj_set_pos(cell, (slot % 7) * cw + 3, top + 28 + (slot / 7) * ch + 3);
    lv_obj_set_style_radius(cell, LV_RADIUS_CIRCLE, 0);
    const bool today = d == lt.tm_mday;
    if (today) {
      lv_obj_set_style_bg_color(cell, color::accent(), 0);
      lv_obj_set_style_bg_opa(cell, LV_OPA_40, 0);
    }
    snprintf(b, sizeof b, "%d", d);
    const auto it = busy.find(d);
    lv_obj_t* n = label(cell, nf, color::text(), b);
    lv_obj_align(n, LV_ALIGN_CENTER, 0, it != busy.end() ? -4 : 0);
    if (it != busy.end()) {
      const int k = int(it->second.size());
      for (int i = 0; i < k; ++i) {
        lv_obj_t* dot = swatch(cell, it->second[i], 6, 6);
        lv_obj_align(dot, LV_ALIGN_BOTTOM_MID, (i * 2 - (k - 1)) * 5, -3);
      }
    }
  }
}

void tick(State& s) {
  bool changed = false;
  for (Feed& f : s.feeds) {
    feeds::Snapshot snap;
    if (!f.handle || !feeds::latest(f.handle, f.ver, snap)) continue;
    philo::cal::Events ev;
    std::string err;
    if (feeds::read(snap, err, [&](const std::string& j, std::string& e) { return philo::cal::eventsFromJson(j, ev, e); })) {
      f.events = std::move(ev);
      f.have = true;
      f.err.clear();
    } else {
      f.err = err;
    }
    changed = true;
  }
  if (changed) {
    std::vector<philo::cal::Events> lists;
    bool any = false;
    for (const Feed& f : s.feeds) {
      lists.push_back(f.events);
      any = any || f.have;
    }
    s.events = philo::cal::mergeEvents(lists, kMaxShown);
    if (any) s.have = true;
    // With nothing loaded yet, the first problem is the one to show.
    if (!s.have)
      for (const Feed& f : s.feeds)
        if (!f.err.empty()) {
          s.err = f.err;
          break;
        }
    s.gridDirty = s.dirty = true;
  }
  if (!net::timeSet()) {
    if (!s.waitingTime) {
      lv_obj_clean(s.agenda);
      text(s.agenda, s.eventFont, color::dim(), "Waiting for network time", LV_PCT(100));
      s.waitingTime = true;
    }
    return;
  }
  s.waitingTime = false;
  const int64_t now = int64_t(time(nullptr));
  const int minute = int(now / 60);
  if (minute != s.lastMinute) {
    s.lastMinute = minute;
    s.dirty = true;
  }
  if (!s.dirty) return;
  s.dirty = false;
  if (!s.have) {
    lv_obj_clean(s.agenda);
    text(s.agenda, s.eventFont, color::dim(), s.err.empty() ? "Loading..." : s.err, LV_PCT(100));
    lv_label_set_long_mode(lv_obj_get_child(s.agenda, 0), LV_LABEL_LONG_MODE_WRAP);
  } else if (s.small) {
    renderNext(s, now);
  } else {
    renderAgenda(s, now);
  }
  if (s.grid) {
    const int today = int(philo::cal::daysFromCivil(1970, 1, 1) + dayStart(now) / 86400);
    if (today != s.gridDay || s.gridDirty) {
      s.gridDay = today;
      s.gridDirty = false;
      renderGrid(s, now);
    }
  }
}

lv_obj_t* panel(lv_obj_t* parent, int w, int h) {
  lv_obj_t* b = box(parent);
  lv_obj_set_size(b, w, h);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(b, 4, 0);
  return b;
}

Tick calendarWidget(lv_obj_t* card, const Ctx& c) {
  auto s = std::make_shared<State>();
  s->h24 = c.flag("hour24");
  s->small = c.small();
  s->dayFont = c.small() ? &lv_font_montserrat_16 : c.big() ? &lv_font_montserrat_20 : &lv_font_montserrat_16;
  s->eventFont = c.small() ? &lv_font_montserrat_20 : c.big() ? &lv_font_montserrat_24 : &lv_font_montserrat_20;
  lv_point_t sz;
  lv_text_get_size(&sz, s->h24 ? "Until 00:00" : "Until 12:00 PM", s->eventFont, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  s->timeW = sz.x + 4;

  column(card, 8);
  std::string title = c.str("title");
  header(card, c, title.empty() ? "Calendar" : title.c_str());
  const int bodyH = c.h - lv_font_get_line_height(titleFont(c)) - 8;
  if (c.size == Size::Full) {
    lv_obj_t* body = box(card);
    lv_obj_set_size(body, c.w, bodyH);
    lv_obj_set_flex_flow(body, c.portrait ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(body, 28, 0);
    if (c.portrait) {
      s->gridW = c.w;
      s->gridH = std::min(bodyH * 45 / 100, c.w);
      s->agendaH = bodyH - s->gridH - 28;
    } else {
      s->gridW = c.w * 45 / 100;
      s->gridH = bodyH;
      s->agendaH = bodyH;
    }
    s->grid = box(body);
    lv_obj_set_size(s->grid, s->gridW, s->gridH);
    s->agenda = panel(body, c.portrait ? c.w : c.w - s->gridW - 28, s->agendaH);
  } else {
    s->agendaH = bodyH;
    s->agenda = panel(card, c.w, bodyH);
  }

  std::vector<philo::cal::Source> sources;
  const std::string list = c.str("sources");
  if (list.empty()) {
    philo::cal::Source one;  // set up before there were several
    one.account = c.str("account");
    one.calendar = c.str("calendar");
    one.url = c.str("url");
    sources.push_back(one);
  } else if (!philo::cal::parseSources(list, sources, s->err)) {
    sources.clear();
  } else if (sources.empty()) {
    s->err = "Add a calendar in the widget's options";
  }
  for (const philo::cal::Source& src : sources) {
    Feed f;
    f.color = src.color;
    f.handle = feeds::subscribe(calendars::feed(src.account, src.calendar, src.url, int(c.num("days")), s->grid != nullptr));
    s->feeds.push_back(std::move(f));
  }
  return [s]() { tick(*s); };
}

}  // namespace

PHILO_WIDGET("calendar", "Calendar",
             "Upcoming events from an iCal link, iCloud or another CalDAV server, Google or Microsoft", kAllSizes,
             R"([{"key":"title","label":"Title","type":"text","default":"Calendar","maxLen":40},
                 {"key":"sources","label":"Calendars","type":"textarea","default":"","maxLen":900,"ui":"calSources"},
                 {"key":"account","label":"Account","type":"text","default":"","maxLen":16,"ui":"calAccount"},
                 {"key":"url","label":"iCal link","type":"text","default":"","maxLen":512,"ui":"calUrl"},
                 {"key":"calendar","label":"Calendar","type":"text","default":"","maxLen":512,"ui":"calCalendar"},
                 {"key":"days","label":"Days ahead","type":"number","default":14,"min":1,"max":60},
                 {"key":"hour24","label":"24-hour times","type":"bool","default":false}])",
             calendarWidget);
