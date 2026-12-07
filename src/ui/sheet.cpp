// SPDX-License-Identifier: GPL-3.0-or-later
// Sheets: a widget's details over the dashboard.
#include <algorithm>

#include "display.h"
#include "ui/common.h"

namespace ui {
namespace {

lv_obj_t* backdrop = nullptr;
lv_obj_t* titleLabel = nullptr;
lv_timer_t* timer = nullptr;
SheetTick tick;

void onTimer(lv_timer_t*) {
  // A copy: the tick may close the sheet, which lets go of `tick`.
  if (SheetTick t = tick) t();
}

void backdropClicked(lv_event_t* e) {
  // Only taps on the dimmed area itself, not ones bubbling from the card.
  if (lv_event_get_target(e) == lv_event_get_current_target(e)) later(closeSheet);
}

}  // namespace

void openSheet(const std::string& title, std::function<SheetTick(lv_obj_t* body)> fill) {
  closeSheet();
  const int w = display::width(), h = display::height();
  lv_obj_t* card = modal(lv_layer_top(), std::min(w - 96, 1100), &backdrop);
  lv_obj_set_height(card, h * 86 / 100);
  lv_obj_set_style_pad_all(card, 28, 0);
  lv_obj_set_style_pad_row(card, 14, 0);
  lv_obj_add_event_cb(backdrop, backdropClicked, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* top = box(card);
  lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(top, 16, 0);
  titleLabel = label(top, &lv_font_montserrat_32, color::text(), title.c_str());
  lv_obj_set_flex_grow(titleLabel, 1);
  lv_label_set_long_mode(titleLabel, LV_LABEL_LONG_MODE_DOTS);
  button(top, "Close", closeSheet);

  lv_obj_t* body = lv_obj_create(card);
  lv_obj_remove_style_all(body);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(body, 14, 0);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);

  tick = fill ? fill(body) : nullptr;
  if (tick) timer = lv_timer_create(onTimer, 250, nullptr);
}

void setSheetTitle(const std::string& title) {
  if (titleLabel) lv_label_set_text(titleLabel, title.c_str());
}

void closeSheet() {
  if (timer) lv_timer_delete(timer);
  timer = nullptr;
  if (backdrop) lv_obj_delete(backdrop);
  backdrop = titleLabel = nullptr;
  tick = nullptr;  // after the objects it may hold go
}

bool sheetOpen() { return backdrop != nullptr; }

}  // namespace ui
