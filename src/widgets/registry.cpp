// SPDX-License-Identifier: GPL-3.0-or-later
#include <Arduino.h>

#include <utility>
#include <vector>

#include "scripts.h"
#include "widgets/lua_widget.h"
#include "widgets/widget.h"

namespace widgets {
namespace {

std::vector<std::pair<const char*, Create>>& creators() {
  static std::vector<std::pair<const char*, Create>> c;  // filled during static init
  return c;
}

}  // namespace

Registrar::Registrar(const philo::WidgetType& type, Create create) {
  philo::registerWidgetType(type);
  creators().emplace_back(type.id, create);
}

bool builtin(const std::string& id) {
  for (auto& [cid, f] : creators())
    if (id == cid) return true;
  return false;
}

Tick create(const std::string& type, const std::string& options, lv_obj_t* card, Ctx& c) {
  const philo::WidgetType* t = philo::findWidgetType(type);
  Create fn = nullptr;
  for (auto& [id, f] : creators())
    if (type == id) fn = f;
  const bool lua = !fn && t && scripts::has(type);
  if (!t || (!fn && !lua)) {
    lv_obj_t* l = ui::label(card, &lv_font_montserrat_20, ui::color::dim(),
                            ("This firmware has no \"" + type + "\" widget.").c_str());
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return nullptr;
  }
  deserializeJson(c.opts, philo::mergedOptions(*t, options));
  Tick tick = lua ? createLua(type, card, c) : fn(card, c);
  if (tick) tick();
  return tick;
}

const lv_font_t* titleFont(const Ctx& c) {
  return c.small() ? &lv_font_montserrat_20 : &lv_font_montserrat_24;
}

lv_obj_t* column(lv_obj_t* card, int gap) {
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, gap, 0);
  return card;
}

lv_obj_t* header(lv_obj_t* card, const Ctx& c, const char* text) {
  lv_obj_t* l = ui::label(card, titleFont(c), ui::color::dim(), text);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(l, LV_PCT(100));
  return l;
}

lv_obj_t* row(lv_obj_t* parent, int gap) {
  lv_obj_t* r = ui::box(parent);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r, gap, 0);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return r;
}

}  // namespace widgets
