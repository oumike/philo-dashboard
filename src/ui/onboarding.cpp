// SPDX-License-Identifier: GPL-3.0-or-later
// First run: join Wi-Fi here (on-screen keyboard) or from a phone through the
// setup hotspot, restore a backup from SD, or skip.
#include <Arduino.h>

#include "app.h"
#include "backup_store.h"
#include "net.h"
#include "ui/common.h"
#include "ui/screens.h"

namespace ui::onboarding {
namespace {

bool shown = false;
lv_obj_t* status = nullptr;
lv_obj_t* phoneCard = nullptr;
bool apShown = false;
uint32_t joinedAt = 0, lastTick = 0;

lv_obj_t* panel(lv_obj_t* parent, int w) {
  lv_obj_t* c = box(parent);
  cardStyle(c, 26);
  lv_obj_set_size(c, w, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(c, 30, 0);
  lv_obj_set_style_pad_row(c, 16, 0);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return c;
}

lv_obj_t* para(lv_obj_t* parent, const lv_font_t* f, lv_color_t c, const std::string& text) {
  lv_obj_t* l = label(parent, f, c, text.c_str());
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  return l;
}

std::string qrEscape(const std::string& s) {
  std::string o;
  for (char ch : s) {
    if (ch == '\\' || ch == ';' || ch == ',' || ch == ':' || ch == '"') o += '\\';
    o += ch;
  }
  return o;
}

void fillPhoneCard() {
  lv_obj_clean(phoneCard);
  apShown = net::apUp();
  label(phoneCard, &lv_font_montserrat_32, color::text(), "Set up from your phone");
  if (!apShown) {
    para(phoneCard, &lv_font_montserrat_24, color::dim(),
         "The setup hotspot starts if the device can't join Wi-Fi.");
    return;
  }
  lv_obj_t* r = box(phoneCard);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r, 24, 0);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* qr = lv_qrcode_create(r);
  lv_qrcode_set_size(qr, 200);
  lv_qrcode_set_dark_color(qr, lv_color_hex(0x1f2d3d));
  lv_qrcode_set_light_color(qr, lv_color_white());
  lv_obj_set_style_border_color(qr, lv_color_white(), 0);
  lv_obj_set_style_border_width(qr, 10, 0);
  const std::string wifi = "WIFI:T:WPA;S:" + qrEscape(net::apSsid()) + ";P:" + qrEscape(net::apPassword()) + ";;";
  lv_qrcode_update(qr, wifi.data(), wifi.size());
  lv_obj_t* steps = box(r);
  lv_obj_set_height(steps, LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(steps, 1);
  lv_obj_set_flex_flow(steps, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(steps, 10, 0);
  para(steps, &lv_font_montserrat_24, color::text(), "1. Scan to join, or join:");
  para(steps, &lv_font_montserrat_28, color::accent(), net::apSsid());
  para(steps, &lv_font_montserrat_24, color::text(), "Password " + net::apPassword());
  para(steps, &lv_font_montserrat_24, color::text(), std::string("2. Open http://") + net::kApIp);
  para(steps, &lv_font_montserrat_24, color::text(), "3. Type the code shown here");
}

void setStatus(const std::string& s, lv_color_t c) {
  lv_label_set_text(status, s.c_str());
  lv_obj_set_style_text_color(status, c, 0);
}

}  // namespace

void build() {
  dashboard::leave();
  leave();
  shown = true;
  lv_obj_t* scr = lv_screen_active();
  lv_obj_clean(scr);
  theme::applyBackground(scr);
  lv_obj_t* root = box(scr);
  lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(root, 36, 0);
  lv_obj_set_style_pad_row(root, 20, 0);
  lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t* head = panel(root, LV_PCT(100));
  lv_obj_set_style_pad_all(head, 22, 0);
  label(head, &lv_font_montserrat_48, color::text(), "Welcome to Philo");
  para(head, &lv_font_montserrat_24, color::dim(), "Let's get this dashboard on your Wi-Fi.");

  const int w = lv_obj_get_width(scr), h = lv_obj_get_height(scr);
  const bool portrait = h > w;
  lv_obj_t* cards = box(root);
  lv_obj_set_size(cards, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(cards, portrait ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_gap(cards, 20, 0);
  lv_obj_set_flex_align(cards, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  const int cw = portrait ? w - 72 : (w - 72 - 20) / 2;

  lv_obj_t* here = panel(cards, cw);
  label(here, &lv_font_montserrat_32, color::text(), "Set up here");
  para(here, &lv_font_montserrat_24, color::dim(), "Pick your network and type its password on the screen.");
  button(here, LV_SYMBOL_WIFI "  Choose network", [] { wifisetup::open(); }, color::accent());

  phoneCard = panel(cards, cw);
  fillPhoneCard();

  status = label(root, &lv_font_montserrat_28, color::text());
  lv_obj_set_width(status, LV_PCT(100));
  lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(status, LV_LABEL_LONG_MODE_WRAP);

  lv_obj_t* foot = box(root);
  lv_obj_set_size(foot, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(foot, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(foot, 16, 0);
  lv_obj_set_flex_align(foot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  std::vector<backupstore::FileInfo> backups;
  if (backupstore::listSd(backups).ok && !backups.empty())
    button(foot, LV_SYMBOL_SD_CARD "  Restore from SD card", [] { restore::open(); });
  button(foot, "Skip for now", [] {
    app::apply(app::cfg());  // saved settings mean no onboarding next boot
    dashboard::build(0);
  });
  tick();
}

void tick() {
  if (!shown) return;
  const uint32_t now = millis();
  if (now - lastTick < 500) return;
  lastTick = now;
  if (net::apUp() != apShown) fillPhoneCard();
  const std::string ssid = net::ssid();
  if (net::connected()) {
    if (!joinedAt) joinedAt = now;
    setStatus("Connected to " + ssid + ". Arrange widgets at http://" + net::ip() + " or http://" +
                  net::kHostName + ".local",
              color::good());
    if (now - joinedAt > 6000 && !wifisetup::isOpen()) {
      later([] { dashboard::build(0); });
      shown = false;
    }
    return;
  }
  joinedAt = 0;
  if (net::connecting())
    setStatus("Joining " + ssid + "...", color::text());
  else if (!net::error().empty())
    setStatus("Couldn't join " + ssid + ": " + net::error(), color::bad());
  else
    setStatus("", color::text());
}

bool active() { return shown; }

void leave() {
  shown = false;
  status = phoneCard = nullptr;
  joinedAt = 0;
}

}  // namespace ui::onboarding
