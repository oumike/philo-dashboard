// SPDX-License-Identifier: GPL-3.0-or-later
#include "web.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebServer.h>
#include <esp_heap_caps.h>

#include "app.h"
#include "background.h"
#include "backup.h"
#include "backup_store.h"
#include "board.h"
#include "calendars.h"
#include "display.h"
#include "layout.h"
#include "moshi.h"
#include "net.h"
#include "ota.h"
#include "scripts.h"
#include "store.h"
#include "ui/ui.h"
#include "widget_types.h"
#include "web_page.h"

namespace web {
namespace {

WebServer server(80);

constexpr uint32_t kPairStartGapMs = 3000;
// Each request gets a new code, so wrong guesses are capped across requests
// too. Past this, only Allow on the device pairs (until a pairing succeeds).
constexpr int kMaxWrongCodes = 15;
uint32_t lastPairStart = 0;
bool pairStarted = false;
int wrongCodes = 0;

void sendJson(int code, const JsonDocument& d) {
  std::string out;
  serializeJson(d, out);
  server.send(code, "application/json", out.c_str());
}

void sendError(int code, const std::string& msg) {
  JsonDocument d;
  d["error"] = msg;
  sendJson(code, d);
}

void sendOk() { server.send(200, "application/json", "{\"ok\":true}"); }

std::string bearer() {
  String h = server.header("Authorization");
  if (!h.startsWith("Bearer ")) return "";
  return std::string(h.c_str() + 7);
}

bool authed() {
  if (app::pairing().valid(bearer(), millis())) return true;
  sendError(401, "Not paired");
  return false;
}

std::string body() { return server.arg("plain").c_str(); }

bool parse(JsonDocument& d) {
  if (deserializeJson(d, server.arg("plain")) != DeserializationError::Ok) {
    sendError(400, "Not valid JSON");
    return false;
  }
  return true;
}

void sendResult(const backupstore::Result& r) {
  JsonDocument d;
  d["ok"] = r.ok;
  d["message"] = r.message;
  sendJson(r.ok ? 200 : 400, d);
}

// ---- pairing ----

void pairStart() {
  const uint32_t now = millis();
  if (pairStarted && now - lastPairStart < kPairStartGapMs) {
    sendError(429, "Slow down a moment");
    return;
  }
  pairStarted = true;
  lastPairStart = now;
  JsonDocument d;
  d["id"] = app::pairing().start(server.client().remoteIP().toString().c_str(), now);
  d["codeAllowed"] = wrongCodes < kMaxWrongCodes;
  sendJson(200, d);
}

void pairPoll() {
  std::string token;
  const auto s = app::pairing().poll(server.arg("id").c_str(), millis(), token);
  static const char* const names[] = {"unknown", "pending", "approved", "denied", "expired"};
  JsonDocument d;
  d["state"] = names[int(s)];
  if (!token.empty()) {
    d["token"] = token;
    wrongCodes = 0;
  }
  sendJson(200, d);
}

void pairCode() {
  JsonDocument in;
  if (!parse(in)) return;
  if (wrongCodes >= kMaxWrongCodes) {
    sendError(429, "Too many wrong codes. Tap Allow on the device instead.");
    return;
  }
  std::string token;
  int left = 0;
  const auto r = app::pairing().submit(in["id"] | "", in["code"] | "", millis(), token, left);
  JsonDocument d;
  switch (r) {
    case philo::Pairing::CodeResult::Ok:
      wrongCodes = 0;
      d["token"] = token;
      sendJson(200, d);
      return;
    case philo::Pairing::CodeResult::Wrong:
      ++wrongCodes;
      d["error"] = "Wrong code";
      d["attemptsLeft"] = left;
      sendJson(403, d);
      return;
    case philo::Pairing::CodeResult::Locked:
      ++wrongCodes;
      sendError(403, "Too many tries. Start again.");
      return;
    default:
      sendError(404, "That request expired. Start again.");
  }
}

void logout() {
  app::pairing().revoke(bearer());
  sendOk();
}

// ---- config ----

void sendConfig() {
  server.send(200, "application/json", philo::toJson(app::cfg(), false).c_str());
}

void getConfig() {
  if (authed()) sendConfig();
}

void postConfig() {
  if (!authed()) return;
  philo::Config c = app::cfg();
  std::string err, b = body();
  const bool ok = philo::fromJson(b, c, err);
  store::wipe(b);
  if (!ok) {
    sendError(400, err);
    return;
  }
  app::apply(c);
  sendConfig();
}

void layoutJson(JsonArray out, const std::vector<philo::LayoutPage>& pages,
                const std::vector<philo::PageCfg>& src, bool portrait) {
  for (const auto& lp : pages) {
    JsonObject p = out.add<JsonObject>();
    p["page"] = lp.srcPage;
    JsonArray items = p["items"].to<JsonArray>();
    for (const auto& it : lp.items) {
      const philo::Rect r = philo::gridCells(it, portrait);
      JsonObject o = items.add<JsonObject>();
      o["index"] = it.src;
      o["type"] = src[lp.srcPage].widgets[it.src].type;
      o["size"] = philo::sizeName(it.size);
      o["at"] = it.at();
      o["x"] = r.x;
      o["y"] = r.y;
      o["w"] = r.w;
      o["h"] = r.h;
    }
  }
}

// The device's own packing for both orientations, so the page needn't copy it.
void preview() {
  if (!authed()) return;
  philo::Config c = app::cfg();
  std::string err;
  if (!philo::fromJson(body(), c, err)) {
    sendError(400, err);
    return;
  }
  const auto pages = philo::pack(c.pages);
  JsonDocument d;
  layoutJson(d["landscape"].to<JsonArray>(), pages, c.pages, false);
  layoutJson(d["portrait"].to<JsonArray>(), pages, c.pages, true);
  sendJson(200, d);
}

void widgets() {
  if (!authed()) return;
  JsonDocument d;
  JsonArray types = d["types"].to<JsonArray>();
  for (const philo::WidgetType& w : philo::widgetTypes()) {
    JsonObject t = types.add<JsonObject>();
    t["id"] = w.id;
    t["name"] = w.name;
    t["description"] = w.description;
    JsonArray sz = t["sizes"].to<JsonArray>();
    for (philo::Size s : {philo::Size::Full, philo::Size::Half, philo::Size::Quarter, philo::Size::Eighth})
      if (philo::sizeAllowed(w, s)) sz.add(philo::sizeName(s));
    t["options"] = serialized(w.options);
    if (scripts::has(w.id)) t["script"] = true;
  }
  JsonArray sizes = d["sizes"].to<JsonArray>();
  for (philo::Size s : {philo::Size::Full, philo::Size::Half, philo::Size::Quarter, philo::Size::Eighth})
    sizes.add(philo::sizeName(s));
  sendJson(200, d);
}

void status() {
  if (!authed()) return;
  JsonDocument d;
  d["board"] = board::name();
  d["version"] = PHILO_VERSION;
  d["uptime"] = millis() / 1000;
  d["heap"] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  d["psram"] = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  d["rotation"] = display::rotation();
  d["timeSet"] = net::timeSet();
  JsonObject w = d["wifi"].to<JsonObject>();
  w["ssid"] = net::ssid();
  w["connected"] = net::connected();
  w["ip"] = net::ip();
  w["rssi"] = net::rssi();
  w["error"] = net::error();
  JsonObject ap = d["ap"].to<JsonObject>();
  ap["up"] = net::apUp();
  ap["ssid"] = net::apSsid();
  sendJson(200, d);
}

void wifiScan() {
  if (!authed()) return;
  if (server.hasArg("start")) net::startScan();
  JsonDocument d;
  std::vector<net::Network> found;
  if (server.hasArg("start")) {
    net::startScan();
    d["scanning"] = true;
  } else if (!net::scanResults(found)) {
    d["scanning"] = true;
  } else {
    d["scanning"] = false;
    JsonArray a = d["networks"].to<JsonArray>();
    for (const auto& n : found) {
      JsonObject o = a.add<JsonObject>();
      o["ssid"] = n.ssid;
      o["rssi"] = n.rssi;
      o["secure"] = n.secure;
    }
  }
  sendJson(200, d);
}

void reboot() {
  if (!authed()) return;
  sendOk();
  app::restartSoon(1000);
}

// ---- firmware updates (ota.h) ----

void otaStatus() {
  if (!authed()) return;
  const ota::Status st = ota::status();
  JsonDocument d;
  d["version"] = PHILO_VERSION;
  d["state"] = ota::stateName(st.state);
  d["latest"] = st.latest;
  d["error"] = st.error;
  d["percent"] = ota::percent(st);
  d["supported"] = st.supported;
  d["online"] = net::connected();
  d["autoUpdate"] = app::cfg().autoUpdate;
  sendJson(200, d);
}

void otaCheck() {
  if (!authed()) return;
  if (ota::startCheck())
    sendOk();
  else
    sendError(409, net::connected() ? "Busy, or updates are not possible on this device" : "Not on Wi-Fi");
}

void otaInstall() {
  if (!authed()) return;
  if (ota::startInstall())
    sendOk();
  else
    sendError(409, "Check for an update first");
}

// ---- backups ----

void downloadBackup() {
  if (!authed()) return;
  std::string json, name;
  backupstore::current(json, name);
  server.sendHeader("Content-Disposition", ("attachment; filename=\"" + name + "\"").c_str());
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json.c_str());
  store::wipe(json);
}

void restoreUpload() {
  if (!authed()) return;
  std::string b = body();
  if (b.size() > philo::kMaxBackupBytes) {
    sendError(413, "That file is too big to be a backup");
    return;
  }
  sendResult(backupstore::applyAndRestart(b));
  store::wipe(b);
}

void sdList() {
  if (!authed()) return;
  std::vector<backupstore::FileInfo> files;
  const backupstore::Result r = backupstore::listSd(files);
  JsonDocument d;
  d["ok"] = r.ok;
  if (!r.ok) d["message"] = r.message;
  JsonArray a = d["files"].to<JsonArray>();
  for (const auto& f : files) {
    JsonObject o = a.add<JsonObject>();
    o["name"] = f.name;
    o["size"] = f.size;
  }
  sendJson(200, d);
}

void sdSave() {
  if (authed()) sendResult(backupstore::saveToSd());
}

std::string nameArg() {
  JsonDocument d;
  if (server.hasArg("name")) return server.arg("name").c_str();
  if (deserializeJson(d, server.arg("plain")) != DeserializationError::Ok) return "";
  return d["name"] | "";
}

void sdRestore() {
  if (!authed()) return;
  std::string json;
  backupstore::Result r = backupstore::readSd(nameArg(), json);
  if (r.ok) r = backupstore::applyAndRestart(json);
  store::wipe(json);
  sendResult(r);
}

void sdDownload() {
  if (!authed()) return;
  const std::string name = nameArg();
  std::string json;
  const backupstore::Result r = backupstore::readSd(name, json);
  if (!r.ok) {
    sendResult(r);
    return;
  }
  server.sendHeader("Content-Disposition", ("attachment; filename=\"" + name + "\"").c_str());
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json.c_str());
  store::wipe(json);
}

void sdDelete() {
  if (authed()) sendResult(backupstore::deleteSd(nameArg()));
}

// ---- Lua widget scripts ----

std::string idArg() {
  JsonDocument d;
  if (server.hasArg("id")) return server.arg("id").c_str();
  if (deserializeJson(d, server.arg("plain")) != DeserializationError::Ok) return "";
  return d["id"] | "";
}

void luaList() {
  if (!authed()) return;
  JsonDocument d;
  JsonArray a = d["scripts"].to<JsonArray>();
  for (const scripts::Info& i : scripts::list()) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = i.id;
    o["name"] = i.name;
    o["bytes"] = i.bytes;
    if (!i.error.empty()) o["error"] = i.error;
  }
  sendJson(200, d);
}

void luaSource() {
  if (!authed()) return;
  std::string src;
  if (!scripts::source(idArg(), src)) {
    sendError(404, "No such script");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", src.c_str());
}

void luaSave() {
  if (!authed()) return;
  std::string id, err;
  if (!scripts::save(body(), id, err)) {
    sendError(400, err);
    return;
  }
  JsonDocument d;
  d["ok"] = true;
  d["id"] = id;
  sendJson(200, d);
}

void luaDelete() {
  if (!authed()) return;
  if (scripts::remove(idArg())) sendOk();
  else sendError(404, "No such script");
}

// ---- calendar accounts ----

void calList() {
  if (!authed()) return;
  JsonDocument d;
  calendars::toJson(d["accounts"].to<JsonArray>());
  d["builtIn"]["google"] = calendars::hasBuiltIn("google");
  d["builtIn"]["microsoft"] = calendars::hasBuiltIn("microsoft");
  sendJson(200, d);
}

void calSave() {
  if (!authed()) return;
  JsonDocument d;
  if (!parse(d)) return;
  std::string id, err;
  if (!calendars::save(d.as<JsonObjectConst>(), id, err)) {
    sendError(400, err);
    return;
  }
  JsonDocument r;
  r["ok"] = true;
  r["id"] = id;
  sendJson(200, r);
}

void calDelete() {
  if (!authed()) return;
  if (calendars::remove(idArg())) sendOk();
  else sendError(404, "No such account");
}

void calSignIn() {
  if (!authed()) return;
  JsonDocument d;
  if (!parse(d)) return;
  std::string url, err;
  if (!calendars::startSignIn(d["id"] | "", d["origin"] | "", url, err)) {
    sendError(400, err);
    return;
  }
  JsonDocument r;
  r["ok"] = true;
  if (!url.empty()) r["url"] = url;
  sendJson(200, r);
}

// Where Google's relay page (site/oauth.html) sends the browser. No token:
// the sign-in's random state is what ties the reply to it.
void calGoogleReturn() {
  std::string err;
  const bool ok = calendars::finishGoogleReturn(server.arg("state").c_str(), server.arg("code").c_str(),
                                                server.arg("error").c_str(), err);
  std::string html =
      "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
      "<title>Philo</title><body style='font:18px system-ui;margin:3em auto;max-width:30em;padding:0 1em'><h2>";
  if (ok) {
    html += "Google sign-in received</h2><p>Philo is finishing it now. Go back to the Philo tab, or close this one.";
  } else {
    html += "Google sign-in did not finish</h2><p>";
    for (char c : err) html += c == '<' ? std::string("&lt;") : c == '&' ? std::string("&amp;") : std::string(1, c);
  }
  html += "</p><p><a href='/'>Open the Philo web page</a></p>";
  server.sendHeader("Cache-Control", "no-store");
  server.send(ok ? 200 : 400, "text/html", html.c_str());
}

void calGoogle() {
  if (!authed()) return;
  JsonDocument d;
  if (!parse(d)) return;
  std::string err;
  if (!calendars::finishGoogle(d["id"] | "", d["address"] | "", err)) sendError(400, err);
  else sendOk();
}

void calSignInStatus() {
  if (!authed()) return;
  JsonDocument d;
  calendars::signInJson(idArg(), d.to<JsonObject>());
  sendJson(200, d);
}

void calCalendars() {
  if (!authed()) return;
  std::string err;
  if (server.method() == HTTP_POST && !calendars::startList(idArg(), err)) {
    sendError(400, err);
    return;
  }
  JsonDocument d;
  calendars::listJson(idArg(), d.to<JsonObject>());
  sendJson(200, d);
}

// ---- moshi-hook hosts ----

void moshiList() {
  if (!authed()) return;
  JsonDocument d;
  moshi::toJson(d.to<JsonObject>());
  sendJson(200, d);
}

void moshiSave() {
  if (!authed()) return;
  JsonDocument d;
  if (!parse(d)) return;
  std::string id, err;
  if (!moshi::save(d.as<JsonObjectConst>(), id, err)) {
    sendError(400, err);
    return;
  }
  JsonDocument r;
  r["ok"] = true;
  r["id"] = id;
  sendJson(200, r);
}

void moshiDelete() {
  if (!authed()) return;
  if (moshi::remove(idArg())) sendOk();
  else sendError(404, "No such host");
}

void moshiTrust() {
  if (!authed()) return;
  std::string err;
  if (moshi::trust(idArg(), err)) sendOk();
  else sendError(400, err);
}

void moshiForget() {
  if (!authed()) return;
  if (moshi::forget(idArg())) sendOk();
  else sendError(404, "No such host");
}

// ---- page and captive portal ----

// ---- background picture ----

bool bgUploadAuthed = false;

void bgUpload() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    bgUploadAuthed = app::pairing().valid(bearer(), millis());
    if (bgUploadAuthed) background::beginUpload(u.name.c_str());
  } else if (!bgUploadAuthed) {
    return;
  } else if (u.status == UPLOAD_FILE_WRITE) {
    background::writeUpload(u.buf, u.currentSize);
  } else if (u.status == UPLOAD_FILE_END) {
    background::endFile();
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    background::abortUpload();
  }
}

void bgUploaded() {
  bgUploadAuthed = false;
  if (!authed()) {
    background::abortUpload();
    return;
  }
  std::string err;
  if (!background::finishUpload(err)) {
    sendError(400, err);
    return;
  }
  ui::configChanged(true);
  sendOk();
}

void bgGet() {
  if (!authed()) return;
  if (!server.hasArg("o")) {
    JsonDocument d;
    d["has"] = background::has();
    sendJson(200, d);
    return;
  }
  std::string jpeg;
  if (!background::read(server.arg("o") == "portrait", jpeg)) {
    sendError(404, "No picture");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "image/jpeg", jpeg.data(), jpeg.size());
}

void bgDelete() {
  if (!authed()) return;
  background::remove();
  ui::configChanged(true);
  sendOk();
}

void page() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", kWebPage);
}

void notFound() {
  // On the setup hotspot, send phones' connectivity checks to the page.
  if (net::apUp() && server.header("Host") != net::kApIp) {
    server.sendHeader("Location", String("http://") + net::kApIp + "/");
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "Not found");
}

}  // namespace

void begin() {
  static const char* headers[] = {"Authorization", "Host"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, page);
  server.on("/api/pair/start", HTTP_POST, pairStart);
  server.on("/api/pair/poll", HTTP_GET, pairPoll);
  server.on("/api/pair/code", HTTP_POST, pairCode);
  server.on("/api/logout", HTTP_POST, logout);
  server.on("/api/config", HTTP_GET, getConfig);
  server.on("/api/config", HTTP_POST, postConfig);
  server.on("/api/preview", HTTP_POST, preview);
  server.on("/api/widgets", HTTP_GET, widgets);
  server.on("/api/status", HTTP_GET, status);
  server.on("/api/wifi/scan", HTTP_GET, wifiScan);
  server.on("/api/reboot", HTTP_POST, reboot);
  server.on("/api/ota", HTTP_GET, otaStatus);
  server.on("/api/ota/check", HTTP_POST, otaCheck);
  server.on("/api/ota/install", HTTP_POST, otaInstall);
  server.on("/api/backup", HTTP_GET, downloadBackup);
  server.on("/api/restore", HTTP_POST, restoreUpload);
  server.on("/api/backup/sd", HTTP_GET, sdList);
  server.on("/api/backup/sd", HTTP_POST, sdSave);
  server.on("/api/backup/sd/restore", HTTP_POST, sdRestore);
  server.on("/api/backup/sd/download", HTTP_GET, sdDownload);
  server.on("/api/backup/sd/delete", HTTP_POST, sdDelete);
  server.on("/api/lua", HTTP_GET, luaList);
  server.on("/api/lua", HTTP_POST, luaSave);
  server.on("/api/lua/source", HTTP_GET, luaSource);
  server.on("/api/lua/delete", HTTP_POST, luaDelete);
  server.on("/api/background", HTTP_GET, bgGet);
  server.on("/api/background", HTTP_POST, bgUploaded, bgUpload);
  server.on("/api/background/delete", HTTP_POST, bgDelete);
  server.on("/api/calendars", HTTP_GET, calList);
  server.on("/api/calendars", HTTP_POST, calSave);
  server.on("/api/calendars/delete", HTTP_POST, calDelete);
  server.on("/api/calendars/signin", HTTP_POST, calSignIn);
  server.on("/api/calendars/signin", HTTP_GET, calSignInStatus);
  server.on("/api/calendars/google", HTTP_POST, calGoogle);
  server.on("/oauth/google", HTTP_GET, calGoogleReturn);
  server.on("/api/calendars/list", HTTP_GET, calCalendars);
  server.on("/api/calendars/list", HTTP_POST, calCalendars);
  server.on("/api/moshi", HTTP_GET, moshiList);
  server.on("/api/moshi", HTTP_POST, moshiSave);
  server.on("/api/moshi/delete", HTTP_POST, moshiDelete);
  server.on("/api/moshi/trust", HTTP_POST, moshiTrust);
  server.on("/api/moshi/forget", HTTP_POST, moshiForget);
  server.onNotFound(notFound);
  server.begin();
}

void loop() { server.handleClient(); }

}  // namespace web
