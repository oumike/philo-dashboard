// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

// Lua widget scripts (docs/WIDGETS.md), kept on the flash file system as
// /widgets/<id>.lua and registered as widget types at boot.
namespace scripts {

struct Info {
  std::string id, name;
  size_t bytes = 0;
  std::string error;  // why it isn't registered; empty when it is
};

void begin();
bool has(const std::string& id);  // a registered script widget
std::vector<Info> list();
bool source(const std::string& id, std::string& out);
// Checks and stores a script, replacing one with the same id; err says what's
// wrong with it. The dashboard rebuilds so widgets pick it up.
bool save(const std::string& src, std::string& id, std::string& err);
bool remove(const std::string& id);

// Memory for Lua states: PSRAM on the Tab5.
void* luaRealloc(void* p, size_t n);
uint32_t luaClock();

}  // namespace scripts
