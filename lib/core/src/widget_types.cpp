// SPDX-License-Identifier: GPL-3.0-or-later
#include "widget_types.h"

#include <ArduinoJson.h>

#include <cstring>

namespace philo {
namespace {

std::vector<WidgetType>& registry() {
  static std::vector<WidgetType> r;  // filled during static init
  return r;
}

JsonDocument schema(const WidgetType& t) {
  JsonDocument d;
  if (deserializeJson(d, t.options ? t.options : "[]") != DeserializationError::Ok || !d.is<JsonArray>())
    d.to<JsonArray>();
  return d;
}

bool checkValue(JsonObjectConst field, JsonVariantConst v, std::string& err) {
  const std::string key = field["key"] | "";
  const std::string type = field["type"] | "text";
  if (type == "text" || type == "textarea") {
    const size_t maxLen = field["maxLen"] | (type == "text" ? 64 : 512);
    if (!v.is<const char*>() || std::strlen(v.as<const char*>()) > maxLen) {
      err = key + " must be text of at most " + std::to_string(maxLen) + " characters";
      return false;
    }
  } else if (type == "number") {
    if (!v.is<double>() || (!field["min"].isNull() && v.as<double>() < field["min"].as<double>()) ||
        (!field["max"].isNull() && v.as<double>() > field["max"].as<double>())) {
      err = key + " must be a number in range";
      return false;
    }
  } else if (type == "bool") {
    if (!v.is<bool>()) {
      err = key + " must be true or false";
      return false;
    }
  } else if (type == "select") {
    bool found = false;
    if (v.is<const char*>())
      for (JsonVariantConst c : field["choices"].as<JsonArrayConst>())
        if (c.is<const char*>() && std::strcmp(c.as<const char*>(), v.as<const char*>()) == 0) found = true;
    if (!found) {
      err = key + " must be one of its choices";
      return false;
    }
  }
  return true;
}

}  // namespace

void registerWidgetType(const WidgetType& t) {
  for (WidgetType& x : registry())
    if (std::strcmp(x.id, t.id) == 0) {
      x = t;
      return;
    }
  registry().push_back(t);
}

void unregisterWidgetType(std::string_view id) {
  auto& r = registry();
  for (auto it = r.begin(); it != r.end(); ++it)
    if (id == it->id) {
      r.erase(it);
      return;
    }
}

const std::vector<WidgetType>& widgetTypes() { return registry(); }

const WidgetType* findWidgetType(std::string_view id) {
  for (const WidgetType& t : registry())
    if (id == t.id) return &t;
  return nullptr;
}

bool sizeAllowed(const WidgetType& t, Size s) { return t.sizes & sizeBit(s); }

Size largestAllowed(const WidgetType& t) {
  for (Size s : {Size::Full, Size::Half, Size::Quarter, Size::Eighth})
    if (sizeAllowed(t, s)) return s;
  return Size::Eighth;
}

bool checkOptions(const WidgetType& t, std::string_view json, std::string& err) {
  if (json.size() > kMaxOptionsBytes) {
    err = "options are too big";
    return false;
  }
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size()) != DeserializationError::Ok || !d.is<JsonObject>()) {
    err = "options must be an object";
    return false;
  }
  const JsonDocument s = schema(t);
  for (JsonPairConst kv : d.as<JsonObjectConst>()) {
    JsonObjectConst field;
    for (JsonObjectConst f : s.as<JsonArrayConst>())
      if (std::strcmp(f["key"] | "", kv.key().c_str()) == 0) field = f;
    if (field.isNull()) {
      err = std::string(t.id) + " has no option " + kv.key().c_str();
      return false;
    }
    if (!checkValue(field, kv.value(), err)) return false;
  }
  return true;
}

std::string mergedOptions(const WidgetType& t, std::string_view json) {
  JsonDocument out;
  JsonObject o = out.to<JsonObject>();
  const JsonDocument s = schema(t);
  for (JsonObjectConst f : s.as<JsonArrayConst>())
    if (!f["key"].isNull() && !f["default"].isNull()) o[f["key"].as<const char*>()] = f["default"];
  JsonDocument d;
  if (!json.empty() && deserializeJson(d, json.data(), json.size()) == DeserializationError::Ok && d.is<JsonObject>())
    for (JsonPairConst kv : d.as<JsonObjectConst>()) o[kv.key()] = kv.value();
  std::string r;
  serializeJson(out, r);
  return r;
}

}  // namespace philo
