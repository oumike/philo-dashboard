// SPDX-License-Identifier: GPL-3.0-or-later
// Join a network from the device: pick from a scan (or type a hidden one's
// name), type the password on the on-screen keyboard.
#include <Arduino.h>

#include <string>
#include <vector>

#include "app.h"
#include "net.h"
#include "store.h"
#include "ui/common.h"
#include "ui/screens.h"
#include "ui/ui.h"

namespace ui::wifisetup {
namespace {

lv_obj_t* root = nullptr;
lv_obj_t* body = nullptr;
lv_timer_t* poll = nullptr;
std::function<void()> done;
std::vector<net::Network> found;

void showList();

lv_obj_t* resetBody() {
  lv_obj_clean(body);
  return body;
}

lv_obj_t* textarea(lv_obj_t* parent, const char* placeholder) {
  lv_obj_t* ta = lv_textarea_create(parent);
  lv_textarea_set_one_line(ta, true);
  lv_textarea_set_placeholder_text(ta, placeholder);
  lv_obj_set_width(ta, LV_PCT(100));
  lv_obj_set_style_text_font(ta, &lv_font_montserrat_28, 0);
  lv_obj_set_style_radius(ta, 12, 0);
  return ta;
}

void connect(const std::string& ssid, lv_obj_t* passTa) {
  std::string pass = passTa ? lv_textarea_get_text(passTa) : "";
  if (ssid.empty()) {
    toast("Enter the network name", true);
    return;
  }
  app::setWifi(ssid, pass);
  store::wipe(pass);
  if (passTa) lv_textarea_set_text(passTa, "");
  toast("Joining " + ssid + "...");
  auto cb = done;
  close();
  if (cb) cb();
}

// ssid empty: a hidden network, so its name gets a field too.
void showPassword(const std::string& ssid, bool secure) {
  lv_obj_t* b = resetBody();
  lv_obj_t* ssidTa = nullptr;
  if (ssid.empty()) {
    label(b, &lv_font_montserrat_24, color::dim(), "Network name");
    ssidTa = textarea(b, "Network name");
  } else {
    label(b, &lv_font_montserrat_28, color::text(), ("Password for " + ssid).c_str());
  }
  lv_obj_t* passTa = nullptr;
  if (secure) {
    passTa = textarea(b, "Password");
    lv_textarea_set_password_mode(passTa, true);
    lv_obj_t* show = lv_checkbox_create(b);
    lv_checkbox_set_text(show, "Show password");
    lv_obj_set_style_text_font(show, &lv_font_montserrat_24, 0);
    lv_obj_add_event_cb(
        show,
        [](lv_event_t* e) {
          lv_obj_t* cb = lv_event_get_target_obj(e);
          lv_textarea_set_password_mode(static_cast<lv_obj_t*>(lv_event_get_user_data(e)),
                                        !lv_obj_has_state(cb, LV_STATE_CHECKED));
        },
        LV_EVENT_VALUE_CHANGED, passTa);
  }
  lv_obj_t* btns = box(b);
  lv_obj_set_size(btns, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(btns, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(btns, 16, 0);
  button(btns, "Back", [] { showList(); });
  auto go = [ssid, ssidTa, passTa] { connect(ssidTa ? lv_textarea_get_text(ssidTa) : ssid, passTa); };
  button(btns, "Connect", go, color::accent());

  lv_obj_t* first = ssidTa ? ssidTa : passTa;
  if (!first) return;
  lv_obj_t* kb = lv_keyboard_create(b);
  lv_obj_set_size(kb, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(kb, 1);
  lv_obj_set_style_min_height(kb, 260, 0);
  lv_obj_set_style_text_font(kb, &lv_font_montserrat_24, LV_PART_ITEMS);
  lv_keyboard_set_textarea(kb, first);
  for (lv_obj_t* ta : {ssidTa, passTa}) {
    if (!ta) continue;
    lv_obj_add_event_cb(
        ta, [](lv_event_t* e) {
          lv_keyboard_set_textarea(static_cast<lv_obj_t*>(lv_event_get_user_data(e)), lv_event_get_target_obj(e));
        },
        LV_EVENT_FOCUSED, kb);
  }
  lv_obj_add_state(first, LV_STATE_FOCUSED);
  // The keyboard's check key connects; its close key goes back.
  auto* fn = new std::function<void()>(go);
  lv_obj_add_event_cb(kb, [](lv_event_t* e) { later(*static_cast<std::function<void()>*>(lv_event_get_user_data(e))); },
                      LV_EVENT_READY, fn);
  lv_obj_add_event_cb(kb, [](lv_event_t* e) { delete static_cast<std::function<void()>*>(lv_event_get_user_data(e)); },
                      LV_EVENT_DELETE, fn);
  lv_obj_add_event_cb(kb, [](lv_event_t*) { later(showList); }, LV_EVENT_CANCEL, nullptr);
}

const char* bars(int rssi) {
  return rssi > -55 ? "Excellent" : rssi > -67 ? "Good" : rssi > -78 ? "Fair" : "Weak";
}

void fillList(lv_obj_t* list) {
  lv_obj_clean(list);
  for (size_t i = 0; i < found.size(); ++i) {
    const net::Network& n = found[i];
    std::string text = n.ssid + "   (" + bars(n.rssi) + (n.secure ? ", locked)" : ", open)");
    lv_obj_t* btn = lv_list_add_button(list, n.secure ? LV_SYMBOL_WIFI : LV_SYMBOL_WARNING, text.c_str());
    lv_obj_set_style_text_font(btn, &lv_font_montserrat_28, 0);
    lv_obj_set_style_pad_ver(btn, 18, 0);
    lv_obj_add_event_cb(
        btn, [](lv_event_t* e) {
          const size_t i = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
          if (i < found.size()) later([i] { showPassword(found[i].ssid, found[i].secure); });
        },
        LV_EVENT_CLICKED, reinterpret_cast<void*>(uintptr_t(i)));
  }
  lv_obj_t* other = lv_list_add_button(list, LV_SYMBOL_PLUS, "Other network...");
  lv_obj_set_style_text_font(other, &lv_font_montserrat_28, 0);
  lv_obj_set_style_pad_ver(other, 18, 0);
  lv_obj_add_event_cb(other, [](lv_event_t*) { later([] { showPassword("", true); }); }, LV_EVENT_CLICKED, nullptr);
}

void showList() {
  lv_obj_t* b = resetBody();
  lv_obj_t* top = box(b);
  lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* status = label(top, &lv_font_montserrat_24, color::dim(), "Looking for networks...");
  button(top, LV_SYMBOL_REFRESH " Scan again", [] {
    net::startScan();
    showList();
  });
  lv_obj_t* list = lv_list_create(b);
  lv_obj_set_width(list, LV_PCT(100));
  lv_obj_set_flex_grow(list, 1);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(list, 0, 0);
  if (!net::scanning()) fillList(list);

  if (poll) lv_timer_delete(poll);
  static lv_obj_t *sList, *sStatus;
  sList = list;
  sStatus = status;
  poll = lv_timer_create(
      [](lv_timer_t*) {
        if (!net::scanResults(found)) return;
        lv_timer_delete(poll);
        poll = nullptr;
        char b[48];
        snprintf(b, sizeof b, found.empty() ? "No networks found" : "%u networks", unsigned(found.size()));
        lv_label_set_text(sStatus, b);
        fillList(sList);
      },
      300, nullptr);
}

}  // namespace

void open(std::function<void()> onDone) {
  close();
  done = std::move(onDone);
  root = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(root);
  lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
  lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(root, color::card(), 0);
  lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(root, 28, 0);
  lv_obj_set_style_pad_row(root, 16, 0);
  lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* head = box(root);
  lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(head, &lv_font_montserrat_40, color::text(), "Wi-Fi");
  button(head, LV_SYMBOL_CLOSE " Close", [] { close(); });

  body = box(root);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(body, 14, 0);
  lv_obj_remove_flag(body, LV_OBJ_FLAG_EVENT_BUBBLE);

  found.clear();
  net::startScan();
  showList();
}

void close() {
  if (poll) {
    lv_timer_delete(poll);
    poll = nullptr;
  }
  if (root) lv_obj_delete(root);
  root = body = nullptr;
  done = nullptr;
}

bool isOpen() { return root != nullptr; }

}  // namespace ui::wifisetup
