// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "config.h"

// Packs each configured page's widgets onto the screen grid.
//
// A screen is two halves, side by side in landscape and stacked in portrait,
// and each half is 2x2 cells: an eighth is one cell, a quarter a row of two,
// a half a whole half, and full both halves. As every shape is counted in
// half-local cells, a page packs the same way in either orientation.
//
// Each configured page is one screen. Widgets with a spot (WidgetCfg::at) go
// there first, in order; the rest, and any whose spot is taken, go in order
// to the first place they fit. Ones that still don't fit are left out.
namespace philo {

struct Placed {
  int src = 0;   // index in the configured page's widgets
  Size size = Size::Eighth;
  int half = 0;  // 0 or 1; full covers both and has half 0
  int col = 0, row = 0;  // half-local cell
  int at() const { return half * 4 + row * 2 + col; }  // as WidgetCfg::at
};

struct LayoutPage {
  int srcPage = 0;  // the configured page it came from
  std::vector<Placed> items;  // in configured order
};

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
};

// Configured pages with no widgets are left out; no widgets at all gives one
// empty page.
std::vector<LayoutPage> pack(const std::vector<PageCfg>& pages);

// The grid cell box (gx, gy, gw, gh) on a 4x2 (landscape) or 2x4 (portrait)
// grid.
Rect gridCells(const Placed& p, bool portrait);
// The pixel box on a screenW x screenH screen; portrait when taller than wide.
Rect pixelRect(const Placed& p, int screenW, int screenH);

}  // namespace philo
