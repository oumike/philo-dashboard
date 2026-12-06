// SPDX-License-Identifier: GPL-3.0-or-later
// A browser asked for the web config: show its one-time code and let the
// person here allow or deny it.
#include <Arduino.h>

#include "app.h"
#include "display.h"
#include "ui/common.h"
#include "ui/screens.h"
#include "ui/ui.h"

namespace ui::pairprompt {
namespace {

lv_obj_t* backdrop = nullptr;
uint32_t shownSerial = 0;

void show() {
  philo::Pairing& p = app::pairing();
  shownSerial = p.serial();
  const int w = std::min(display::width() - 48, 640);
  lv_obj_t* c = modal(lv_layer_sys(), w, &backdrop);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(c, &lv_font_montserrat_32, color::text(), "Web config request");
  label(c, &lv_font_montserrat_24, color::dim(), ("From " + p.client()).c_str());
  label(c, &philo_num_180, color::accent(), p.code().c_str());
  lv_obj_t* hint = label(c, &lv_font_montserrat_24, color::dim(),
                         "Type this code in the browser, or allow it here.");
  lv_obj_set_width(hint, LV_PCT(100));
  lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(hint, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_t* r = box(c);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  button(r, "Deny", [] {
    app::pairing().deny();
    close();
  }, color::bad());
  button(r, "Allow", [] {
    app::pairing().approve();
    close();
    toast("Browser allowed");
  }, color::good());
}

}  // namespace

void sync() {
  philo::Pairing& p = app::pairing();
  const bool want = p.pending(millis());
  if (want && (!backdrop || shownSerial != p.serial())) {
    close();
    show();
  } else if (!want && backdrop) {
    close();
  }
}

void close() {
  if (backdrop) lv_obj_delete(backdrop);
  backdrop = nullptr;
}

}  // namespace ui::pairprompt
