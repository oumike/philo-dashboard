// SPDX-License-Identifier: GPL-3.0-or-later
// Include before any Lua header.
#pragma once

#include <climits>

// GCC's limits.h on the ESP toolchain only has these for C99, not C++, and
// luaconf.h needs them for 64-bit Lua integers.
#ifndef LLONG_MAX
#define LLONG_MAX __LONG_LONG_MAX__
#define LLONG_MIN (-LLONG_MAX - 1LL)
#define ULLONG_MAX (LLONG_MAX * 2ULL + 1ULL)
#endif
