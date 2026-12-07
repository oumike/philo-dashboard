# Writing a widget

A widget is **one `.cpp` file in `src/widgets/`**. Nothing else needs to be
edited: the file registers itself, and the web config, settings validation,
backups and layout engine pick it up automatically.

## Minimal example

```cpp
// SPDX-License-Identifier: GPL-3.0-or-later
// One line saying what this widget shows.
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

Tick counterWidget(lv_obj_t* card, const Ctx& c) {
  column(card);
  header(card, c, c.str("title").c_str());
  lv_obj_t* n = label(card, numFont("9999", c.w, c.h / 2), color::text());
  int count = (int)c.num("start");
  return [=]() mutable { lv_label_set_text_fmt(n, "%d", count++); };  // ~1 Hz
}

}  // namespace

PHILO_WIDGET("counter", "Counter", "Counts up once a second", kAllSizes,
             R"([{"key":"title","label":"Title","type":"text","default":"Counter"},
                 {"key":"start","label":"Start at","type":"number","default":0,"min":0,"max":1000}])",
             counterWidget);
```

Build with `pio run -e tab5`. The widget then shows up in the web config's
widget list.

## `PHILO_WIDGET(id, name, description, sizes, options, createFn)`

| Arg | Meaning |
|---|---|
| `id` | `[a-z0-9_-]`, at most 32 chars. Stored in settings and backups, so **never rename it**. |
| `name`, `description` | Shown in the web config. |
| `sizes` | `kAllSizes`, or `sizeBit(Size::Quarter) \| sizeBit(Size::Eighth)` etc. |
| `options` | JSON list of option fields, `"[]"` if none (see below). |
| `createFn` | `Tick fn(lv_obj_t* card, const Ctx& c)` |

Sizes on the grid (landscape is 4x2 cells, portrait is 2x4):
full = 8 cells, half = 4, quarter = 2, eighth = 1.

## Options schema

Each field: `{"key", "label", "type", "default", ...}`.

| type | extra keys | value |
|---|---|---|
| `text` | `maxLen` (default 64) | string |
| `textarea` | `maxLen` (default 512) | string |
| `number` | `min`, `max` | number |
| `bool` | | true/false |
| `select` | `choices: ["a","b"]` | one of choices |

Defaults live **only** in the schema: `Ctx::opts` already has them filled
in. Read values with `c.str("key")`, `c.num("key")`, `c.flag("key")`.
Settings are checked against the schema on save. Widgets of a type this
firmware doesn't know are kept, options included, and shown as placeholders.

## `Ctx`

`size`, `w`/`h` (content area in px, padding already removed), `portrait`,
`cells` (grid position), `opts`, plus `small()` (eighth) and `big()` (half
or full). Lay out for the space you get. Check every size you allow in both
orientations; the `layout_test` widget and the web preview help with that.

## Rules

- **Text is ASCII only.** The Montserrat fonts have ASCII plus `LV_SYMBOL_*`.
  `numFont()` (philo_num_48/96/180) has only ` %+-./0123456789:°`. It's the
  only font with `°`.
- **Colours come from `ui::color::`** (`text()`, `dim()`, `accent()`,
  `good()`, `warn()`, ...). They follow day/night mode. No hard-coded colours,
  no neon.
- **No clickable children.** Taps and swipes belong to the dashboard (swipe
  pages, long-press opens settings). The dashboard strips the clickable flag
  anyway. For a tap on the whole card, see "Details on tap".
- **The tick runs about once a second** while the page exists. Keep it cheap.
  Capture objects by value; they live as long as the widget does.
- **Never block** (no HTTP, no `delay`) in create or tick. See "Real data".
- Helpers: `column`, `row`, `header`, `titleFont`, `ui::label`, `ui::box`,
  `ui::cardStyle`.

## Details on tap

A widget can open a sheet (a large modal over the dashboard) when its card is
tapped. Long press still opens settings, and swipes still change pages.

```cpp
widgets::onTap(card, [] {
  ui::openSheet("Details", [](lv_obj_t* body) -> ui::SheetTick {
    // build into body (a scrolling column); buttons are fine here
    return [] { /* runs every 250 ms while the sheet is open */ };
  });
});
```

- `fn` runs deferred (via `ui::later`), so it may rebuild the screen.
- Inside the sheet, children may be clickable. The same rules apply
  otherwise: ASCII, `ui::color::`, never block.
- The tick may call `ui::closeSheet()` or `ui::setSheetTitle()`.
- The sheet closes when the dashboard is rebuilt (settings, layout change),
  and auto-cycling pauses while it is open. `src/widgets/moshi.cpp` uses it.

## Real data

Widgets never touch the network. The **feeds service** (`src/feeds.h`) runs
one background task that fetches each subscribed URL over HTTPS on a
schedule, while Wi-Fi is up and the clock is set. Widgets that ask for the
same URL and headers share one fetch.

```cpp
auto feed = feeds::subscribe({"https://api.example.com/x", 900});
uint32_t ver = 0;
return [=]() mutable {
  feeds::Snapshot s;
  if (!feeds::latest(feed, ver, s)) return;  // nothing new
  std::string err;
  if (!feeds::read(s, err, [&](const std::string& body, std::string& e) {
        return parseX(body, e);  // fills e when the body is no good
      }))
    lv_label_set_text(note, err.c_str());
};
```

- The fetch lives as long as some widget holds the `Handle`, so capture it
  in the tick.
- After a failure the next try comes sooner: 15 s, then doubling up to the
  interval. The last good body is kept, so stale data still shows.
- Keep parsers in `lib/core/src/feed_data.cpp` so they get native tests.
  Weather (Open-Meteo), stocks (Yahoo) and GitHub use real data.
- Requests can also set `method` (GET, POST, PROPFIND, REPORT), `body`,
  `maxBytes` (default 256 KB) and a `key` (which fetches are shared).
  `prepare(Call&, err)` runs on the feeds task just before each fetch, for
  example to add a fresh OAuth token; `digest(status, body&, err)` turns the
  reply into something smaller before it is stored. `src/calendars.cpp`
  (the calendar widget's accounts) uses both.
- A field's `ui` key is passed to the web page untouched; the calendar
  widget uses `calSources` (a list of calendars, each with a colour) to get
  account and calendar pickers there; `calAccount`, `calUrl` and
  `calCalendar` remain for widgets set up before it. `moshiHost` picks a
  host from the web page's moshi-hook hosts list.

## Lua widgets

Widgets can also be Lua 5.4 scripts, written in the web config's Layout tab
(**New Lua widget**, or **Edit** in the widget list). They aren't compiled into
the firmware. They're kept on flash as `/widgets/<id>.lua`, checked when saved
and registered at boot, so they show up in the widget list like any other
widget. Backups don't include them.

```lua
widget {
  id = "btc",                -- lowercase letters, digits, _ and -
  name = "Bitcoin",
  description = "BTC price from Coinbase",
  sizes = {"eighth", "quarter", "half"},   -- default: all sizes
  options = {                -- same schema as C++ widgets (above)
    {key = "cur", label = "Currency", type = "select", choices = {"USD", "EUR"}, default = "USD"},
  },
}

-- Runs once to build the card. The function it returns (optional) runs
-- every second.
function create(w)
  w.header("Bitcoin")
  local price = w.label("--", {font = w.small and "large" or "bignum"})
  local note = w.label("Loading...", {color = "dim", font = "small"})
  local feed = w.fetch("https://api.coinbase.com/v2/prices/BTC-" .. w.opt.cur .. "/spot", 300)
  return function()
    if not feed:changed() then return end
    local d, err = feed:json()
    if d and d.data then
      price:text(string.format("%.0f", tonumber(d.data.amount)))
      note:text(w.opt.cur)
    else
      note:text(feed:error() or err)
    end
  end
end
```

**`w`** (call as `w.x(...)` or `w:x(...)`):

| | |
|---|---|
| `w.label(text, opts)` | `opts.font`: `small`, `body` (default), `large`, `title`, `huge`, `giant`, `num`, `bignum`, `hugenum` (the `num` fonts have digits and ` %+-./:°` only). `opts.color`: `text`, `dim`, `accent`, `good`, `bad`, `warn`. `opts.wrap`: `true` or `"dots"`. `opts.align`: `left`, `center`, `right`. |
| `w.header(text)` | The card title. |
| `w.row(opts)`, `w.column(opts)` | Containers. `opts.gap`, `opts.align` and `opts.cross` (`start`, `center`, `end`, `between`, `around`, `evenly`), `opts.full`. |
| `w.bar(opts)` | `min`, `max`, `value`, `color`. |
| `w.chart(opts)` | A line chart that scales to its points. `color`. |
| `w.fetch(url, everySec, headers)` | A feed (at most 8 per widget). `everySec` defaults to 600, from 30 up to a week. |
| `w.size`, `w.width`, `w.height`, `w.portrait`, `w.small`, `w.big` | The space you got. |
| `w.opt` | The options, defaults filled in. |

Every builder also takes `opts.parent` (a row or column), `opts.grow` and
`opts.height`.

- **Objects:** `:text(s)`, `:color(name)`, `:font(name)` (labels), `:value(n)`
  (bars), `:points({...})` (charts), `:show(bool)`. All of them return the
  object, so calls can be chained.
- **Feeds:** `:changed()` (true once per new fetch), `:ok()`, `:error()`,
  `:status()`, `:text()`, `:json()` (decoded once per fetch; `nil, why` if
  it's not JSON), `:age()` (seconds since the last good fetch).
- **Also there:** `json.decode`, `json.encode`, `json.null`; `print` (goes to
  the serial log); `string`, `table`, `math`, `utf8`, `coroutine`; `os.time`,
  `os.date`, `os.clock`, `os.difftime`. There is no file, `io`, `load` or
  `require`.
- **Limits:** 512 KB of memory per widget, 200 ms for `create`, 50 ms per
  tick, 32 KB of source. Going past a limit, or any error, puts "Script
  error: ..." on the card, and the widget stops until the dashboard is
  rebuilt.
- The same rules as C++ widgets apply: ASCII text, palette colours only.
  A script can't use an id that a built-in widget already has.

Under the hood: `lib/lua` is stock Lua 5.4.7 (headers only). `lib/luaw`
compiles it as C++, so Lua errors unwind C++ destructors, and adds the
sandbox, JSON and `inspect()`. It has native tests (`test/test_luaw`).
`src/widgets/lua_widget.cpp` is the `w` API, and `src/scripts.cpp` is the
store.
