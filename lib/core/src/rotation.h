// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

// The UI's frame on the portrait native panel (nw x nh), in quarter turns
// clockwise from the board's landscape: 0 Landscape, 1 Portrait (native),
// 2 Landscape 180, 3 Portrait 180. From monster-cyberspace's ui/scale2x, whose
// directions are checked on the Tab5.
namespace philo::rot {

struct Pt {
  int x, y;
};

const char* label(int r);  // "Landscape", "Portrait", ...
// Frame size for rotation r: r odd (portrait) nw x nh, even nh x nw.
void frameSize(int nw, int nh, int r, int& w, int& h);
Pt frameToNative(int x, int y, int nw, int nh, int r);
Pt nativeToFrame(int nx, int ny, int nw, int nh, int r);

}  // namespace philo::rot
