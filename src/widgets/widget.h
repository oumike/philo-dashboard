// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Everything a widget needs. A widget is one .cpp file in src/widgets/ that
// ends with PHILO_WIDGET(...); docs/WIDGETS.md walks through writing one.

#include <ArduinoJson.h>
#include <lvgl.h>

#include <functional>
#include <string>

#include "config.h"
#include "layout.h"
#include "ui/common.h"
#include "widget_types.h"

namespace widgets {

using philo::Size;
using philo::sizeBit;
using philo::kAllSizes;

struct Ctx {
  Size size;
  int w, h;           // content area inside the card's padding, in pixels
  bool portrait;
  philo::Rect cells;  // where it sits in the grid
  JsonDocument opts;  // its options, defaults filled in

  bool small() const { return size == Size::Eighth; }
  bool big() const { return size == Size::Half || size == Size::Full; }
  std::string str(const char* key) const { return opts[key] | ""; }
  double num(const char* key) const { return opts[key] | 0.0; }
  bool flag(const char* key) const { return opts[key] | false; }
};

// Runs about once a second while the widget is on screen; capture what it
// updates by value (the objects live as long as the widget does).
using Tick = std::function<void()>;
// Fills card (a padded, non-scrolling box) and returns its Tick, or nullptr.
using Create = Tick (*)(lv_obj_t* card, const Ctx& c);

struct Registrar {
  Registrar(const philo::WidgetType& type, Create create);
};

// A widget compiled into the firmware (not a Lua script).
bool builtin(const std::string& id);

// Builds a registered widget, or a placeholder for an unknown type.
Tick create(const std::string& type, const std::string& options, lv_obj_t* card, Ctx& c);

// ---- helpers for laying out a card ----
const lv_font_t* titleFont(const Ctx& c);
lv_obj_t* column(lv_obj_t* card, int gap = 8);      // makes card a flex column
lv_obj_t* header(lv_obj_t* card, const Ctx& c, const char* text);
lv_obj_t* row(lv_obj_t* parent, int gap = 12);      // full-width flex row

// Makes the whole card tappable (a short tap; holding still opens settings).
// fn runs deferred, typically opening a ui::openSheet with the details.
void onTap(lv_obj_t* card, std::function<void()> fn);

}  // namespace widgets

// id: lowercase, stored in settings, never rename. sizes: kAllSizes or
// sizeBit()s ORed. options: JSON list of fields (widget_types.h), "[]" if none.
#define PHILO_WIDGET(id, name, description, sizes, options, createFn) \
  static const ::widgets::Registrar philoWidget_##createFn({id, name, description, sizes, options}, createFn)
