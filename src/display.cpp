// SPDX-License-Identifier: GPL-3.0-or-later
#include "display.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

#include <algorithm>
#include <cstring>

#include "board.h"
#include "rotation.h"

namespace display {
namespace {

constexpr int NW = board::kNativeW, NH = board::kNativeH;
constexpr int kBufRows = 48;  // of the longest side, 1280; internal RAM is shared with the Wi-Fi link

lv_display_t* disp = nullptr;
lv_indev_t* touch = nullptr;
int rot = 0;
uint32_t touchMs = 0;

// LVGL's partial render, turned into the native portrait frame buffer.
void flush(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  uint16_t* fb = board::frame();
  if (!fb) {
    lv_display_flush_ready(d);
    return;
  }
  const uint16_t* src = reinterpret_cast<const uint16_t*>(px);
  const int w = lv_area_get_width(a);
  int ny0 = 0, ny1 = 0;
  switch (rot) {
    case 1:  // native
      for (int y = a->y1; y <= a->y2; ++y, src += w) memcpy(fb + y * NW + a->x1, src, size_t(w) * 2);
      ny0 = a->y1;
      ny1 = a->y2;
      break;
    case 3:
      for (int y = a->y1; y <= a->y2; ++y) {
        uint16_t* d = fb + (NH - 1 - y) * NW + (NW - 1 - a->x1);
        for (int x = 0; x < w; ++x) *d-- = *src++;
      }
      ny0 = NH - 1 - a->y2;
      ny1 = NH - 1 - a->y1;
      break;
    case 0:  // native (NW-1-y, x)
      for (int y = a->y1; y <= a->y2; ++y) {
        uint16_t* d = fb + a->x1 * NW + (NW - 1 - y);
        for (int x = 0; x < w; ++x, d += NW) *d = *src++;
      }
      ny0 = a->x1;
      ny1 = a->x2;
      break;
    default:  // 2: native (y, NH-1-x)
      for (int y = a->y1; y <= a->y2; ++y) {
        uint16_t* d = fb + (NH - 1 - a->x1) * NW + y;
        for (int x = 0; x < w; ++x, d -= NW) *d = *src++;
      }
      ny0 = NH - 1 - a->x2;
      ny1 = NH - 1 - a->x1;
      break;
  }
  board::flushRows(ny0, ny1 + 1);
  lv_display_flush_ready(d);
}

void readTouch(lv_indev_t*, lv_indev_data_t* data) {
  int16_t nx, ny;
  if (!board::readTouch(nx, ny)) {
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }
  const philo::rot::Pt p = philo::rot::nativeToFrame(nx, ny, NW, NH, rot);
  data->point.x = p.x;
  data->point.y = p.y;
  data->state = LV_INDEV_STATE_PRESSED;
  touchMs = millis();
}

uint32_t tick() { return millis(); }

}  // namespace

void begin(int rotation) {
  rot = rotation & 3;
  lv_init();
  lv_tick_set_cb(tick);
  int w, h;
  philo::rot::frameSize(NW, NH, rot, w, h);
  disp = lv_display_create(w, h);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  const size_t bytes = size_t(NH) * kBufRows * 2;
  void* buf = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf) buf = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  lv_display_set_buffers(disp, buf, nullptr, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush);

  touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, readTouch);
  lv_indev_set_display(touch, disp);
}

void setRotation(int rotation) {
  rotation &= 3;
  if (rotation == rot) return;
  rot = rotation;
  int w, h;
  philo::rot::frameSize(NW, NH, rot, w, h);
  lv_display_set_resolution(disp, w, h);
}

int rotation() { return rot; }
int width() { return lv_display_get_horizontal_resolution(disp); }
int height() { return lv_display_get_vertical_resolution(disp); }
uint32_t lastTouchMs() { return touchMs; }

void brightness(int percent) {
  percent = std::clamp(percent, 0, 100);
  board::backlight(uint8_t(percent * 255 / 100));
}

}  // namespace display
