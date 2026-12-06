// SPDX-License-Identifier: GPL-3.0-or-later
// The device itself: network, memory, uptime.
#include <Arduino.h>
#include <esp_heap_caps.h>

#include "board.h"
#include "display.h"
#include "net.h"
#include "rotation.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

Tick systemWidget(lv_obj_t* card, const Ctx& c) {
  column(card, 4);
  header(card, c, "System");
  lv_obj_t* l = label(card, c.small() ? &lv_font_montserrat_16 : &lv_font_montserrat_24, color::text());
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_flex_grow(l, 1);
  return [=]() {
    char b[400];
    const uint32_t up = millis() / 1000;
    const std::string w = net::connected() ? net::ssid() + "\n" + net::ip()
                          : net::apUp()    ? "Hotspot " + net::apSsid()
                                           : "Offline";
    snprintf(b, sizeof b, "%s  v%s\n%s\nSignal %d dBm\nRAM %u KB free\nPSRAM %u KB free\nUp %lud %02lu:%02lu:%02lu\n%s",
             board::name(), PHILO_VERSION, w.c_str(), net::rssi(),
             unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), (unsigned long)(up / 86400),
             (unsigned long)(up / 3600 % 24), (unsigned long)(up / 60 % 60), (unsigned long)(up % 60),
             philo::rot::label(display::rotation()));
    lv_label_set_text(l, b);
  };
}

}  // namespace

PHILO_WIDGET("system", "System", "Wi-Fi, memory and uptime of this device", kAllSizes, "[]", systemWidget);
