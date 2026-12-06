// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

// LVGL on the Tab5's panel at full resolution, in any of the four rotations
// (rotation.h), with touch.
namespace display {

void begin(int rotation);
void setRotation(int rotation);  // resizes LVGL's display; the caller rebuilds the UI
int rotation();
int width();
int height();
uint32_t lastTouchMs();
void brightness(int percent);

}  // namespace display
