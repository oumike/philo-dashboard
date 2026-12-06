// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <ArduinoJson.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "luaw_prefix.h"
// After luaw_prefix.h.
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

// Lua for widget scripts (docs/WIDGETS.md). A Vm is one sandboxed Lua state:
// - memory is capped; going over is a Lua "not enough memory" error;
// - every run()/call() has a time budget, enforced by a count hook, so a
//   runaway loop is an error and never hangs the dashboard;
// - setmetatable refuses __gc (finalizers run with hooks off, so they would
//   escape the budget);
// - only text chunks (no bytecode) and safe libraries: base without
//   dofile/loadfile/load, string, table, math, utf8, coroutine, and os with
//   just time/date/clock/difftime; plus json.decode/json.encode/json.null and
//   a print that goes to the log hook.
// Nothing here knows about LVGL or the network; the firmware adds those.
namespace luaw {

using Clock = uint32_t (*)();                 // milliseconds
using Realloc = void* (*)(void* p, size_t n);  // n == 0 frees; default realloc/free
using Log = void (*)(const char* line);

struct Limits {
  size_t memBytes = 512 * 1024;
  uint32_t budgetMs = 100;
};

void setLog(Log log);  // print() and errors; default stdout

class Vm {
 public:
  Vm(const Limits& limits, Clock clock, Realloc mem = nullptr);
  ~Vm();
  Vm(const Vm&) = delete;
  Vm& operator=(const Vm&) = delete;

  bool ok() const { return L_ != nullptr; }
  lua_State* L() const { return L_; }
  size_t memUsed() const { return used_; }
  void setBudget(uint32_t ms) { limits_.budgetMs = ms; }

  // Compiles text (bytecode is refused) and runs it.
  bool run(std::string_view src, const char* chunkName, std::string& err);
  // lua_pcall within the time budget; err is the message when it fails.
  bool call(int nargs, int nresults, std::string& err);

  static Vm* of(lua_State* L);
  // Errors when the running call is over its time budget. Lua calls it from
  // the C pattern matcher, which the count hook doesn't reach.
  void checkBudget(lua_State* L);

 private:
  static void* alloc(void* ud, void* p, size_t osize, size_t nsize);
  static void hook(lua_State* L, lua_Debug* ar);

  lua_State* L_ = nullptr;
  Limits limits_;
  Clock clock_;
  Realloc mem_;
  size_t used_ = 0;
  uint32_t started_ = 0;
  int depth_ = 0;
  uint32_t steps_ = 0;
};

// JSON <-> Lua. Objects and arrays become tables (arrays from 1), null becomes
// json.null so arrays keep their length. Lua to JSON: a table with keys 1..n
// is an array, any other table an object with string keys; {} is [].
void pushJson(lua_State* L, JsonVariantConst v);
bool toJson(lua_State* L, int idx, JsonVariant out, std::string& err);

// What a script declares with widget{...}.
struct ScriptInfo {
  std::string id, name, description;
  uint8_t sizes = 0x0f;
  std::string options = "[]";  // JSON, as philo::WidgetType::options
};
constexpr size_t kMaxScriptBytes = 32 * 1024;
// Runs the script in a fresh Vm and checks it: widget{} with a good id
// ([a-z0-9_-], 1-32 chars), sizes and options, and a create function.
bool inspect(std::string_view src, Clock clock, ScriptInfo& out, std::string& err, Realloc mem = nullptr);

}  // namespace luaw
