// SPDX-License-Identifier: GPL-3.0-or-later
#include "scripts.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>

#include <map>
#include <memory>

#include "luaw.h"
#include "ui/ui.h"
#include "widget_types.h"
#include "widgets/widget.h"

namespace scripts {
namespace {

constexpr const char* kDir = "/widgets";
bool mounted = false;

// Registered types point into these, so they live until replaced.
std::map<std::string, std::unique_ptr<luaw::ScriptInfo>> registered;
std::vector<Info> broken;  // files found at boot that didn't load

bool safeId(const std::string& id) {
  if (id.empty() || id.size() > 32) return false;
  for (char c : id)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
  return true;
}

std::string pathOf(const std::string& id) { return std::string(kDir) + "/" + id + ".lua"; }

bool readFile(const std::string& path, std::string& out) {
  File f = LittleFS.open(path.c_str(), "r");
  if (!f || f.isDirectory()) return false;
  const size_t n = f.size();
  if (n > luaw::kMaxScriptBytes) return false;
  out.resize(n);
  const bool ok = f.read(reinterpret_cast<uint8_t*>(&out[0]), n) == n;
  f.close();
  return ok;
}

void install(luaw::ScriptInfo info) {
  auto p = std::make_unique<luaw::ScriptInfo>(std::move(info));
  philo::registerWidgetType({p->id.c_str(), p->name.c_str(), p->description.c_str(), p->sizes, p->options.c_str()});
  const std::string id = p->id;
  registered[id] = std::move(p);  // the old strings go once the registry points at the new ones
}

void logLine(const char* line) { Serial.printf("[lua] %s\n", line); }

}  // namespace

void* luaRealloc(void* p, size_t n) {
  if (n == 0) {
    heap_caps_free(p);
    return nullptr;
  }
  return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

uint32_t luaClock() { return millis(); }

void begin() {
  luaw::setLog(logLine);
  mounted = LittleFS.begin(true, "/littlefs", 5, "spiffs");
  if (!mounted) {
    Serial.println("[scripts] no file system");
    return;
  }
  if (!LittleFS.exists(kDir)) LittleFS.mkdir(kDir);
  File dir = LittleFS.open(kDir);
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    std::string name = f.name();
    f.close();
    if (name.size() < 5 || name.compare(name.size() - 4, 4, ".lua") != 0) continue;
    std::string src, err;
    luaw::ScriptInfo info;
    const std::string id = name.substr(0, name.size() - 4);
    if (!readFile(std::string(kDir) + "/" + name, src)) err = "can't read it";
    else if (!luaw::inspect(src, luaClock, info, err, luaRealloc)) {
    } else if (info.id != id) err = "its widget id is " + info.id;
    else if (widgets::builtin(id)) err = "a built-in widget has that id";
    if (err.empty()) {
      install(std::move(info));
      Serial.printf("[scripts] %s\n", id.c_str());
    } else {
      broken.push_back({id, id, src.size(), err});
      Serial.printf("[scripts] %s: %s\n", id.c_str(), err.c_str());
    }
  }
}

bool has(const std::string& id) { return registered.count(id) != 0; }

std::vector<Info> list() {
  std::vector<Info> out;
  for (auto& [id, info] : registered) {
    Info i{id, info->name, 0, ""};
    File f = LittleFS.open(pathOf(id).c_str(), "r");
    if (f) i.bytes = f.size();
    out.push_back(i);
  }
  for (const Info& b : broken)
    if (!has(b.id)) out.push_back(b);
  return out;
}

bool source(const std::string& id, std::string& out) {
  return mounted && safeId(id) && readFile(pathOf(id), out);
}

bool save(const std::string& src, std::string& id, std::string& err) {
  if (!mounted) {
    err = "The file system isn't working";
    return false;
  }
  luaw::ScriptInfo info;
  if (!luaw::inspect(src, luaClock, info, err, luaRealloc)) return false;
  if (widgets::builtin(info.id)) {
    err = "\"" + info.id + "\" is a built-in widget; pick another id";
    return false;
  }
  File f = LittleFS.open(pathOf(info.id).c_str(), "w");
  if (!f || f.write(reinterpret_cast<const uint8_t*>(src.data()), src.size()) != src.size()) {
    err = "Couldn't write it (flash full?)";
    return false;
  }
  f.close();
  id = info.id;
  for (auto it = broken.begin(); it != broken.end();)
    it = it->id == id ? broken.erase(it) : it + 1;
  install(std::move(info));
  ui::configChanged(true);
  return true;
}

bool remove(const std::string& id) {
  if (!mounted || !safeId(id)) return false;
  const bool removed = LittleFS.remove(pathOf(id).c_str());
  for (auto it = broken.begin(); it != broken.end();)
    it = it->id == id ? broken.erase(it) : it + 1;
  if (has(id)) {
    philo::unregisterWidgetType(id);
    registered.erase(id);
    ui::configChanged(true);
  }
  return removed;
}

}  // namespace scripts
