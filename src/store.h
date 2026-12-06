// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "config.h"

// The Config in NVS (as its JSON, secrets included), and the setup hotspot's
// password, made once.
namespace store {

// False when nothing was saved yet: out is then defaultConfig().
bool load(philo::Config& out);
void save(const philo::Config& c);
std::string apPassword();
void wipe(std::string& s);  // zeroes a secret before it is freed

}  // namespace store
