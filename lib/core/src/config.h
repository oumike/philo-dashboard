// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The dashboard's settings and layout, and their JSON form (the web config's
// /api/config and the backups).
namespace philo {

// A widget's share of the screen.
enum class Size : uint8_t { Full, Half, Quarter, Eighth };

const char* sizeName(Size s);  // "full", "half", "quarter", "eighth"
bool sizeFromName(std::string_view name, Size& out);
int sizeCells(Size s);  // eighths of the screen: 8, 4, 2, 1

// A widget's spot: its top-left cell as half * 4 + row * 2 + col, in the
// half-local cells of layout.h. kAtAuto lets the layout pick one.
constexpr int kAtAuto = -1;
bool atFits(Size s, int at);  // 0..7 and lined up for the shape

struct WidgetCfg {
  std::string type;  // a registered widget's id (widget_types.h); unknown ones are kept
  Size size = Size::Eighth;
  std::string options;  // a JSON object of its options, or empty
  int at = kAtAuto;
};

struct PageCfg {
  std::vector<WidgetCfg> widgets;
};

constexpr int kRotationAuto = -1;

// Day: pastel background, dark text. Night: the reverse. Auto: night from
// 20:00 to 07:00 local time.
enum class Theme : uint8_t { Day, Night, Auto };
const char* themeName(Theme t);  // "day", "night", "auto"
bool themeFromName(std::string_view name, Theme& out);
bool nightAt(Theme t, int hour);  // hour 0..23; Auto with hour < 0 (no clock) is day
// Two pages for now, to see how the device copes. Saved layouts with more
// keep their first two.
constexpr size_t kMaxPages = 2, kMaxWidgetsPerPage = 16;

struct Config {
  int rotation = kRotationAuto;  // kRotationAuto (the accelerometer) or 0..3 (rotation.h)
  int brightness = 80;           // percent, 5..100
  Theme theme = Theme::Auto;
  int cycleSec = 0;              // page auto-advance; 0 off
  int bgOpacity = 100;           // percent the background picture shows over the plain day/night colour
  std::string tz = "EST5EDT,M3.2.0,M11.1.0";  // POSIX TZ
  bool autoUpdate = false;       // install new releases on its own (ota.h)
  std::string ssid, pass;
  std::vector<PageCfg> pages;
};

Config defaultConfig();

// secrets: include the Wi-Fi password (backups); else only "hasPass".
std::string toJson(const Config& c, bool secrets);
// Reads JSON over out: a key left out keeps out's value, and "pass" left out
// keeps the saved password. Validates everything; on failure out is untouched
// and err says why.
bool fromJson(std::string_view json, Config& out, std::string& err);

}  // namespace philo
