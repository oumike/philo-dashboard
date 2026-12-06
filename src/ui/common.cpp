// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/common.h"

namespace ui {
namespace {

using Fn = std::function<void()>;

void runFn(lv_event_t* e) { (*static_cast<Fn*>(lv_event_get_user_data(e)))(); }
void runLater(lv_event_t* e) { later(*static_cast<Fn*>(lv_event_get_user_data(e))); }
void freeFn(lv_event_t* e) { delete static_cast<Fn*>(lv_event_get_user_data(e)); }

// Ties fn's lifetime to obj and runs it on code.
void attach(lv_obj_t* obj, lv_event_code_t code, Fn fn, bool deferred = false) {
  Fn* p = new Fn(std::move(fn));
  lv_obj_add_event_cb(obj, deferred ? runLater : runFn, code, p);
  lv_obj_add_event_cb(obj, freeFn, LV_EVENT_DELETE, p);
}

}  // namespace

void cardStyle(lv_obj_t* obj, int radius) {
  lv_obj_set_style_bg_color(obj, color::card(), 0);
  lv_obj_set_style_bg_opa(obj, theme::palette().cardOpa, 0);
  lv_obj_set_style_radius(obj, radius, 0);
  lv_obj_set_style_border_width(obj, 0, 0);
  lv_obj_set_style_shadow_width(obj, 0, 0);
}

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t c, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, c, 0);
  lv_label_set_text(l, text);
  return l;
}

lv_obj_t* box(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(o, LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, Fn onClick, lv_color_t bg) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_style_bg_color(b, bg, 0);
  lv_obj_set_style_radius(b, 14, 0);
  lv_obj_set_style_pad_hor(b, 28, 0);
  lv_obj_set_style_pad_ver(b, 18, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  // Coloured buttons: white text on day's deeper hues, dark on night's pastels.
  const lv_color_t fg = lv_color_eq(bg, color::raised()) ? color::text()
                        : theme::night()                 ? lv_color_hex(0x10202e)
                                                         : lv_color_white();
  lv_obj_t* l = label(b, &lv_font_montserrat_24, fg, text);
  lv_obj_center(l);
  attach(b, LV_EVENT_CLICKED, std::move(onClick), true);
  return b;
}

lv_obj_t* modal(lv_obj_t* layer, int width, lv_obj_t** backdrop) {
  lv_obj_t* bd = lv_obj_create(layer);
  lv_obj_remove_style_all(bd);
  lv_obj_set_size(bd, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(bd, theme::night() ? lv_color_black() : lv_color_hex(0x9fb4c4), 0);
  lv_obj_set_style_bg_opa(bd, LV_OPA_50, 0);
  lv_obj_add_flag(bd, LV_OBJ_FLAG_CLICKABLE);  // swallows taps behind it
  lv_obj_remove_flag(bd, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* c = lv_obj_create(bd);
  lv_obj_set_width(c, width);
  lv_obj_set_height(c, LV_SIZE_CONTENT);
  lv_obj_set_style_max_height(c, LV_PCT(95), 0);
  lv_obj_center(c);
  cardStyle(c, 24);
  lv_obj_set_style_bg_opa(c, LV_OPA_90, 0);
  lv_obj_set_style_pad_all(c, 32, 0);
  lv_obj_set_style_pad_row(c, 18, 0);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  if (backdrop) *backdrop = bd;
  return c;
}

const lv_font_t* numFont(const char* text, int maxW, int maxH) {
  static const lv_font_t* const fonts[] = {&philo_num_180, &philo_num_96, &philo_num_48};
  for (const lv_font_t* f : fonts) {
    lv_point_t sz;
    lv_text_get_size(&sz, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (sz.x <= maxW && sz.y <= maxH) return f;
  }
  return &philo_num_48;
}

void later(Fn fn) {
  lv_async_call(
      [](void* p) {
        Fn* f = static_cast<Fn*>(p);
        (*f)();
        delete f;
      },
      new Fn(std::move(fn)));
}

void onDelete(lv_obj_t* obj, Fn fn) { attach(obj, LV_EVENT_DELETE, std::move(fn)); }

}  // namespace ui
