// SPDX-License-Identifier: GPL-3.0-or-later
// Pick a backup on the SD card and restore it (the device then restarts).
#include <Arduino.h>

#include <vector>

#include "backup_store.h"
#include "display.h"
#include "ui/common.h"
#include "ui/screens.h"
#include "ui/ui.h"

namespace ui::restore {
namespace {

lv_obj_t* backdrop = nullptr;
std::vector<backupstore::FileInfo> files;

void confirm(const std::string& name) {
  close();
  const int w = std::min(display::width() - 48, 720);
  lv_obj_t* c = modal(lv_layer_top(), w, &backdrop);
  label(c, &lv_font_montserrat_32, color::text(), "Restore this backup?");
  lv_obj_t* l = label(c, &lv_font_montserrat_24, color::dim(),
                      (name + "\n\nIts settings, Wi-Fi and layout replace the current ones, then the device restarts.").c_str());
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_t* r = box(c);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(r, 16, 0);
  button(r, "Cancel", [] { open(); });
  button(r, "Restore", [name] {
    std::string json;
    backupstore::Result res = backupstore::readSd(name, json);
    if (res.ok) res = backupstore::applyAndRestart(json);
    toast(res.message, !res.ok);
    if (res.ok) close();
  }, color::accent());
}

}  // namespace

void open() {
  close();
  const int w = std::min(display::width() - 48, 760);
  lv_obj_t* c = modal(lv_layer_top(), w, &backdrop);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* head = box(c);
  lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(head, &lv_font_montserrat_32, color::text(), "Restore from SD");
  button(head, LV_SYMBOL_CLOSE, [] { close(); });

  const backupstore::Result r = backupstore::listSd(files);
  if (!r.ok || files.empty()) {
    label(c, &lv_font_montserrat_24, r.ok ? color::dim() : color::bad(),
          r.ok ? "No backups on the SD card." : r.message.c_str());
    return;
  }
  for (const auto& f : files) {
    char size[24];
    snprintf(size, sizeof size, "   %u KB", unsigned((f.size + 1023) / 1024));
    const std::string name = f.name;
    lv_obj_t* b = button(c, (name + size).c_str(), [name] { confirm(name); });
    lv_obj_set_width(b, LV_PCT(100));
  }
}

void close() {
  if (backdrop) lv_obj_delete(backdrop);
  backdrop = nullptr;
}

bool isOpen() { return backdrop != nullptr; }

}  // namespace ui::restore
