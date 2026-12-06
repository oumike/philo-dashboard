// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

// The device UI: onboarding until Wi-Fi is set up (or skipped), then the
// dashboard. Settings, Wi-Fi setup, restore and the pairing prompt sit on top.
namespace ui {

void begin();
void loop();

// The saved settings changed; layout: the pages did.
void configChanged(bool layout);
void toast(const std::string& text, bool error = false);

}  // namespace ui
