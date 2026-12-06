// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>

#include <string>
#include <vector>

#include "luaw.h"
#include "widget_types.h"

using namespace luaw;

void setUp() {}
void tearDown() {}

namespace {

uint32_t fakeMs = 0;
uint32_t fakeClock() { return fakeMs += 1; }  // every look at the clock costs 1 ms

std::vector<std::string> logged;
void capture(const char* line) { logged.push_back(line); }

std::string global(Vm& vm, const char* name) {
  lua_getglobal(vm.L(), name);
  std::string s = lua_tostring(vm.L(), -1) ? lua_tostring(vm.L(), -1) : "(nil)";
  lua_pop(vm.L(), 1);
  return s;
}

const char* kGood = R"(
widget {
  id = "hello", name = "Hello", description = "Says hello",
  sizes = {"quarter", "half"},
  options = { {key = "who", label = "Who", type = "text", default = "world"} },
}
function create(w) return function() end end
)";

}  // namespace

void test_sandbox_leaves_out_unsafe_parts() {
  Vm vm({}, fakeClock);
  TEST_ASSERT_TRUE(vm.ok());
  std::string err;
  TEST_ASSERT_TRUE(vm.run(R"(
    r = table.concat({type(io), type(require), type(dofile), type(load), type(os.execute),
                      type(os.time), type(string.dump), type(debug)}, ",")
  )", "t", err));
  TEST_ASSERT_EQUAL_STRING("nil,nil,nil,nil,nil,function,nil,nil", global(vm, "r").c_str());
  setLog(capture);
  logged.clear();
  TEST_ASSERT_TRUE(vm.run("print('hi', 2, nil)", "t", err));
  setLog(nullptr);
  TEST_ASSERT_EQUAL(1, int(logged.size()));
  TEST_ASSERT_EQUAL_STRING("hi\t2\tnil", logged[0].c_str());
}

void test_runaway_loop_and_memory_are_errors() {
  Vm vm({256 * 1024, 50}, fakeClock);
  std::string err;
  TEST_ASSERT_FALSE(vm.run("while true do end", "t", err));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, err.find("too slow"));
  // pcall can't swallow the budget either.
  TEST_ASSERT_FALSE(vm.run("while true do pcall(function() while true do end end) end", "t", err));
  TEST_ASSERT_FALSE(vm.run("local t = {} for i = 1, 1e7 do t[i] = ('x'):rep(100) .. i end", "t", err));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, err.find("memory"));
  // Still usable afterwards.
  TEST_ASSERT_TRUE(vm.run("ok = 1 + 1", "t", err));
  TEST_ASSERT_EQUAL_STRING("2", global(vm, "ok").c_str());
  TEST_ASSERT_FALSE(vm.run("\x1bLua", "t", err));  // bytecode refused
  // Pattern backtracking runs in C, out of the count hook's reach.
  TEST_ASSERT_FALSE(vm.run("string.find(('a'):rep(20000), '.-.-.-.-.-.-b')", "t", err));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, err.find("too slow"));
  // Finalizers run with hooks off.
  TEST_ASSERT_FALSE(vm.run("setmetatable({}, {__gc = function() while true do end end})", "t", err));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, err.find("__gc"));
  TEST_ASSERT_TRUE(vm.run("ok = getmetatable(setmetatable({}, {__index = {}})) ~= nil", "t", err));
}

void test_json_round_trip() {
  Vm vm({}, fakeClock);
  std::string err;
  TEST_ASSERT_TRUE_MESSAGE(vm.run(R"(
    local t = json.decode('{"a":[1,null,3],"b":{"c":"d"},"e":true,"f":1.5}')
    n = #t.a
    isnull = t.a[2] == json.null
    c = t.b.c
    out = json.encode({list = {1, 2, json.null}, empty = {}})
    bad, why = json.decode('{oops')
  )", "t", err), err.c_str());
  TEST_ASSERT_EQUAL_STRING("3", global(vm, "n").c_str());
  TEST_ASSERT_EQUAL_STRING("d", global(vm, "c").c_str());
  lua_getglobal(vm.L(), "isnull");
  TEST_ASSERT_TRUE(lua_toboolean(vm.L(), -1));
  lua_pop(vm.L(), 1);
  const std::string out = global(vm, "out");
  TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find(R"("list":[1,2,null])"));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find(R"("empty":[])"));
  TEST_ASSERT_EQUAL_STRING("not valid JSON", global(vm, "why").c_str());
  TEST_ASSERT_FALSE(vm.run("json.encode({[1] = 1, x = 2})", "t", err));
  TEST_ASSERT_FALSE(vm.run("json.encode({f = print})", "t", err));
}

void test_inspect_reads_the_declaration() {
  ScriptInfo info;
  std::string err;
  TEST_ASSERT_TRUE_MESSAGE(inspect(kGood, fakeClock, info, err), err.c_str());
  TEST_ASSERT_EQUAL_STRING("hello", info.id.c_str());
  TEST_ASSERT_EQUAL_STRING("Says hello", info.description.c_str());
  TEST_ASSERT_EQUAL(philo::sizeBit(philo::Size::Quarter) | philo::sizeBit(philo::Size::Half), info.sizes);
  // Lua tables have no order, so the fields may come in any order.
  TEST_ASSERT_EQUAL_STRING(R"({"who":"world"})",
                           philo::mergedOptions({"hello", "", "", info.sizes, info.options.c_str()}, "").c_str());

  TEST_ASSERT_FALSE(inspect("function create() end", fakeClock, info, err));
  TEST_ASSERT_FALSE(inspect("widget{id='Bad Id'} function create() end", fakeClock, info, err));
  TEST_ASSERT_FALSE(inspect("widget{id='x', sizes={'huge'}} function create() end", fakeClock, info, err));
  TEST_ASSERT_FALSE(inspect("widget{id='x'}", fakeClock, info, err));
  TEST_ASSERT_EQUAL_STRING("the script has no create(w) function", err.c_str());
  TEST_ASSERT_FALSE(inspect("widget{id='x', options={{key='n', type='number', max=3, default=9}}} "
                            "function create() end",
                            fakeClock, info, err));
  TEST_ASSERT_FALSE(inspect("widget{id='x'} function create() end syntax error here", fakeClock, info, err));
  // Its metamethods run protected: errors and loops are reported, not fatal.
  TEST_ASSERT_FALSE(inspect("widget(setmetatable({}, {__index = function() error('boom') end})) "
                            "function create() end",
                            fakeClock, info, err));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, err.find("boom"));
  TEST_ASSERT_FALSE(inspect("widget(setmetatable({}, {__index = function() while true do end end})) "
                            "function create() end",
                            fakeClock, info, err));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, err.find("too slow"));
  TEST_ASSERT_TRUE(inspect("widget{id='x'} function create() end", fakeClock, info, err));
  TEST_ASSERT_EQUAL(philo::kAllSizes, info.sizes);
  TEST_ASSERT_EQUAL_STRING("x", info.name.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_sandbox_leaves_out_unsafe_parts);
  RUN_TEST(test_runaway_loop_and_memory_are_errors);
  RUN_TEST(test_json_round_trip);
  RUN_TEST(test_inspect_reads_the_declaration);
  return UNITY_END();
}
