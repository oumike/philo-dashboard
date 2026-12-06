// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <lvgl.h>

#include <functional>

// The UI's parts, for ui.cpp to drive.
namespace ui {

namespace dashboard {
void build(int page);  // replaces the screen's content
void tick();           // ~10 Hz
int page();
bool active();
void leave();
}  // namespace dashboard

namespace onboarding {
void build();
void tick();
bool active();
void leave();
}  // namespace onboarding

namespace settings {
void open();
void close();
bool isOpen();
}  // namespace settings

namespace wifisetup {
// onDone runs after the user picks a network and connects (not on cancel).
void open(std::function<void()> onDone = nullptr);
void close();
bool isOpen();
}  // namespace wifisetup

namespace restore {
void open();
void close();
bool isOpen();
}  // namespace restore

namespace pairprompt {
void sync();  // shows or hides it to match the pairing state
void close();
}  // namespace pairprompt

// Tilt auto-rotation waits while text is being typed.
bool typing();
// Rotates now, if the setting or the tilt asks for a different one.
void applyRotation();

}  // namespace ui
