// SPDX-License-Identifier: GPL-3.0-or-later
// Lua (lib/lua) built as C++, like Lua's own onelua.c: errors become C++
// exceptions, so they unwind the bindings' C++ objects properly.
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif

// Standard headers first: llex.c defines a macro named next.
#include <cctype>
#include <cerrno>
#include <cfloat>
#include <clocale>
#include <cmath>
#include <csetjmp>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "luaw_prefix.h"

#define LUA_CORE
#define LUA_LIB
#include "lprefix.h"
#include "luaconf.h"

#include "lzio.c"
#include "lctype.c"
#include "lopcodes.c"
#include "lmem.c"
#include "lundump.c"
#include "ldump.c"
#include "lstate.c"
#include "lgc.c"
#include "llex.c"
#include "lcode.c"
#include "lparser.c"
#include "ldebug.c"
#include "lfunc.c"
#include "lobject.c"
#include "ltm.c"
#include "lstring.c"
#include "ltable.c"
#include "ldo.c"
#include "lvm.c"
#include "lapi.c"

#include "lauxlib.c"
#include "lbaselib.c"
#include "lcorolib.c"
#include "lmathlib.c"
#include "loslib.c"
void luaw_matchStep(lua_State* L);  // luaw.cpp
#define LUAW_MATCH_STEP(L) luaw_matchStep(L)
#include "lstrlib.c"
#include "ltablib.c"
#include "lutf8lib.c"
