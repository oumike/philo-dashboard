// SPDX-License-Identifier: GPL-3.0-or-later
// Runs a Lua widget script (src/scripts.h): one sandboxed Lua state per
// widget on screen, with the w API from docs/WIDGETS.md.
#include "widgets/lua_widget.h"

#include <Arduino.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

#include "feed_data.h"
#include "feeds.h"
#include "luaw.h"
#include "scripts.h"

namespace widgets {
namespace {

using namespace ui;

constexpr luaw::Limits kLimits{512 * 1024, 200};
constexpr uint32_t kTickBudgetMs = 50;
constexpr int kMaxFeeds = 8;
constexpr const char* kObjMeta = "philo.obj";
constexpr const char* kFeedMeta = "philo.feed";
constexpr const char* kInstKey = "philo.instance";

struct Instance {
  luaw::Vm vm{kLimits, scripts::luaClock, scripts::luaRealloc};
  lv_obj_t* card = nullptr;
  Ctx ctx;
  bool alive = true;  // the card still exists
  bool failed = false;
  int tickRef = LUA_NOREF;
  int wRef = LUA_NOREF;
  int feeds = 0;

  ~Instance() {
    if (alive && card) lv_obj_remove_event_cb_with_user_data(card, onCardDeleted, this);
  }
  static void onCardDeleted(lv_event_t* e) { static_cast<Instance*>(lv_event_get_user_data(e))->alive = false; }
};

enum class Kind : uint8_t { Label, Box, Bar, Chart };

struct Obj {
  lv_obj_t* obj;
  Kind kind;
  lv_chart_series_t* ser;
};

struct FeedUd {
  bool live = true;  // until __gc
  feeds::Handle feed;
  uint32_t ver = 0, seen = 0, jsonVer = 0;
  int jsonRef = LUA_NOREF;
  feeds::Snapshot snap;
};

Instance& inst(lua_State* L) {
  lua_getfield(L, LUA_REGISTRYINDEX, kInstKey);
  auto* i = static_cast<Instance*>(lua_touserdata(L, -1));
  lua_pop(L, 1);
  if (!i->alive) luaL_error(L, "the widget is gone");
  return *i;
}

// Lets both w.label(...) and w:label(...) work: the first argument after w.
int firstArg(lua_State* L) {
  Instance& i = inst(L);
  if (lua_istable(L, 1)) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, i.wRef);
    const bool self = lua_rawequal(L, 1, -1);
    lua_pop(L, 1);
    if (self) return 2;
  }
  return 1;
}

const lv_font_t* fontNamed(lua_State* L, const std::string& n) {
  const char* name = n.c_str();
  static const struct {
    const char* name;
    const lv_font_t* font;
  } kFonts[] = {
      {"small", &lv_font_montserrat_16}, {"body", &lv_font_montserrat_20}, {"large", &lv_font_montserrat_28},
      {"huge", &lv_font_montserrat_40},  {"giant", &lv_font_montserrat_48}, {"num", &philo_num_48},
      {"bignum", &philo_num_96},         {"hugenum", &philo_num_180},
  };
  if (!strcmp(name, "title")) return titleFont(inst(L).ctx);
  for (auto& f : kFonts)
    if (!strcmp(name, f.name)) return f.font;
  luaL_error(L, "no font \"%s\" (small, body, large, title, huge, giant, num, bignum, hugenum)", name);
  return nullptr;
}

lv_color_t colorNamed(lua_State* L, const std::string& n) {
  const char* name = n.c_str();
  static const struct {
    const char* name;
    lv_color_t (*get)();
  } kColors[] = {{"text", color::text}, {"dim", color::dim},   {"accent", color::accent},
                 {"good", color::good}, {"bad", color::bad},   {"warn", color::warn}};
  for (auto& c : kColors)
    if (!strcmp(name, c.name)) return c.get();
  luaL_error(L, "no colour \"%s\" (text, dim, accent, good, bad, warn)", name);
  return color::text();
}

// opts helpers: the table at idx, or none. Strings are copied out: a popped
// Lua string can be collected.
std::string optStr(lua_State* L, int idx, const char* key, const char* def) {
  if (!lua_istable(L, idx)) return def;
  lua_getfield(L, idx, key);
  std::string s = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : def;
  lua_pop(L, 1);
  return s;
}
double optNum(lua_State* L, int idx, const char* key, double def) {
  if (!lua_istable(L, idx)) return def;
  lua_getfield(L, idx, key);
  const double v = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : def;
  lua_pop(L, 1);
  return v;
}
bool optBool(lua_State* L, int idx, const char* key, bool def) {
  if (!lua_istable(L, idx)) return def;
  lua_getfield(L, idx, key);
  const bool v = lua_isnil(L, -1) ? def : lua_toboolean(L, -1);
  lua_pop(L, 1);
  return v;
}

Obj* toObj(lua_State* L, int idx) {
  Obj* o = static_cast<Obj*>(luaL_checkudata(L, idx, kObjMeta));
  inst(L);  // errors when the card is gone
  return o;
}

lv_obj_t* parentOf(lua_State* L, int opts) {
  Instance& i = inst(L);
  if (!lua_istable(L, opts)) return i.card;
  lua_getfield(L, opts, "parent");
  lv_obj_t* p = i.card;
  if (!lua_isnil(L, -1)) {
    Obj* o = toObj(L, -1);
    if (o->kind != Kind::Box) luaL_error(L, "parent must be a row or column");
    p = o->obj;
  }
  lua_pop(L, 1);
  return p;
}

void pushObj(lua_State* L, lv_obj_t* obj, Kind kind, lv_chart_series_t* ser = nullptr) {
  auto* o = static_cast<Obj*>(lua_newuserdatauv(L, sizeof(Obj), 0));
  *o = {obj, kind, ser};
  luaL_setmetatable(L, kObjMeta);
}

void commonOpts(lua_State* L, int opts, lv_obj_t* obj) {
  if (optBool(L, opts, "grow", false)) lv_obj_set_flex_grow(obj, 1);
  const double h = optNum(L, opts, "height", 0);
  if (h > 0) lv_obj_set_height(obj, int(h));
}

// ---- builders --------------------------------------------------------------------

int wLabel(lua_State* L) {
  const int a = firstArg(L), opts = a + 1;
  const char* text = luaL_optstring(L, a, "");
  lv_obj_t* l = label(parentOf(L, opts), fontNamed(L, optStr(L, opts, "font", "body")),
                      colorNamed(L, optStr(L, opts, "color", "text")), text);
  // wrap = true: wrap lines; wrap = "dots": one line cut with "..."
  const bool dots = optStr(L, opts, "wrap", "") == "dots";
  if (dots || optBool(L, opts, "wrap", false)) {
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, dots ? LV_LABEL_LONG_MODE_DOTS : LV_LABEL_LONG_MODE_WRAP);
  }
  const std::string align = optStr(L, opts, "align", "left");
  if (align == "center") lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  else if (align == "right") lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
  commonOpts(L, opts, l);
  pushObj(L, l, Kind::Label);
  return 1;
}

int wHeader(lua_State* L) {
  const int a = firstArg(L);
  Instance& i = inst(L);
  pushObj(L, header(i.card, i.ctx, luaL_optstring(L, a, "")), Kind::Label);
  return 1;
}

lv_flex_align_t alignNamed(lua_State* L, const std::string& n) {
  const char* name = n.c_str();
  static const struct {
    const char* name;
    lv_flex_align_t a;
  } kAligns[] = {{"start", LV_FLEX_ALIGN_START},
                 {"center", LV_FLEX_ALIGN_CENTER},
                 {"end", LV_FLEX_ALIGN_END},
                 {"between", LV_FLEX_ALIGN_SPACE_BETWEEN},
                 {"around", LV_FLEX_ALIGN_SPACE_AROUND},
                 {"evenly", LV_FLEX_ALIGN_SPACE_EVENLY}};
  for (auto& x : kAligns)
    if (!strcmp(name, x.name)) return x.a;
  luaL_error(L, "no alignment \"%s\" (start, center, end, between, around, evenly)", name);
  return LV_FLEX_ALIGN_START;
}

int makeBox(lua_State* L, bool isRow) {
  const int opts = firstArg(L);
  lv_obj_t* b = box(parentOf(L, opts));
  lv_obj_set_size(b, isRow ? LV_PCT(100) : LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  if (optBool(L, opts, "full", isRow)) lv_obj_set_width(b, LV_PCT(100));
  lv_obj_set_flex_flow(b, isRow ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
  const int gap = int(optNum(L, opts, "gap", isRow ? 12 : 8));
  lv_obj_set_style_pad_column(b, gap, 0);
  lv_obj_set_style_pad_row(b, gap, 0);
  const lv_flex_align_t cross = alignNamed(L, optStr(L, opts, "cross", isRow ? "center" : "start"));
  lv_obj_set_flex_align(b, alignNamed(L, optStr(L, opts, "align", isRow ? "between" : "start")), cross, cross);
  commonOpts(L, opts, b);
  pushObj(L, b, Kind::Box);
  return 1;
}
int wRow(lua_State* L) { return makeBox(L, true); }
int wColumn(lua_State* L) { return makeBox(L, false); }

int wBar(lua_State* L) {
  const int opts = firstArg(L);
  lv_obj_t* b = lv_bar_create(parentOf(L, opts));
  lv_obj_set_size(b, LV_PCT(100), 14);
  lv_bar_set_range(b, int(optNum(L, opts, "min", 0)), int(optNum(L, opts, "max", 100)));
  lv_bar_set_value(b, int(optNum(L, opts, "value", 0)), LV_ANIM_OFF);
  lv_obj_set_style_bg_color(b, color::raised(), LV_PART_MAIN);
  lv_obj_set_style_bg_color(b, colorNamed(L, optStr(L, opts, "color", "accent")), LV_PART_INDICATOR);
  commonOpts(L, opts, b);
  pushObj(L, b, Kind::Bar);
  return 1;
}

int wChart(lua_State* L) {
  const int opts = firstArg(L);
  lv_obj_t* chart = lv_chart_create(parentOf(L, opts));
  lv_obj_set_width(chart, LV_PCT(100));
  lv_obj_set_style_min_height(chart, 60, 0);
  lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(chart, 2);
  lv_chart_set_div_line_count(chart, 3, 0);
  lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(chart, 0, 0);
  lv_obj_set_style_line_color(chart, color::raised(), LV_PART_MAIN);
  lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);
  lv_obj_set_style_line_width(chart, 4, LV_PART_ITEMS);
  lv_chart_series_t* ser =
      lv_chart_add_series(chart, colorNamed(L, optStr(L, opts, "color", "accent")), LV_CHART_AXIS_PRIMARY_Y);
  lv_chart_set_all_values(chart, ser, LV_CHART_POINT_NONE);
  if (optNum(L, opts, "height", 0) <= 0 && !optBool(L, opts, "grow", false)) lv_obj_set_flex_grow(chart, 1);
  commonOpts(L, opts, chart);
  pushObj(L, chart, Kind::Chart, ser);
  return 1;
}

// ---- object methods -----------------------------------------------------------

int objText(lua_State* L) {
  Obj* o = toObj(L, 1);
  if (o->kind != Kind::Label) return luaL_error(L, "text() is for labels");
  size_t n;
  const char* s = luaL_tolstring(L, 2, &n);
  lv_label_set_text(o->obj, s);
  lua_settop(L, 1);
  return 1;
}

int objColor(lua_State* L) {
  Obj* o = toObj(L, 1);
  const lv_color_t c = colorNamed(L, luaL_checkstring(L, 2));
  if (o->kind == Kind::Label) lv_obj_set_style_text_color(o->obj, c, 0);
  else if (o->kind == Kind::Bar) lv_obj_set_style_bg_color(o->obj, c, LV_PART_INDICATOR);
  else if (o->kind == Kind::Chart) lv_chart_set_series_color(o->obj, o->ser, c);
  else return luaL_error(L, "color() is for labels, bars and charts");
  lua_settop(L, 1);
  return 1;
}

int objFont(lua_State* L) {
  Obj* o = toObj(L, 1);
  if (o->kind != Kind::Label) return luaL_error(L, "font() is for labels");
  lv_obj_set_style_text_font(o->obj, fontNamed(L, luaL_checkstring(L, 2)), 0);
  lua_settop(L, 1);
  return 1;
}

int objValue(lua_State* L) {
  Obj* o = toObj(L, 1);
  if (o->kind != Kind::Bar) return luaL_error(L, "value() is for bars");
  lv_bar_set_value(o->obj, int(luaL_checknumber(L, 2)), LV_ANIM_OFF);
  lua_settop(L, 1);
  return 1;
}

int objShow(lua_State* L) {
  Obj* o = toObj(L, 1);
  if (lua_isnone(L, 2) || lua_toboolean(L, 2)) lv_obj_remove_flag(o->obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o->obj, LV_OBJ_FLAG_HIDDEN);
  lua_settop(L, 1);
  return 1;
}

// chart:points({1, 2, 3}): scales to fit (numbers only; others are skipped).
int objPoints(lua_State* L) {
  Obj* o = toObj(L, 1);
  if (o->kind != Kind::Chart) return luaL_error(L, "points() is for charts");
  luaL_checktype(L, 2, LUA_TTABLE);
  std::vector<double> v;
  const lua_Integer n = std::min<lua_Integer>(luaL_len(L, 2), 500);
  for (lua_Integer k = 1; k <= n; ++k) {
    if (lua_rawgeti(L, 2, k) == LUA_TNUMBER) v.push_back(lua_tonumber(L, -1));
    lua_pop(L, 1);
  }
  if (v.size() < 2) {
    lv_chart_set_all_values(o->obj, o->ser, LV_CHART_POINT_NONE);
    lua_settop(L, 1);
    return 1;
  }
  const auto [lo, hi] = std::minmax_element(v.begin(), v.end());
  const double span = std::max(*hi - *lo, std::max(std::abs(*hi), 1.0) * 1e-3);
  const double scale = 10000 / span;  // to 0..10000 so small values keep detail
  lv_chart_set_axis_range(o->obj, LV_CHART_AXIS_PRIMARY_Y, -500, 10500);
  lv_chart_set_point_count(o->obj, v.size());
  for (size_t k = 0; k < v.size(); ++k)
    lv_chart_set_value_by_id(o->obj, o->ser, k, int32_t((v[k] - *lo) * scale));
  lv_chart_refresh(o->obj);
  lua_settop(L, 1);
  return 1;
}

// ---- feeds ----------------------------------------------------------------------

FeedUd* toFeed(lua_State* L) {
  auto* f = static_cast<FeedUd*>(luaL_checkudata(L, 1, kFeedMeta));
  if (!f->live) luaL_error(L, "the feed is closed");
  feeds::latest(f->feed, f->ver, f->snap);
  return f;
}

int wFetch(lua_State* L) {
  const int a = firstArg(L);
  Instance& i = inst(L);
  std::string url = luaL_checkstring(L, a);
  if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0)
    return luaL_error(L, "fetch: the URL must start with https:// or http://");
  if (i.feeds >= kMaxFeeds) return luaL_error(L, "fetch: at most %d feeds per widget", kMaxFeeds);
  feeds::Request r;
  r.url = url;
  r.everySec = uint32_t(std::clamp<lua_Integer>(luaL_optinteger(L, a + 1, 600), philo::kMinFeedSec, philo::kMaxFeedSec));
  if (lua_istable(L, a + 2)) {
    lua_pushnil(L);
    while (lua_next(L, a + 2)) {
      if (lua_type(L, -2) == LUA_TSTRING && lua_isstring(L, -1))
        r.headers.emplace_back(lua_tostring(L, -2), lua_tostring(L, -1));
      lua_pop(L, 1);
    }
  }
  auto* f = new (lua_newuserdatauv(L, sizeof(FeedUd), 0)) FeedUd;
  luaL_setmetatable(L, kFeedMeta);
  f->feed = feeds::subscribe(r);
  ++i.feeds;
  return 1;
}

int feedGc(lua_State* L) {
  auto* f = static_cast<FeedUd*>(luaL_checkudata(L, 1, kFeedMeta));
  if (f->live) {
    f->live = false;
    f->~FeedUd();
  }
  return 0;
}

int feedOk(lua_State* L) {
  lua_pushboolean(L, toFeed(L)->snap.ok());
  return 1;
}

int feedChanged(lua_State* L) {
  FeedUd* f = toFeed(L);
  lua_pushboolean(L, f->snap.version != f->seen);
  f->seen = f->snap.version;
  return 1;
}

int feedError(lua_State* L) {
  FeedUd* f = toFeed(L);
  if (f->snap.version == 0) lua_pushnil(L);
  else if (f->snap.error.empty()) lua_pushnil(L);
  else lua_pushstring(L, f->snap.error.c_str());
  return 1;
}

int feedStatus(lua_State* L) {
  lua_pushinteger(L, toFeed(L)->snap.status);
  return 1;
}

int feedText(lua_State* L) {
  FeedUd* f = toFeed(L);
  if (f->snap.body) lua_pushlstring(L, f->snap.body->data(), f->snap.body->size());
  else lua_pushnil(L);
  return 1;
}

int feedAge(lua_State* L) {
  FeedUd* f = toFeed(L);
  if (!f->snap.fetchedMs) lua_pushnil(L);
  else lua_pushinteger(L, (millis() - f->snap.fetchedMs) / 1000);
  return 1;
}

// The body as Lua tables, decoded once per fetch; nil and why when it isn't JSON.
int feedJson(lua_State* L) {
  FeedUd* f = toFeed(L);
  if (!f->snap.body) {
    lua_pushnil(L);
    lua_pushstring(L, f->snap.error.empty() ? "no data yet" : f->snap.error.c_str());
    return 2;
  }
  if (f->jsonRef != LUA_NOREF && f->jsonVer == f->snap.version) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, f->jsonRef);
    return 1;
  }
  lua_getglobal(L, "json");
  lua_getfield(L, -1, "decode");
  lua_pushlstring(L, f->snap.body->data(), f->snap.body->size());
  lua_call(L, 1, 2);
  if (lua_isnil(L, -2)) return 2;
  lua_pop(L, 1);
  luaL_unref(L, LUA_REGISTRYINDEX, f->jsonRef);
  lua_pushvalue(L, -1);
  f->jsonRef = luaL_ref(L, LUA_REGISTRYINDEX);
  f->jsonVer = f->snap.version;
  return 1;
}

// ---- setup ----------------------------------------------------------------------

void openApi(lua_State* L, Instance& i) {
  lua_pushlightuserdata(L, &i);
  lua_setfield(L, LUA_REGISTRYINDEX, kInstKey);

  static const luaL_Reg objMethods[] = {{"text", objText},   {"color", objColor}, {"font", objFont},
                                        {"value", objValue}, {"show", objShow},   {"points", objPoints},
                                        {nullptr, nullptr}};
  // __metatable hides the metatables from getmetatable(), so scripts can't
  // call or change __gc and __index.
  luaL_newmetatable(L, kObjMeta);
  lua_pushliteral(L, "locked");
  lua_setfield(L, -2, "__metatable");
  luaL_newlib(L, objMethods);
  lua_setfield(L, -2, "__index");
  lua_pop(L, 1);

  static const luaL_Reg feedMethods[] = {{"ok", feedOk},     {"changed", feedChanged}, {"error", feedError},
                                         {"status", feedStatus}, {"text", feedText},   {"json", feedJson},
                                         {"age", feedAge},   {nullptr, nullptr}};
  luaL_newmetatable(L, kFeedMeta);
  lua_pushliteral(L, "locked");
  lua_setfield(L, -2, "__metatable");
  luaL_newlib(L, feedMethods);
  lua_setfield(L, -2, "__index");
  lua_pushcfunction(L, feedGc);
  lua_setfield(L, -2, "__gc");
  lua_pop(L, 1);

  static const luaL_Reg wFns[] = {{"label", wLabel}, {"header", wHeader}, {"row", wRow},     {"column", wColumn},
                                  {"bar", wBar},     {"chart", wChart},   {"fetch", wFetch}, {nullptr, nullptr}};
  luaL_newlib(L, wFns);
  const Ctx& c = i.ctx;
  lua_pushstring(L, philo::sizeName(c.size));
  lua_setfield(L, -2, "size");
  lua_pushinteger(L, c.w);
  lua_setfield(L, -2, "width");
  lua_pushinteger(L, c.h);
  lua_setfield(L, -2, "height");
  lua_pushboolean(L, c.portrait);
  lua_setfield(L, -2, "portrait");
  lua_pushboolean(L, c.small());
  lua_setfield(L, -2, "small");
  lua_pushboolean(L, c.big());
  lua_setfield(L, -2, "big");
  luaw::pushJson(L, c.opts.as<JsonVariantConst>());
  lua_setfield(L, -2, "opt");
  lua_pushvalue(L, -1);
  i.wRef = luaL_ref(L, LUA_REGISTRYINDEX);
}

// Builds w and runs create(w), all inside one pcall: any of it can error.
int start(lua_State* L) {
  Instance& i = *static_cast<Instance*>(lua_touserdata(L, 1));
  openApi(L, i);
  lua_getglobal(L, "create");
  lua_insert(L, -2);
  lua_call(L, 1, 1);
  if (lua_isfunction(L, -1)) i.tickRef = luaL_ref(L, LUA_REGISTRYINDEX);
  return 0;
}

void fail(Instance& i, const std::string& err) {
  i.failed = true;
  Serial.printf("[lua] widget failed: %s\n", err.c_str());
  if (!i.alive) return;
  // Hide what the script made (deleting could pull objects from under an
  // LVGL event) and say what went wrong.
  for (uint32_t k = 0; k < lv_obj_get_child_count(i.card); ++k)
    lv_obj_add_flag(lv_obj_get_child(i.card, k), LV_OBJ_FLAG_HIDDEN);
  lv_obj_t* l = label(i.card, &lv_font_montserrat_16, color::bad(), ("Script error: " + err).c_str());
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
}

void tick(Instance& i) {
  if (i.failed || !i.alive || i.tickRef == LUA_NOREF) return;
  lua_State* L = i.vm.L();
  lua_rawgeti(L, LUA_REGISTRYINDEX, i.tickRef);
  std::string err;
  if (!i.vm.call(0, 0, err)) fail(i, err);
}

}  // namespace

Tick createLua(const std::string& id, lv_obj_t* card, const Ctx& c) {
  auto i = std::make_shared<Instance>();
  i->card = card;
  i->ctx = c;
  lv_obj_add_event_cb(card, Instance::onCardDeleted, LV_EVENT_DELETE, i.get());
  column(card, c.small() ? 4 : 8);

  std::string src, err;
  if (!i->vm.ok()) err = "out of memory";
  else if (!scripts::source(id, src)) err = "can't read the script";
  else if (i->vm.run(src, ("=" + id).c_str(), err)) {
    lua_State* L = i->vm.L();
    lua_pushcfunction(L, start);
    lua_pushlightuserdata(L, i.get());
    i->vm.call(1, 0, err);
  }
  if (!err.empty()) {
    fail(*i, err);
    return nullptr;
  }
  i->vm.setBudget(kTickBudgetMs);
  if (i->tickRef == LUA_NOREF) {
    // Nothing to tick, but the state must live as long as the card.
    return [i]() {};
  }
  return [i]() { tick(*i); };
}

}  // namespace widgets
