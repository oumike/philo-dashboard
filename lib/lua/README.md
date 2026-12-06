# Lua 5.4.7

Sources from https://www.lua.org/ftp/lua-5.4.7.tar.gz
(sha256 9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30),
MIT licence (see LICENSE). Left out on purpose: `lua.c`, `luac.c`, `linit.c`,
`liolib.c`, `loadlib.c`, `ldblib.c` and `lua.hpp`.

One change: `lstrlib.c` calls `LUAW_MATCH_STEP(L)` (a no-op unless defined)
at the top of `match()`, so pattern backtracking, which runs in C and never
reaches the count hook, still keeps to the widget time budget.

Nothing is compiled from here: `lib/luaw/src/lua_onefile.cpp` builds them as
C++, so a Lua error is an exception that runs C++ destructors on the way out
(include `lua.h`, never an `extern "C"` wrapper). Widgets get the sandbox from
`lib/luaw`, not `luaL_openlibs`.
