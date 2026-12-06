// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <lvgl.h>

// Day: pastel blue and green, dark text. Night: the same scene after dark,
// light text. Cards are frosted panels over a full-screen background picture.
namespace ui::theme {

struct Palette {
  lv_color_t text, dim;
  lv_color_t accent, good, bad, warn;  // blue, green, rose, amber
  lv_color_t card, raised;             // panel fill, controls/tracks on it
  lv_opa_t cardOpa;
};

bool night();
const Palette& palette();

// Switches palette and LVGL's theme; the caller rebuilds the screens.
void set(bool night);
// Paints the background picture for the current size and palette onto scr.
void applyBackground(lv_obj_t* scr);

}  // namespace ui::theme
