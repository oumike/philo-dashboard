// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "widgets/widget.h"

namespace widgets {

// Builds a widget from the Lua script registered as id (src/scripts.h).
Tick createLua(const std::string& id, lv_obj_t* card, const Ctx& c);

}  // namespace widgets
