// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/theme.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "app.h"
#include "background.h"
#include "display.h"
#include "src/misc/cache/instance/lv_image_cache.h"

namespace ui::theme {
namespace {

const Palette kDay = {
    lv_color_hex(0x1f2d3d), lv_color_hex(0x52657a),
    lv_color_hex(0x3d74ad), lv_color_hex(0x2f8a63), lv_color_hex(0xb85a63), lv_color_hex(0xa87a22),
    lv_color_hex(0xffffff), lv_color_hex(0xd3e3ee), LV_OPA_70,
};
const Palette kNight = {
    lv_color_hex(0xe3edf5), lv_color_hex(0x9db2c4),
    lv_color_hex(0x9cc7ee), lv_color_hex(0xa6dcc0), lv_color_hex(0xf0a9b0), lv_color_hex(0xf1d29a),
    lv_color_hex(0x0e1a26), lv_color_hex(0x2a3d50), LV_OPA_70,
};

bool isNight = false;

struct Rgb {
  float r, g, b;
};
Rgb rgb(uint32_t h) { return {float(h >> 16 & 255), float(h >> 8 & 255), float(h & 255)}; }
Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Scene {
  Rgb skyTop, skyLow, orb, glow;
  Rgb hills[3];  // far to near
  bool stars;
};
const Scene kDayScene = {rgb(0xb7d6f0), rgb(0xe6f3f1), rgb(0xfff8e6), rgb(0xfbefd2),
                         {rgb(0xbfe2d2), rgb(0xa3d4bb), rgb(0x8cc8a8)}, false};
const Scene kNightScene = {rgb(0x0d1828), rgb(0x1f3a4c), rgb(0xe9eef4), rgb(0x3a5468),
                           {rgb(0x1d3b3c), rgb(0x173331), rgb(0x112925)}, true};

lv_image_dsc_t bg;
uint16_t* bgPixels = nullptr;

constexpr uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

uint16_t pack565(Rgb c, int x, int y) {
  const float d = (kBayer[y & 3][x & 3] + 0.5f) / 16.f;
  const int r = std::min(31, int(c.r / 255.f * 31 + d));
  const int g = std::min(63, int(c.g / 255.f * 63 + d));
  const int b = std::min(31, int(c.b / 255.f * 31 + d));
  return uint16_t(r << 11 | g << 5 | b);
}

uint32_t hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352d;
  x ^= x >> 15;
  x *= 0x846ca68b;
  return x ^ (x >> 16);
}

// Sky gradient, a soft sun (or moon and a few stars), three rolling hills.
void paint(uint16_t* px, int w, int h, const Scene& s) {
  const float u = std::min(w, h);
  const float ox = w * 0.74f, oy = h * 0.24f, orbR = u * 0.075f, glowR = u * 0.34f;
  const float base[3] = {0.62f, 0.72f, 0.84f}, amp[3] = {0.07f, 0.06f, 0.05f};
  const float freq[3] = {1.3f, 2.1f, 1.7f}, phase[3] = {0.6f, 2.4f, 4.1f};
  std::vector<float> ridge(size_t(w) * 3);
  for (int x = 0; x < w; ++x) {
    const float t = float(x) / w * 6.2832f;
    for (int k = 0; k < 3; ++k)
      ridge[x * 3 + k] = h * (base[k] - amp[k] * sinf(t * freq[k] + phase[k]) - amp[k] * 0.4f * sinf(t * freq[k] * 2.3f + phase[k] * 1.7f));
  }
  for (int y = 0; y < h; ++y) {
    const Rgb sky = mix(s.skyTop, s.skyLow, clamp01(float(y) / (h * 0.75f)));
    uint16_t* row = px + size_t(y) * w;
    for (int x = 0; x < w; ++x) {
      Rgb c = sky;
      const float d = hypotf(x - ox, y - oy);
      if (d < glowR) c = mix(c, s.glow, 0.55f * (1 - d / glowR) * (1 - d / glowR));
      if (d < orbR + 1.5f) c = mix(c, s.orb, clamp01(orbR + 1.5f - d) / 1.5f * 0.95f);
      if (s.stars && y < h * 0.6f && (hash(uint32_t(y) * 7919u + x) & 2047u) == 0)
        c = mix(c, s.orb, 0.35f + (hash(x * 31u + y) & 255) / 512.f);
      for (int k = 0; k < 3; ++k) {
        const float e = y - ridge[x * 3 + k];
        if (e > -1.5f) {
          // Deeper into a hill gets a touch darker, like distance haze.
          const Rgb hill = mix(s.hills[k], s.hills[std::min(2, k + 1)], clamp01(e / (h * 0.5f)) * 0.5f);
          c = mix(c, hill, clamp01((e + 1.5f) / 3.f));
        }
      }
      row[x] = pack565(c, x, y);
    }
  }
}

// Fades the picture toward the plain colour; opacity in percent.
void fade(uint16_t* px, size_t n, uint32_t base, int opacity) {
  if (opacity >= 100) return;
  const uint32_t a = uint32_t(opacity) * 256 / 100, ia = 256 - a;
  const uint32_t br = (base >> 19 & 31) * ia, bg = (base >> 10 & 63) * ia, bb = (base >> 3 & 31) * ia;
  for (size_t i = 0; i < n; ++i) {
    const uint32_t p = px[i];
    px[i] = uint16_t(((p >> 11) * a + br) >> 8 << 11 | ((p >> 5 & 63) * a + bg) >> 8 << 5 | ((p & 31) * a + bb) >> 8);
  }
}

}  // namespace

bool night() { return isNight; }
const Palette& palette() { return isNight ? kNight : kDay; }

void set(bool n) {
  isNight = n;
  const Palette& p = palette();
  lv_display_t* disp = lv_display_get_default();
  lv_theme_t* th = lv_theme_default_init(disp, p.accent, p.good, n, &lv_font_montserrat_24);
  lv_display_set_theme(disp, th);
}

void applyBackground(lv_obj_t* scr) {
  const int w = display::width(), h = display::height();
  lv_obj_set_style_bg_image_src(scr, nullptr, 0);
  if (bgPixels) {
    lv_image_cache_drop(&bg);
    heap_caps_free(bgPixels);
    bgPixels = nullptr;
  }
  const Palette& p = palette();
  const uint32_t base = isNight ? 0x0d1828 : 0xdcecf3;
  lv_obj_set_style_bg_color(scr, lv_color_hex(base), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(scr, p.text, 0);
  const uint32_t t0 = millis();
  const bool uploaded = background::has() && (bgPixels = background::decode(w, h));
  if (!uploaded) {
    bgPixels = static_cast<uint16_t*>(heap_caps_malloc(size_t(w) * h * 2, MALLOC_CAP_SPIRAM));
    if (!bgPixels) {
      Serial.println("[theme] no memory for the background picture");
      return;
    }
    paint(bgPixels, w, h, isNight ? kNightScene : kDayScene);
  }
  fade(bgPixels, size_t(w) * h, base, app::cfg().bgOpacity);
  Serial.printf("[theme] %s %s background %dx%d at %d%% in %lu ms\n", isNight ? "night" : "day",
                uploaded ? "uploaded" : "painted", w, h, app::cfg().bgOpacity, (unsigned long)(millis() - t0));
  bg = {};
  bg.header.magic = LV_IMAGE_HEADER_MAGIC;
  bg.header.cf = LV_COLOR_FORMAT_RGB565;
  bg.header.w = w;
  bg.header.h = h;
  bg.header.stride = w * 2;
  bg.data_size = uint32_t(w) * h * 2;
  bg.data = reinterpret_cast<const uint8_t*>(bgPixels);
  lv_obj_set_style_bg_image_src(scr, &bg, 0);
}

}  // namespace ui::theme
