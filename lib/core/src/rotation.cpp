// SPDX-License-Identifier: GPL-3.0-or-later
#include "rotation.h"

namespace philo::rot {

const char* label(int r) {
  static const char* const k[] = {"Landscape", "Portrait", "Landscape 180", "Portrait 180"};
  return k[r & 3];
}

void frameSize(int nw, int nh, int r, int& w, int& h) {
  if (r & 1) {
    w = nw;
    h = nh;
  } else {
    w = nh;
    h = nw;
  }
}

Pt frameToNative(int x, int y, int nw, int nh, int r) {
  switch (r & 3) {
    case 1: return {x, y};
    case 3: return {nw - 1 - x, nh - 1 - y};
    case 0: return {nw - 1 - y, x};
    default: return {y, nh - 1 - x};
  }
}

Pt nativeToFrame(int nx, int ny, int nw, int nh, int r) {
  switch (r & 3) {
    case 1: return {nx, ny};
    case 3: return {nw - 1 - nx, nh - 1 - ny};
    case 0: return {ny, nw - 1 - nx};
    default: return {nh - 1 - ny, nx};
  }
}

}  // namespace philo::rot
