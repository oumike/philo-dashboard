// SPDX-License-Identifier: GPL-3.0-or-later
// Hold anywhere on the dashboard: Wi-Fi, where the web config is, look,
// backups, restart.
#include <Arduino.h>

#include "app.h"
#include "backup_store.h"
#include "board.h"
#include "display.h"
#include "net.h"
#include "rotation.h"
#include "ui/common.h"
#include "ui/screens.h"
#include "ui/ui.h"

namespace ui::settings {
namespace {

lv_obj_t* backdrop = nullptr;

lv_obj_t* line(lv_obj_t* parent, const std::string& name, const std::string& value) {
  lv_obj_t* r = box(parent);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r, 16, 0);
  lv_obj_t* n = label(r, &lv_font_montserrat_24, color::dim(), name.c_str());
  lv_obj_set_width(n, 190);
  lv_obj_t* v = label(r, &lv_font_montserrat_24, color::text(), value.c_str());
  lv_obj_set_flex_grow(v, 1);
  lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_WRAP);
  return r;
}

lv_obj_t* buttonRow(lv_obj_t* parent) {
  lv_obj_t* r = box(parent);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_gap(r, 12, 0);
  return r;
}

std::string rotationText(int r) {
  return r == philo::kRotationAuto ? "Auto (tilt)" : philo::rot::label(r);
}

void setTheme(philo::Theme t) {
  philo::Config c = app::cfg();
  c.theme = t;
  app::apply(c);
}

}  // namespace

void open() {
  close();
  const int w = std::min(display::width() - 48, 820);
  lv_obj_t* c = modal(lv_layer_top(), w, &backdrop);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(backdrop, [](lv_event_t* e) {
    if (lv_event_get_target_obj(e) == backdrop) later(close);  // tap outside closes
  }, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* head = box(c);
  lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(head, &lv_font_montserrat_40, color::text(), "Settings");
  button(head, LV_SYMBOL_CLOSE, [] { close(); });

  if (net::connected()) {
    line(c, "Wi-Fi", net::ssid() + " (" + std::to_string(net::rssi()) + " dBm)");
    line(c, "Web config", "http://" + net::ip() + "\nhttp://" + net::kHostName + ".local");
  } else {
    line(c, "Wi-Fi", net::ssid().empty() ? "Not set up"
                     : net::connecting() ? "Joining " + net::ssid() + "..."
                                         : net::ssid() + ": " + (net::error().empty() ? "offline" : net::error()));
  }
  if (net::apUp()) {
    line(c, "Hotspot", net::apSsid() + "\nPassword " + net::apPassword());
    line(c, "", std::string("then http://") + net::kApIp);
  }
  line(c, "Firmware", std::string(board::name()) + "  v" PHILO_VERSION);

  label(c, &lv_font_montserrat_24, color::dim(), "Brightness");
  lv_obj_t* s = lv_slider_create(c);
  lv_obj_set_width(s, LV_PCT(96));
  lv_obj_set_style_pad_ver(s, 8, 0);
  lv_slider_set_range(s, 5, 100);
  lv_slider_set_value(s, app::cfg().brightness, LV_ANIM_OFF);
  lv_obj_add_event_cb(s, [](lv_event_t* e) {
    display::brightness(lv_slider_get_value(lv_event_get_target_obj(e)));
  }, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(s, [](lv_event_t* e) {
    philo::Config cfg = app::cfg();
    cfg.brightness = lv_slider_get_value(lv_event_get_target_obj(e));
    app::apply(cfg);
  }, LV_EVENT_RELEASED, nullptr);

  label(c, &lv_font_montserrat_24, color::dim(), "Look");
  lv_obj_t* looks = buttonRow(c);
  const philo::Theme cur = app::cfg().theme;
  for (philo::Theme t : {philo::Theme::Day, philo::Theme::Night, philo::Theme::Auto}) {
    static const char* const names[] = {"Day", "Night", "Auto (by time)"};
    button(looks, names[int(t)], [t] { setTheme(t); }, t == cur ? color::accent() : color::raised());
  }

  label(c, &lv_font_montserrat_24, color::dim(), "Orientation");
  lv_obj_t* rot = buttonRow(c);
  button(rot, ("Rotation: " + rotationText(app::cfg().rotation)).c_str(), [] {
    const int r = app::cfg().rotation;
    app::setRotation(r == 3 ? philo::kRotationAuto : r + 1);
  });

  label(c, &lv_font_montserrat_24, color::dim(), "Device");
  lv_obj_t* dev = buttonRow(c);
  button(dev, LV_SYMBOL_WIFI "  Wi-Fi...", [] {
    close();
    wifisetup::open();
  });
  button(dev, LV_SYMBOL_SAVE "  Back up to SD", [] {
    const backupstore::Result r = backupstore::saveToSd();
    toast(r.message, !r.ok);
  });
  button(dev, LV_SYMBOL_SD_CARD "  Restore from SD...", [] {
    close();
    restore::open();
  });
  button(dev, "Sign out web browsers", [] {
    app::pairing().revokeAll();
    toast("Every browser must pair again");
  });
  button(dev, LV_SYMBOL_REFRESH "  Restart", [] {
    toast("Restarting...");
    app::restartSoon(800);
  }, color::bad());
}

void close() {
  if (backdrop) lv_obj_delete(backdrop);
  backdrop = nullptr;
}

bool isOpen() { return backdrop != nullptr; }

}  // namespace ui::settings
