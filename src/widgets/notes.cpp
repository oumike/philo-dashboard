// SPDX-License-Identifier: GPL-3.0-or-later
// Text typed in the web config.
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

Tick notesWidget(lv_obj_t* card, const Ctx& c) {
  column(card, 10);
  header(card, c, c.str("title").c_str());
  lv_obj_t* l = label(card, c.small() ? &lv_font_montserrat_20 : &lv_font_montserrat_28, color::text(),
                      c.str("text").c_str());
  lv_obj_set_width(l, LV_PCT(100));
  lv_obj_set_flex_grow(l, 1);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  return nullptr;
}

}  // namespace

PHILO_WIDGET("notes", "Notes", "Your own text", kAllSizes,
             R"([{"key":"title","label":"Title","type":"text","default":"Notes"},
                 {"key":"text","label":"Text","type":"textarea","default":"- Order filament\n- Call the bank\n- Water the plants"}])",
             notesWidget);
