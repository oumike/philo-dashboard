// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "config.h"

// What widgets exist, as the settings and the web config see them. Each widget
// registers itself (see docs/WIDGETS.md); nothing here lists them.
namespace philo {

constexpr uint8_t sizeBit(Size s) { return uint8_t(1u << int(s)); }
constexpr uint8_t kAllSizes = 0x0f;
constexpr size_t kMaxOptionsBytes = 1024;

struct WidgetType {
  const char* id;           // [a-z0-9_-], stored in settings: never rename
  const char* name;         // for people
  const char* description;  // one line, shown in the web config
  uint8_t sizes;            // sizeBit()s it can be shown at
  // Its options as a JSON list; the web config builds a form from it:
  //   [{"key":"city","label":"City","type":"text","default":"Boston"}, ...]
  // type: text (maxLen, default 64), textarea (maxLen, default 512),
  // number (min, max), bool, select (choices: [...]).
  const char* options;
};

void registerWidgetType(const WidgetType& t);  // replaces one with the same id
void unregisterWidgetType(std::string_view id);
const std::vector<WidgetType>& widgetTypes();
const WidgetType* findWidgetType(std::string_view id);
bool sizeAllowed(const WidgetType& t, Size s);
Size largestAllowed(const WidgetType& t);

// Checks a widget's configured options (a JSON object) against its schema.
bool checkOptions(const WidgetType& t, std::string_view json, std::string& err);
// The schema's defaults with the configured options on top, as a JSON object.
std::string mergedOptions(const WidgetType& t, std::string_view json);

}  // namespace philo
