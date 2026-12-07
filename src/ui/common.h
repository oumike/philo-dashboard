// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <lvgl.h>

#include <functional>
#include <string>

#include "ui/theme.h"

// Colours and small builders the screens share. Device text sticks to ASCII:
// the built-in Montserrat fonts have nothing else (the philo_num_* fonts
// add the degree sign).
namespace ui {

namespace color {
inline lv_color_t text() { return theme::palette().text; }
inline lv_color_t dim() { return theme::palette().dim; }
inline lv_color_t accent() { return theme::palette().accent; }
inline lv_color_t good() { return theme::palette().good; }
inline lv_color_t bad() { return theme::palette().bad; }
inline lv_color_t warn() { return theme::palette().warn; }
inline lv_color_t card() { return theme::palette().card; }
inline lv_color_t raised() { return theme::palette().raised; }
}  // namespace color

// A frosted panel over the background picture.
void cardStyle(lv_obj_t* obj, int radius = 22);

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t c, const char* text = "");
// A plain box: no scrolling, no clicks of its own (they bubble up).
lv_obj_t* box(lv_obj_t* parent);
lv_obj_t* button(lv_obj_t* parent, const char* text, std::function<void()> onClick,
                 lv_color_t bg = color::raised());
// A dimmed full-screen layer on top, with a centred card; returns the card.
lv_obj_t* modal(lv_obj_t* layer, int width, lv_obj_t** backdrop);

// The largest of the philo_num fonts (180, 96, 48) that fits text in maxW x maxH.
const lv_font_t* numFont(const char* text, int maxW, int maxH);

// Runs fn on the next LVGL cycle, so it may delete the object whose event
// is running. Buttons made with button() already do this.
void later(std::function<void()> fn);

// Delete obj along with its closure when an LVGL callback holds one.
void onDelete(lv_obj_t* obj, std::function<void()> fn);

// A sheet: a large card over the dashboard with a title, a Close button and a
// scrolling body, for a widget's details (see widgets::onTap). fill builds
// the body and may return a tick, run 4 times a second while it is open (it
// may clean and rebuild the body). Tapping outside or Close shuts it, and so
// does the dashboard being rebuilt. One at a time: opening replaces it.
using SheetTick = std::function<void()>;
void openSheet(const std::string& title, std::function<SheetTick(lv_obj_t* body)> fill);
void setSheetTitle(const std::string& title);
void closeSheet();
bool sheetOpen();

}  // namespace ui
