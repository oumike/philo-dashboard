// SPDX-License-Identifier: GPL-3.0-or-later
// Shows its own size and grid position, for checking layouts.
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

Tick layoutWidget(lv_obj_t* card, const Ctx& c) {
  const lv_color_t hues[] = {color::bad(), color::warn(), color::good(), color::accent()};
  const lv_color_t col = hues[int(c.size)];
  lv_obj_t* frame = lv_obj_get_parent(card);
  lv_obj_set_style_border_color(frame, col, 0);
  lv_obj_set_style_border_width(frame, 4, 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(card, 6, 0);
  static const char* const names[] = {"FULL", "HALF", "QUARTER", "EIGHTH"};
  label(card, c.small() ? &lv_font_montserrat_32 : &lv_font_montserrat_48, col, names[int(c.size)]);
  char b[64];
  snprintf(b, sizeof b, "%d x %d px", int(lv_obj_get_width(frame)), int(lv_obj_get_height(frame)));
  label(card, &lv_font_montserrat_24, color::text(), b);
  snprintf(b, sizeof b, "cell %d,%d  span %dx%d", c.cells.x, c.cells.y, c.cells.w, c.cells.h);
  label(card, &lv_font_montserrat_20, color::dim(), b);
  label(card, &lv_font_montserrat_16, color::dim(), c.portrait ? "portrait" : "landscape");
  return nullptr;
}

}  // namespace

PHILO_WIDGET("layout", "Layout test", "Shows its size and grid position", kAllSizes, "[]", layoutWidget);
