// SPDX-License-Identifier: GPL-3.0-or-later
#include "config.h"

#include <ArduinoJson.h>

#include <cstring>

#include "widget_types.h"

namespace philo {

namespace {

constexpr const char* kSizeNames[] = {"full", "half", "quarter", "eighth"};
constexpr size_t kMaxText = 64;

PageCfg page(std::initializer_list<std::pair<const char*, Size>> items) {
  PageCfg p;
  for (auto& [type, size] : items) p.widgets.push_back({type, size});
  return p;
}

bool textField(JsonVariantConst v, const char* key, std::string& out, std::string& err) {
  if (v.isNull()) return true;
  if (!v.is<const char*>()) {
    err = std::string(key) + " must be text";
    return false;
  }
  const char* s = v.as<const char*>();
  if (std::strlen(s) > kMaxText) {
    err = std::string(key) + " is too long";
    return false;
  }
  out = s;
  return true;
}

bool intField(JsonVariantConst v, const char* key, int lo, int hi, int& out, std::string& err) {
  if (v.isNull()) return true;
  if (!v.is<int>() || v.as<int>() < lo || v.as<int>() > hi) {
    err = std::string(key) + " must be " + std::to_string(lo) + ".." + std::to_string(hi);
    return false;
  }
  out = v.as<int>();
  return true;
}

}  // namespace

const char* sizeName(Size s) { return kSizeNames[static_cast<int>(s) & 3]; }

bool sizeFromName(std::string_view name, Size& out) {
  for (int i = 0; i < 4; ++i) {
    if (name == kSizeNames[i]) {
      out = static_cast<Size>(i);
      return true;
    }
  }
  return false;
}

int sizeCells(Size s) {
  switch (s) {
    case Size::Full: return 8;
    case Size::Half: return 4;
    case Size::Quarter: return 2;
    default: return 1;
  }
}

bool atFits(Size s, int at) {
  if (at < 0 || at > 7) return false;
  switch (s) {
    case Size::Full: return at == 0;
    case Size::Half: return at % 4 == 0;
    case Size::Quarter: return at % 2 == 0;
    default: return true;
  }
}

static bool validWidgetId(std::string_view id) {
  if (id.empty() || id.size() > 32) return false;
  for (char ch : id)
    if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
  return true;
}

const char* themeName(Theme t) {
  switch (t) {
    case Theme::Day: return "day";
    case Theme::Night: return "night";
    default: return "auto";
  }
}

bool themeFromName(std::string_view name, Theme& out) {
  for (Theme t : {Theme::Day, Theme::Night, Theme::Auto})
    if (name == themeName(t)) {
      out = t;
      return true;
    }
  return false;
}

bool nightAt(Theme t, int hour) {
  if (t != Theme::Auto) return t == Theme::Night;
  return hour >= 0 && (hour >= 20 || hour < 7);
}

Config defaultConfig() {
  Config c;
  c.pages = {
      page({{"clock", Size::Half}, {"weather", Size::Quarter}, {"system", Size::Quarter}}),
      page({{"stocks", Size::Half}, {"github", Size::Half}}),
  };
  return c;
}

std::string toJson(const Config& c, bool secrets) {
  JsonDocument d;
  if (c.rotation == kRotationAuto)
    d["rotation"] = "auto";
  else
    d["rotation"] = c.rotation;
  d["brightness"] = c.brightness;
  d["theme"] = themeName(c.theme);
  d["cycle"] = c.cycleSec;
  d["bgOpacity"] = c.bgOpacity;
  d["tz"] = c.tz;
  d["autoUpdate"] = c.autoUpdate;
  JsonObject w = d["wifi"].to<JsonObject>();
  w["ssid"] = c.ssid;
  if (secrets)
    w["pass"] = c.pass;
  else
    w["hasPass"] = !c.pass.empty();
  JsonArray pages = d["pages"].to<JsonArray>();
  for (const PageCfg& p : c.pages) {
    JsonArray ws = pages.add<JsonObject>()["widgets"].to<JsonArray>();
    for (const WidgetCfg& wc : p.widgets) {
      JsonObject o = ws.add<JsonObject>();
      o["type"] = wc.type;
      o["size"] = sizeName(wc.size);
      if (!wc.options.empty()) o["options"] = serialized(wc.options);
      if (wc.at != kAtAuto) o["at"] = wc.at;
    }
  }
  std::string out;
  serializeJson(d, out);
  return out;
}

bool fromJson(std::string_view json, Config& out, std::string& err) {
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size()) != DeserializationError::Ok || !d.is<JsonObject>()) {
    err = "Not valid JSON";
    return false;
  }
  Config c = out;
  JsonVariantConst rot = d["rotation"];
  if (rot.is<const char*>() && std::strcmp(rot.as<const char*>(), "auto") == 0)
    c.rotation = kRotationAuto;
  else if (!intField(rot, "rotation", 0, 3, c.rotation, err))
    return false;
  if (!intField(d["brightness"], "brightness", 5, 100, c.brightness, err) ||
      !intField(d["cycle"], "cycle", 0, 3600, c.cycleSec, err) ||
      !intField(d["bgOpacity"], "bgOpacity", 0, 100, c.bgOpacity, err) || !textField(d["tz"], "tz", c.tz, err))
    return false;
  JsonVariantConst autoUpdate = d["autoUpdate"];
  if (!autoUpdate.isNull()) {
    if (!autoUpdate.is<bool>()) {
      err = "autoUpdate must be true or false";
      return false;
    }
    c.autoUpdate = autoUpdate.as<bool>();
  }
  JsonVariantConst theme = d["theme"];
  if (!theme.isNull() && (!theme.is<const char*>() || !themeFromName(theme.as<const char*>(), c.theme))) {
    err = "theme must be day, night or auto";
    return false;
  }
  JsonVariantConst wifi = d["wifi"];
  if (!wifi.isNull()) {
    if (!wifi.is<JsonObjectConst>()) {
      err = "wifi must be an object";
      return false;
    }
    if (!textField(wifi["ssid"], "ssid", c.ssid, err) || !textField(wifi["pass"], "pass", c.pass, err))
      return false;
    if (c.ssid.size() > 32) {
      err = "ssid is too long";
      return false;
    }
  }
  JsonVariantConst pages = d["pages"];
  if (!pages.isNull()) {
    if (!pages.is<JsonArrayConst>()) {
      err = "pages must be a list";
      return false;
    }
    c.pages.clear();
    for (JsonVariantConst p : pages.as<JsonArrayConst>()) {
      if (c.pages.size() == kMaxPages) break;
      JsonVariantConst ws = p["widgets"];
      if (!ws.is<JsonArrayConst>() || ws.size() > kMaxWidgetsPerPage) {
        err = "each page needs a widgets list of at most " + std::to_string(kMaxWidgetsPerPage);
        return false;
      }
      PageCfg pc;
      for (JsonVariantConst w : ws.as<JsonArrayConst>()) {
        const char* type = w["type"] | "";
        const char* size = w["size"] | "";
        WidgetCfg wc;
        if (!validWidgetId(type)) {
          err = std::string("bad widget type \"") + type + "\"";
          return false;
        }
        if (!sizeFromName(size, wc.size)) {
          err = std::string("unknown size \"") + size + "\"";
          return false;
        }
        JsonVariantConst at = w["at"];
        if (!at.isNull()) {
          if (!at.is<int>() || !atFits(wc.size, at.as<int>())) {
            err = std::string(type) + " can't sit at " + (at.is<int>() ? std::to_string(at.as<int>()) : "that spot");
            return false;
          }
          wc.at = at.as<int>();
        }
        JsonVariantConst opts = w["options"];
        if (!opts.isNull()) serializeJson(opts, wc.options);
        // A type this firmware doesn't know (an older or newer one wrote it)
        // is kept as is, so going back and forth loses nothing.
        if (const WidgetType* t = findWidgetType(type)) {
          if (!sizeAllowed(*t, wc.size)) {
            err = std::string(t->name) + " can't be " + size;
            return false;
          }
          if (!wc.options.empty() && !checkOptions(*t, wc.options, err)) return false;
        } else if (wc.options.size() > kMaxOptionsBytes) {
          err = "options are too big";
          return false;
        }
        wc.type = type;
        pc.widgets.push_back(std::move(wc));
      }
      c.pages.push_back(std::move(pc));
    }
  }
  out = std::move(c);
  return true;
}

}  // namespace philo
