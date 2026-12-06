// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ui.h"

#include <Arduino.h>

#include <ctime>

#include "app.h"
#include "board.h"
#include "display.h"
#include "net.h"
#include "tilt_rotate.h"
#include "ui/common.h"
#include "ui/screens.h"

namespace ui {
namespace {

philo::TiltRotator tilt;
uint32_t lastTilt = 0, lastPair = 0, lastThemeCheck = 0;
lv_obj_t* toastObj = nullptr;
lv_timer_t* toastTimer = nullptr;

bool wantNight() {
  int hour = -1;
  if (net::timeSet()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    hour = t.tm_hour;
  }
  return philo::nightAt(app::cfg().theme, hour);
}

int wantRotation() {
  const int r = app::cfg().rotation;
  if (r != philo::kRotationAuto) return r;
  const int s = tilt.settled();
  return s >= 0 ? s : display::rotation();
}

// Rebuilds whatever is showing, for a new size or look.
void rebuild() {
  const bool s = settings::isOpen(), r = restore::isOpen();
  settings::close();
  restore::close();
  wifisetup::close();
  pairprompt::close();  // sync() shows it again
  if (toastObj) lv_obj_set_style_bg_color(toastObj, color::card(), 0);
  if (onboarding::active())
    onboarding::build();
  else
    dashboard::build(dashboard::page());
  if (s) settings::open();
  if (r) restore::open();
  pairprompt::sync();
}

void refresh(bool layout) {
  const bool n = wantNight();
  const int rot = wantRotation();
  bool redo = layout;
  if (n != theme::night()) {
    theme::set(n);
    redo = true;
  }
  if (rot != display::rotation()) {
    display::setRotation(rot);
    redo = true;
  }
  if (redo) rebuild();
}

}  // namespace

bool typing() { return wifisetup::isOpen(); }

void applyRotation() { refresh(false); }

void begin() {
  if (app::cfg().rotation == philo::kRotationAuto && board::hasTilt()) {
    float x, y, z;
    if (board::readTilt(x, y, z)) {
      const int r = philo::TiltRotator::pick(x, y, z);
      if (r >= 0 && r != display::rotation()) display::setRotation(r);
    }
  }
  theme::set(wantNight());
  if (!app::configured() && app::cfg().ssid.empty())
    onboarding::build();
  else
    dashboard::build(0);
}

void loop() {
  const uint32_t now = millis();
  if (now - lastTilt >= 100) {
    lastTilt = now;
    float x, y, z;
    if (app::cfg().rotation == philo::kRotationAuto && board::hasTilt() && board::readTilt(x, y, z)) {
      const int r = tilt.update(x, y, z, now);
      if (r >= 0 && r != display::rotation() && !typing()) refresh(false);
    }
  }
  if (now - lastPair >= 200) {
    lastPair = now;
    pairprompt::sync();
  }
  if (now - lastThemeCheck >= 30000) {
    lastThemeCheck = now;
    if (wantNight() != theme::night()) refresh(false);
  }
  dashboard::tick();
  onboarding::tick();
}

void configChanged(bool layout) {
  // Later: this may come from inside an LVGL event on an object a rebuild deletes.
  later([layout] { refresh(layout || dashboard::active()); });
}

void toast(const std::string& text, bool error) {
  if (toastTimer) lv_timer_delete(toastTimer);
  if (toastObj) lv_obj_delete(toastObj);
  toastObj = lv_obj_create(lv_layer_sys());
  cardStyle(toastObj, 18);
  lv_obj_set_style_bg_opa(toastObj, LV_OPA_90, 0);
  lv_obj_set_style_pad_hor(toastObj, 28, 0);
  lv_obj_set_style_pad_ver(toastObj, 16, 0);
  lv_obj_set_size(toastObj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_max_width(toastObj, LV_PCT(90), 0);
  lv_obj_remove_flag(toastObj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* l = label(toastObj, &lv_font_montserrat_24, error ? color::bad() : color::text(), text.c_str());
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_align(toastObj, LV_ALIGN_BOTTOM_MID, 0, -40);
  toastTimer = lv_timer_create(
      [](lv_timer_t*) {
        lv_timer_delete(toastTimer);
        toastTimer = nullptr;
        if (toastObj) lv_obj_delete(toastObj);
        toastObj = nullptr;
      },
      3500, nullptr);
}

}  // namespace ui
