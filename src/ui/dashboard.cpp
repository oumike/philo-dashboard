// SPDX-License-Identifier: GPL-3.0-or-later
// The widget grid: one swipeable tile per laid-out page.
#include <Arduino.h>

#include <vector>

#include "app.h"
#include "display.h"
#include "layout.h"
#include "net.h"
#include "ui/common.h"
#include "ui/screens.h"
#include "widgets/widget.h"

namespace ui::dashboard {
namespace {

constexpr int kInset = 6;                 // gap around each card
constexpr uint32_t kTouchPauseMs = 30000;  // auto-cycle waits after a touch

bool shown = false;
lv_obj_t* tiles = nullptr;
lv_obj_t* dots = nullptr;
int pageCount = 0, current = 0;
std::vector<::widgets::Tick> ticks;
uint32_t lastTick = 0, lastCycle = 0;

void markDots() {
  if (!dots) return;
  for (int i = 0; i < pageCount; ++i) {
    lv_obj_t* d = lv_obj_get_child(dots, i);
    lv_obj_set_style_bg_opa(d, i == current ? LV_OPA_COVER : LV_OPA_40, 0);
    lv_obj_set_width(d, i == current ? 28 : 12);
  }
}

void longPressed(lv_event_t*) { settings::open(); }

void pageChanged(lv_event_t*) {
  lv_obj_t* t = lv_tileview_get_tile_active(tiles);
  current = lv_obj_get_index(t);
  lastCycle = millis();
  markDots();
}

void emptyHint(lv_obj_t* tile) {
  lv_obj_t* c = box(tile);
  cardStyle(c);
  lv_obj_set_size(c, LV_PCT(80), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(c, 40, 0);
  lv_obj_center(c);
  std::string url = net::connected() ? "http://" + net::ip() : "the web config";
  lv_obj_t* l = label(c, &lv_font_montserrat_28, color::text(),
                      ("No widgets yet.\nOpen " + url + " to add some.\nHold anywhere for settings.").c_str());
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(l, LV_PCT(100));
}

void stripClicks(lv_obj_t* o) {
  // Widgets are read-only; arcs and charts would otherwise grab touches.
  const uint32_t n = lv_obj_get_child_count(o);
  for (uint32_t i = 0; i < n; ++i) {
    lv_obj_t* c = lv_obj_get_child(o, i);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    stripClicks(c);
  }
}

}  // namespace

void build(int page) {
  onboarding::leave();
  leave();
  shown = true;
  lv_obj_t* scr = lv_screen_active();
  lv_obj_clean(scr);
  theme::applyBackground(scr);
  const int w = display::width(), h = display::height();
  const bool portrait = h > w;

  const auto pages = philo::pack(app::cfg().pages);
  pageCount = std::max<int>(1, pages.size());
  tiles = lv_tileview_create(scr);
  lv_obj_set_size(tiles, w, h);
  lv_obj_set_style_bg_opa(tiles, LV_OPA_TRANSP, 0);
  lv_obj_set_scrollbar_mode(tiles, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_event_cb(tiles, pageChanged, LV_EVENT_VALUE_CHANGED, nullptr);

  for (int i = 0; i < pageCount; ++i) {
    lv_obj_t* tile = lv_tileview_add_tile(tiles, i, 0, LV_DIR_HOR);
    lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(tile, longPressed, LV_EVENT_LONG_PRESSED, nullptr);
    if (pages.empty()) {
      emptyHint(tile);
      continue;
    }
    const philo::LayoutPage& lp = pages[i];
    const auto& src = app::cfg().pages[lp.srcPage].widgets;
    for (const philo::Placed& p : lp.items) {
      const philo::Rect r = philo::pixelRect(p, w, h);
      lv_obj_t* frame = box(tile);
      cardStyle(frame);
      lv_obj_set_pos(frame, r.x + kInset, r.y + kInset);
      lv_obj_set_size(frame, r.w - 2 * kInset, r.h - 2 * kInset);
      const int pad = p.size == philo::Size::Eighth ? 18 : 26;
      lv_obj_t* content = box(frame);
      lv_obj_set_size(content, LV_PCT(100), LV_PCT(100));
      lv_obj_set_style_pad_all(content, pad, 0);
      lv_obj_update_layout(frame);
      ::widgets::Ctx ctx{p.size, r.w - 2 * kInset - 2 * pad, r.h - 2 * kInset - 2 * pad, portrait,
                         philo::gridCells(p, portrait), {}};
      const philo::WidgetCfg& wc = src[p.src];
      if (auto t = ::widgets::create(wc.type, wc.options, content, ctx)) ticks.push_back(std::move(t));
      stripClicks(frame);
      if (lv_obj_has_flag(content, LV_OBJ_FLAG_USER_1)) lv_obj_add_flag(content, LV_OBJ_FLAG_CLICKABLE);  // onTap
    }
  }

  if (pageCount > 1) {
    dots = box(scr);
    lv_obj_set_size(dots, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(dots, 8, 0);
    lv_obj_set_style_pad_all(dots, 6, 0);
    lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, -2);
    for (int i = 0; i < pageCount; ++i) {
      lv_obj_t* d = box(dots);
      lv_obj_set_size(d, 12, 12);
      lv_obj_set_style_radius(d, 6, 0);
      lv_obj_set_style_bg_color(d, color::text(), 0);
    }
  }
  current = std::min(std::max(page, 0), pageCount - 1);
  lv_tileview_set_tile_by_index(tiles, current, 0, LV_ANIM_OFF);
  markDots();
  lastTick = lastCycle = millis();
}

void tick() {
  if (!shown) return;
  const uint32_t now = millis();
  if (now - lastTick >= 1000) {
    lastTick = now;
    for (auto& t : ticks) t();
  }
  const int cycle = app::cfg().cycleSec;
  if (cycle > 0 && pageCount > 1 && now - display::lastTouchMs() > kTouchPauseMs &&
      now - lastCycle >= uint32_t(cycle) * 1000 && !settings::isOpen() && !sheetOpen()) {
    lastCycle = now;
    lv_tileview_set_tile_by_index(tiles, (current + 1) % pageCount, 0, LV_ANIM_ON);
  }
}

int page() { return current; }
bool active() { return shown; }

void leave() {
  closeSheet();  // its tick may hold the widgets' objects
  ticks.clear();
  tiles = dots = nullptr;
  shown = false;
}

}  // namespace ui::dashboard
