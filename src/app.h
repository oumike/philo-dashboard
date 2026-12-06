// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

#include "config.h"
#include "pairing.h"

// The running settings and the actions both the device UI and the web
// config take. Everything runs on the Arduino loop task.
namespace app {

void begin();  // loads the settings
void loop();

const philo::Config& cfg();
bool configured();  // settings were saved before (else: onboarding)
philo::Pairing& pairing();

// Saves next and applies what changed: Wi-Fi, rotation, brightness, layout.
void apply(const philo::Config& next);
void setWifi(const std::string& ssid, const std::string& pass);
void setRotation(int rotation);  // philo::kRotationAuto or 0..3

void restartSoon(uint32_t ms);

}  // namespace app
