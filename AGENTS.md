# Notes for coding agents

Philo is a desktop-dashboard firmware for the M5Stack Tab5 (ESP32-P4, LVGL 9, PlatformIO/Arduino).

- **Adding a widget:** one file in `src/widgets/`. Read `docs/WIDGETS.md` first and follow its rules (ASCII only, `ui::color::` palette, never block).
- Platform-independent logic lives in `lib/core` (config, layout, pairing, backup, widget registry) and has native tests: `pio test -e native`.
- Firmware: `scripts/build-upload-monitor.sh -B` (build only; `-T` adds the native tests), or `pio run -e tab5` (PlatformIO core in `.pio-core`; use a `pio` that isn't a `.postN` release). Don't run it at the same time as the native tests, because they share `.pio/build`.
- Real data: widgets read `feeds::` snapshots in their tick and never fetch themselves. Put response parsers in `lib/core/src/feed_data.cpp`, with tests.
- Lua: `lib/lua` is stock Lua 5.4.7, compiled as C++ by `lib/luaw/src/lua_onefile.cpp`. Include `lua.h`/`lauxlib.h`, never `lua.hpp`. One suite: `pio test -e native -f test_luaw`.
- Look: pastel blue/green, full background images, dark text, with a night mode. No cyberpunk or neon.
- In LVGL event handlers, defer anything that deletes objects via `ui::later()`.
