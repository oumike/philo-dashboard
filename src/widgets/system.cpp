// SPDX-License-Identifier: GPL-3.0-or-later
// The device itself: CPU and memory graphs, network, uptime.
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "board.h"
#include "display.h"
#include "net.h"
#include "rotation.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

constexpr int kPoints = 120;  // two minutes at one sample a second
constexpr int kCores = CONFIG_FREERTOS_NUMBER_OF_CORES;

// Shared by every system widget and kept across dashboard rebuilds, so the
// graphs don't start empty each time the page is built.
struct History {
  int32_t cpu[kCores][kPoints];
  int32_t ram[kPoints];
  int32_t psram[kPoints];
  int n = 0;  // samples held, up to kPoints; newest last
  int64_t lastAt = 0;
  uint32_t lastIdle[kCores] = {};
  bool primed = false;
} hist;

int usedPct(uint32_t caps) {
  const size_t total = heap_caps_get_total_size(caps);
  return total ? int(100 - heap_caps_get_free_size(caps) * 100 / total) : 0;
}

void push(int32_t* a, int v) {
  if (hist.n == kPoints) memmove(a, a + 1, (kPoints - 1) * sizeof *a);
  a[hist.n == kPoints ? kPoints - 1 : hist.n] = v;
}

// CPU load is the share of time each core's idle task did not run since the
// last sample (FreeRTOS run-time stats count microseconds of esp_timer).
void sample() {
  const int64_t now = esp_timer_get_time();
  if (hist.primed && now - hist.lastAt < 900000) return;
  uint32_t idle[kCores];
  for (int k = 0; k < kCores; ++k) idle[k] = ulTaskGetIdleRunTimeCounterForCore(k);
  if (hist.primed) {
    const double span = double(now - hist.lastAt);
    for (int k = 0; k < kCores; ++k) {
      const double busy = 100.0 - double(uint32_t(idle[k] - hist.lastIdle[k])) * 100.0 / span;
      push(hist.cpu[k], constrain(int(busy + 0.5), 0, 100));
    }
    push(hist.ram, usedPct(MALLOC_CAP_INTERNAL));
    push(hist.psram, usedPct(MALLOC_CAP_SPIRAM));
    if (hist.n < kPoints) ++hist.n;
  }
  memcpy(hist.lastIdle, idle, sizeof idle);
  hist.lastAt = now;
  hist.primed = true;
}

struct Graph {
  lv_obj_t* value;
  lv_obj_t* chart;
  lv_chart_series_t* ser[kCores > 2 ? kCores : 2];
  int count;
};

Graph graph(lv_obj_t* parent, const Ctx& c, const char* title, int count) {
  Graph g{};
  g.count = count;
  lv_obj_t* col = box(parent);
  lv_obj_set_width(col, LV_PCT(100));
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(col, 2, 0);

  lv_obj_t* top = row(col, 8);
  label(top, c.small() ? &lv_font_montserrat_20 : &lv_font_montserrat_24, color::text(), title);
  g.value = label(top, c.small() ? &lv_font_montserrat_16 : &lv_font_montserrat_20, color::dim(), "--");

  lv_obj_t* ch = g.chart = lv_chart_create(col);
  lv_obj_set_width(ch, LV_PCT(100));
  lv_obj_set_flex_grow(ch, 1);
  lv_obj_set_style_min_height(ch, 40, 0);
  lv_chart_set_type(ch, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(ch, kPoints);
  lv_chart_set_axis_range(ch, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
  lv_chart_set_div_line_count(ch, 3, 0);
  lv_obj_set_style_bg_opa(ch, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ch, 0, 0);
  lv_obj_set_style_pad_all(ch, 0, 0);
  lv_obj_set_style_line_color(ch, color::raised(), LV_PART_MAIN);
  lv_obj_set_style_size(ch, 0, 0, LV_PART_INDICATOR);
  lv_obj_set_style_line_width(ch, c.small() ? 2 : 3, LV_PART_ITEMS);
  const lv_color_t cols[] = {color::accent(), color::good(), color::warn(), color::bad()};
  for (int i = 0; i < count; ++i) {
    g.ser[i] = lv_chart_add_series(ch, cols[i % 4], LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_values(ch, g.ser[i], LV_CHART_POINT_NONE);
  }
  return g;
}

// Newest sample at the right edge; points with no sample yet stay blank.
void plot(const Graph& g, int i, const int32_t* a) {
  int32_t* y = lv_chart_get_series_y_array(g.chart, g.ser[i]);
  const int pad = kPoints - hist.n;
  for (int k = 0; k < pad; ++k) y[k] = LV_CHART_POINT_NONE;
  memcpy(y + pad, a, hist.n * sizeof *a);
}

Tick systemWidget(lv_obj_t* card, const Ctx& c) {
  column(card, c.small() ? 4 : 8);
  header(card, c, "System");

  // Side by side when the card is wide, stacked when it's tall.
  lv_obj_t* graphs = box(card);
  lv_obj_set_width(graphs, LV_PCT(100));
  lv_obj_set_flex_grow(graphs, 1);
  const bool wide = c.w > c.h * 4 / 3;
  lv_obj_set_flex_flow(graphs, wide ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_column(graphs, 16, 0);
  lv_obj_set_style_pad_row(graphs, c.small() ? 4 : 8, 0);
  const Graph cpu = graph(graphs, c, "CPU", kCores);
  const Graph mem = graph(graphs, c, "Memory", 2);

  lv_obj_t* info = nullptr;
  if (!c.small()) {
    info = label(card, c.big() ? &lv_font_montserrat_20 : &lv_font_montserrat_16, color::dim());
    lv_obj_set_width(info, LV_PCT(100));
    lv_label_set_long_mode(info, LV_LABEL_LONG_MODE_DOTS);
  }

  return [=]() {
    sample();
    char b[200];
    if (hist.n) {
      const int last = hist.n - 1;
      int total = 0;
      for (int k = 0; k < kCores; ++k) total += hist.cpu[k][last];
      if (kCores == 2)
        snprintf(b, sizeof b, "%d%%  (%d / %d)", total / kCores, int(hist.cpu[0][last]), int(hist.cpu[1][last]));
      else
        snprintf(b, sizeof b, "%d%%", total / kCores);
      lv_label_set_text(cpu.value, b);
      snprintf(b, sizeof b, "RAM %d%%  PSRAM %d%%", int(hist.ram[last]), int(hist.psram[last]));
      lv_label_set_text(mem.value, b);
      for (int k = 0; k < kCores; ++k) plot(cpu, k, hist.cpu[k]);
      plot(mem, 0, hist.ram);
      plot(mem, 1, hist.psram);
      lv_chart_refresh(cpu.chart);
      lv_chart_refresh(mem.chart);
    }
    if (!info) return;
    const uint32_t up = millis() / 1000;
    const std::string w = net::connected() ? net::ssid() + "  " + net::ip() + "  " + std::to_string(net::rssi()) + " dBm"
                          : net::apUp()    ? "Hotspot " + net::apSsid()
                                           : "Offline";
    snprintf(b, sizeof b, "%s\n%s v%s  Up %lud %02lu:%02lu:%02lu  %s", w.c_str(), board::name(), PHILO_VERSION,
             (unsigned long)(up / 86400), (unsigned long)(up / 3600 % 24), (unsigned long)(up / 60 % 60),
             (unsigned long)(up % 60), philo::rot::label(display::rotation()));
    lv_label_set_text(info, b);
  };
}

}  // namespace

PHILO_WIDGET("system", "System", "CPU and memory graphs, Wi-Fi and uptime of this device", kAllSizes, "[]",
             systemWidget);
