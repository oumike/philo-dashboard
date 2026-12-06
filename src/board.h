// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace fs {
class FS;
}

// The Tab5 as the dashboard uses it. The panel is native portrait
// (720x1280); rotation.h maps the UI's frame onto it.
namespace board {

constexpr int kNativeW = 720, kNativeH = 1280;

const char* name();
// I2C, expanders, panel, touch, accelerometer and the C6's power and pins.
// Call before WiFi starts.
void begin();

uint16_t* frame();               // the panel's RGB565 frame buffer, native
void flushRows(int y0, int y1);  // native rows written since the last flush
void backlight(uint8_t level);   // 0 off .. 255 full

// True while a finger is down; native panel pixels.
bool readTouch(int16_t& x, int16_t& y);
// Gravity in native axes (x right, y down, z out of the screen).
bool hasTilt();
bool readTilt(float& gx, float& gy, float& gz);

// microSD, mounted one operation at a time: pair a non-null sdMount() with
// sdUnmount().
fs::FS* sdMount();
void sdUnmount();

// A full system reset (esp_restart() leaves the DSI panel dark on the P4).
void restart();

}  // namespace board
