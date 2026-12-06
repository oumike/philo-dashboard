// SPDX-License-Identifier: GPL-3.0-or-later
#include "luaw.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "config.h"
#include "widget_types.h"

namespace luaw {
namespace {

constexpr int kHookEvery = 1000;  // VM instructions between clock checks
constexpr int kMaxDepth = 32;     // JSON nesting either way
constexpr const char* kWidgetKey = "philo.widget";

void defaultLog(const char* line) {
  fputs(line, stdout);
  fputc('\n', stdout);
}
Log logFn = defaultLog;

int luaPrint(lua_State* L) {
  std::string line;
  const int n = lua_gettop(L);
  for (int i = 1; i <= n; ++i) {
    if (i > 1) line += '\t';
    size_t len;
    const char* s = luaL_tolstring(L, i, &len);
    line.append(s, len);
    lua_pop(L, 1);
  }
  logFn(line.c_str());
  return 0;
}

int jsonDecode(lua_State* L) {
  size_t len;
  const char* s = luaL_checklstring(L, 1, &len);
  JsonDocument d;
  const DeserializationError e = deserializeJson(d, s, len, DeserializationOption::NestingLimit(kMaxDepth));
  if (e != DeserializationError::Ok) {
    lua_pushnil(L);
    lua_pushstring(L, e == DeserializationError::NoMemory ? "out of memory" : "not valid JSON");
    return 2;
  }
  pushJson(L, d.as<JsonVariantConst>());
  return 1;
}

int jsonEncode(lua_State* L) {
  luaL_checkany(L, 1);
  JsonDocument d;
  std::string err, out;
  if (!toJson(L, 1, d.to<JsonVariant>(), err)) return luaL_error(L, "json.encode: %s", err.c_str());
  serializeJson(d, out);
  lua_pushlstring(L, out.data(), out.size());
  return 1;
}

int declareWidget(lua_State* L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  lua_settop(L, 1);
  lua_setfield(L, LUA_REGISTRYINDEX, kWidgetKey);
  return 0;
}

// setmetatable without __gc: Lua runs finalizers with hooks off, so one
// could loop forever, even inside lua_close.
int safeSetmetatable(lua_State* L) {
  if (lua_istable(L, 2)) {
    lua_pushliteral(L, "__gc");
    if (lua_rawget(L, 2) != LUA_TNIL) return luaL_error(L, "__gc metamethods aren't allowed");
    lua_pop(L, 1);
  }
  lua_pushvalue(L, lua_upvalueindex(1));
  lua_insert(L, 1);
  lua_call(L, lua_gettop(L) - 1, 1);
  return 1;
}

void keep(lua_State* L, const char* lib, std::initializer_list<const char*> names) {
  lua_getglobal(L, lib);
  lua_newtable(L);
  for (const char* n : names) {
    lua_getfield(L, -2, n);
    lua_setfield(L, -2, n);
  }
  lua_setglobal(L, lib);
  lua_pop(L, 1);
}

int openSandbox(lua_State* L) {
  luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
  luaL_requiref(L, LUA_COLIBNAME, luaopen_coroutine, 1);
  luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
  luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
  luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
  luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
  luaL_requiref(L, LUA_OSLIBNAME, luaopen_os, 1);
  lua_settop(L, 0);
  for (const char* n : {"dofile", "loadfile", "load"}) {
    lua_pushnil(L);
    lua_setglobal(L, n);
  }
  lua_getglobal(L, "string");
  lua_pushnil(L);
  lua_setfield(L, -2, "dump");
  lua_pop(L, 1);
  keep(L, "os", {"time", "date", "clock", "difftime"});
  lua_getglobal(L, "setmetatable");
  lua_pushcclosure(L, safeSetmetatable, 1);
  lua_setglobal(L, "setmetatable");
  lua_register(L, "print", luaPrint);
  lua_register(L, "widget", declareWidget);
  lua_newtable(L);
  lua_pushcfunction(L, jsonDecode);
  lua_setfield(L, -2, "decode");
  lua_pushcfunction(L, jsonEncode);
  lua_setfield(L, -2, "encode");
  lua_pushlightuserdata(L, nullptr);
  lua_setfield(L, -2, "null");
  lua_setglobal(L, "json");
  return 0;
}

bool isNull(lua_State* L, int idx) {
  return lua_isnil(L, idx) || (lua_islightuserdata(L, idx) && !lua_touserdata(L, idx));
}

bool toJsonAt(lua_State* L, int idx, JsonVariant out, std::string& err, int depth) {
  if (depth > kMaxDepth) {
    err = "nested too deep";
    return false;
  }
  switch (lua_type(L, idx)) {
    case LUA_TNIL: out.set(nullptr); return true;
    case LUA_TBOOLEAN: out.set(bool(lua_toboolean(L, idx))); return true;
    case LUA_TNUMBER:
      if (lua_isinteger(L, idx)) out.set(int64_t(lua_tointeger(L, idx)));
      else out.set(double(lua_tonumber(L, idx)));
      return true;
    case LUA_TSTRING: {
      size_t len;
      const char* s = lua_tolstring(L, idx, &len);
      out.set(std::string(s, len));
      return true;
    }
    case LUA_TLIGHTUSERDATA:
      if (!lua_touserdata(L, idx)) {
        out.set(nullptr);
        return true;
      }
      break;
    case LUA_TTABLE: {
      if (!lua_checkstack(L, 4)) {
        err = "nested too deep";
        return false;
      }
      size_t count = 0;
      bool strings = true;
      lua_Integer maxIndex = 0;
      lua_pushnil(L);
      while (lua_next(L, idx)) {
        ++count;
        if (lua_type(L, -2) == LUA_TNUMBER && lua_isinteger(L, -2)) {
          strings = false;
          const lua_Integer k = lua_tointeger(L, -2);
          if (k < 1) maxIndex = -1;
          else if (maxIndex >= 0 && k > maxIndex) maxIndex = k;
        } else if (lua_type(L, -2) == LUA_TSTRING) {
          maxIndex = -1;
        } else {
          lua_pop(L, 2);
          err = "table keys must be strings or 1..n";
          return false;
        }
        lua_pop(L, 1);
      }
      if (count == 0 || (!strings && maxIndex == lua_Integer(count))) {
        JsonArray a = out.to<JsonArray>();
        for (size_t i = 1; i <= count; ++i) {
          lua_rawgeti(L, idx, lua_Integer(i));
          const bool ok = toJsonAt(L, lua_gettop(L), a.add<JsonVariant>(), err, depth + 1);
          lua_pop(L, 1);
          if (!ok) return false;
        }
        return true;
      }
      if (!strings) {
        err = "a table must be a list (1..n) or have only string keys";
        return false;
      }
      JsonObject o = out.to<JsonObject>();
      lua_pushnil(L);
      while (lua_next(L, idx)) {
        const bool ok = toJsonAt(L, lua_gettop(L), o[lua_tostring(L, -2)].to<JsonVariant>(), err, depth + 1);
        lua_pop(L, 1);
        if (!ok) {
          lua_pop(L, 1);
          return false;
        }
      }
      return true;
    }
    default: break;
  }
  err = std::string("can't turn a ") + luaL_typename(L, idx) + " into JSON";
  return false;
}

bool validId(const std::string& id) {
  if (id.empty() || id.size() > 32) return false;
  for (char c : id)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
  return true;
}

std::string fieldString(lua_State* L, int t, const char* key, const char* fallback) {
  lua_getfield(L, t, key);
  std::string s = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : fallback;
  lua_pop(L, 1);
  return s;
}

struct InspectArgs {
  ScriptInfo info;
  std::string err;
  bool ok = false;
};

// The checks after the script ran, inside a pcall: reading its tables can
// run its metamethods, which may error or loop.
int inspectBody(lua_State* L) {
  InspectArgs& a = *static_cast<InspectArgs*>(lua_touserdata(L, 1));
  lua_getfield(L, LUA_REGISTRYINDEX, kWidgetKey);
  if (!lua_istable(L, -1)) {
    a.err = "the script has no widget{...} declaration";
    return 0;
  }
  const int t = lua_gettop(L);
  ScriptInfo& info = a.info;
  info.id = fieldString(L, t, "id", "");
  if (!validId(info.id)) {
    a.err = "widget id must be 1-32 of a-z, 0-9, _ and -";
    return 0;
  }
  info.name = fieldString(L, t, "name", info.id.c_str());
  info.description = fieldString(L, t, "description", "");

  lua_getfield(L, t, "sizes");
  if (lua_istable(L, -1)) {
    info.sizes = 0;
    for (lua_Integer i = 1; lua_rawgeti(L, -1, i) != LUA_TNIL; ++i) {
      philo::Size s;
      if (!lua_isstring(L, -1) || !philo::sizeFromName(lua_tostring(L, -1), s)) {
        a.err = "sizes are full, half, quarter and eighth";
        return 0;
      }
      info.sizes |= philo::sizeBit(s);
      lua_pop(L, 1);
    }
    lua_pop(L, 1);
    if (!info.sizes) {
      a.err = "sizes is empty";
      return 0;
    }
  } else if (!lua_isnil(L, -1)) {
    a.err = "sizes must be a list like {\"quarter\", \"half\"}";
    return 0;
  }
  lua_pop(L, 1);

  lua_getfield(L, t, "options");
  if (!lua_isnil(L, -1)) {
    JsonDocument d;
    if (!toJson(L, -1, d.to<JsonVariant>(), a.err)) {
      a.err = "options: " + a.err;
      return 0;
    }
    if (!d.is<JsonArray>()) {
      a.err = "options must be a list";
      return 0;
    }
    for (JsonObjectConst f : d.as<JsonArrayConst>())
      if (!f["key"].is<const char*>()) {
        a.err = "every option needs a key";
        return 0;
      }
    info.options.clear();
    serializeJson(d, info.options);
  }
  lua_pop(L, 1);

  const philo::WidgetType type{info.id.c_str(), info.name.c_str(), "", info.sizes, info.options.c_str()};
  if (!philo::checkOptions(type, philo::mergedOptions(type, "{}"), a.err)) {
    a.err = "option defaults: " + a.err;
    return 0;
  }
  lua_getglobal(L, "create");
  if (!lua_isfunction(L, -1)) {
    a.err = "the script has no create(w) function";
    return 0;
  }
  a.ok = true;
  return 0;
}

}  // namespace

void setLog(Log log) { logFn = log ? log : defaultLog; }

Vm::Vm(const Limits& limits, Clock clock, Realloc mem) : limits_(limits), clock_(clock), mem_(mem) {
  L_ = lua_newstate(alloc, this);
  if (!L_) return;
  *static_cast<Vm**>(lua_getextraspace(L_)) = this;
  lua_sethook(L_, hook, LUA_MASKCOUNT, kHookEvery);
  lua_pushcfunction(L_, openSandbox);
  if (lua_pcall(L_, 0, 0, 0) != LUA_OK) {
    lua_close(L_);
    L_ = nullptr;
  }
}

Vm::~Vm() {
  if (L_) lua_close(L_);
}

Vm* Vm::of(lua_State* L) { return *static_cast<Vm**>(lua_getextraspace(L)); }

void* Vm::alloc(void* ud, void* p, size_t osize, size_t nsize) {
  Vm* vm = static_cast<Vm*>(ud);
  const size_t old = p ? osize : 0;
  if (nsize == 0) {
    if (vm->mem_) vm->mem_(p, 0);
    else free(p);
    vm->used_ -= old;
    return nullptr;
  }
  if (nsize > old && vm->used_ - old + nsize > vm->limits_.memBytes) return nullptr;
  void* q = vm->mem_ ? vm->mem_(p, nsize) : realloc(p, nsize);
  if (q) vm->used_ = vm->used_ - old + nsize;
  return q;
}

void Vm::hook(lua_State* L, lua_Debug*) {
  Vm* vm = of(L);
  if (vm->depth_ > 0 && vm->clock_() - vm->started_ > vm->limits_.budgetMs) {
    // From now on every instruction errors, so a pcall can't swallow it.
    lua_sethook(L, hook, LUA_MASKCOUNT, 1);
    luaL_error(L, "too slow (over %d ms)", int(vm->limits_.budgetMs));
  }
}

void Vm::checkBudget(lua_State* L) {
  if (++steps_ % 1024 == 0 && depth_ > 0 && clock_() - started_ > limits_.budgetMs) {
    lua_sethook(L, hook, LUA_MASKCOUNT, 1);
    luaL_error(L, "too slow (over %d ms)", int(limits_.budgetMs));
  }
}

bool Vm::run(std::string_view src, const char* chunkName, std::string& err) {
  if (!L_) {
    err = "out of memory";
    return false;
  }
  if (luaL_loadbufferx(L_, src.data(), src.size(), chunkName, "t") != LUA_OK) {
    err = lua_tostring(L_, -1) ? lua_tostring(L_, -1) : "can't load";
    lua_pop(L_, 1);
    return false;
  }
  return call(0, 0, err);
}

bool Vm::call(int nargs, int nresults, std::string& err) {
  if (depth_++ == 0) started_ = clock_();
  const int rc = lua_pcall(L_, nargs, nresults, 0);
  if (--depth_ == 0) lua_sethook(L_, hook, LUA_MASKCOUNT, kHookEvery);
  if (rc == LUA_OK) return true;
  const char* m = lua_tostring(L_, -1);
  err = m ? m : rc == LUA_ERRMEM ? "not enough memory" : "error";
  lua_pop(L_, 1);
  return false;
}

void pushJson(lua_State* L, JsonVariantConst v) {
  luaL_checkstack(L, 3, "JSON nested too deep");
  if (v.is<JsonObjectConst>()) {
    JsonObjectConst o = v.as<JsonObjectConst>();
    lua_createtable(L, 0, int(o.size()));
    for (JsonPairConst kv : o) {
      lua_pushlstring(L, kv.key().c_str(), kv.key().size());
      pushJson(L, kv.value());
      lua_rawset(L, -3);
    }
  } else if (v.is<JsonArrayConst>()) {
    JsonArrayConst a = v.as<JsonArrayConst>();
    lua_createtable(L, int(a.size()), 0);
    lua_Integer i = 0;
    for (JsonVariantConst e : a) {
      pushJson(L, e);
      lua_rawseti(L, -2, ++i);
    }
  } else if (v.is<const char*>()) {
    JsonString s = v.as<JsonString>();
    lua_pushlstring(L, s.c_str(), s.size());
  } else if (v.is<bool>()) {
    lua_pushboolean(L, v.as<bool>());
  } else if (v.is<long long>()) {
    lua_pushinteger(L, lua_Integer(v.as<long long>()));
  } else if (v.is<double>()) {
    lua_pushnumber(L, v.as<double>());
  } else {
    lua_pushlightuserdata(L, nullptr);  // json.null
  }
}

bool toJson(lua_State* L, int idx, JsonVariant out, std::string& err) {
  return toJsonAt(L, lua_absindex(L, idx), out, err, 0);
}

bool inspect(std::string_view src, Clock clock, ScriptInfo& out, std::string& err, Realloc mem) {
  if (src.size() > kMaxScriptBytes) {
    err = "script is over " + std::to_string(kMaxScriptBytes / 1024) + " KB";
    return false;
  }
  Vm vm({}, clock, mem);
  if (!vm.run(src, "=widget", err)) return false;
  InspectArgs a;
  lua_State* L = vm.L();
  lua_pushcfunction(L, inspectBody);
  lua_pushlightuserdata(L, &a);
  if (!vm.call(1, 0, err)) return false;
  if (!a.ok) {
    err = a.err;
    return false;
  }
  out = std::move(a.info);
  return true;
}

}  // namespace luaw

void luaw_matchStep(lua_State* L) { luaw::Vm::of(L)->checkBudget(L); }
