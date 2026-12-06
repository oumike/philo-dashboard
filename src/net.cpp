// SPDX-License-Identifier: GPL-3.0-or-later
#include "net.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>

#include <algorithm>
#include <atomic>
#include <ctime>

#include "store.h"

namespace net {
namespace {

enum class State : uint8_t { Idle, Connecting, Connected, Failed };

constexpr uint32_t kJoinTimeoutMs = 20000, kRetryMs = 30000;
constexpr const char* kApName = "Philo-AP";

State state = State::Idle;
std::string wantSsid, wantPass, lastError, tzRule;
uint32_t stateMs = 0;
bool ap = false, mdnsUp = false, scanBusy = false;
std::string apPw;
DNSServer dns;
std::atomic<int> cachedRssi{0};

// mbedTLS buffers (~40 KB a session) go to PSRAM: when internal RAM runs low,
// the ESP-Hosted link to the C6 radio stalls for good.
void* tlsCalloc(size_t n, size_t size) {
  void* p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

// WiFi.RSSI() is an RPC to the C6 radio that can block for seconds, so it
// never runs on the UI thread; this task refreshes a cached value instead.
void rssiTask(void*) {
  for (uint32_t n = 0;; ++n) {
    cachedRssi = state == State::Connected ? WiFi.RSSI() : 0;
    if (n % 30 == 0)
      Serial.printf("[mem] internal %u KB free (min %u, largest %u), psram %u KB\n",
                    unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                    unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024),
                    unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024),
                    unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    vTaskDelay(pdMS_TO_TICKS(10000));
  }
}

void startAp() {
  if (ap) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  if (!WiFi.softAP(kApName, apPw.c_str())) {
    Serial.println("[wifi] softAP failed");
    return;
  }
  dns.start(53, "*", IPAddress(192, 168, 4, 1));
  ap = true;
  Serial.printf("[wifi] setup hotspot %s up\n", kApName);
}

void stopAp() {
  if (!ap) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  ap = false;
  Serial.println("[wifi] setup hotspot down");
}

void begin_join() {
  if (wantSsid.empty()) {
    state = State::Idle;
    return;
  }
  WiFi.disconnect(false);
  WiFi.begin(wantSsid.c_str(), wantPass.c_str());
  state = State::Connecting;
  stateMs = millis();
  Serial.printf("[wifi] joining %s\n", wantSsid.c_str());
}

void joined() {
  state = State::Connected;
  stateMs = millis();
  lastError.clear();
  Serial.printf("[wifi] joined %s, %s\n", wantSsid.c_str(), WiFi.localIP().toString().c_str());
  stopAp();
  configTzTime(tzRule.c_str(), "pool.ntp.org", "time.nist.gov");
  if (!mdnsUp && MDNS.begin(kHostName)) {
    MDNS.addService("http", "tcp", 80);
    mdnsUp = true;
  }
}

std::string reason(wl_status_t s) {
  switch (s) {
    case WL_NO_SSID_AVAIL: return "Network not found";
    case WL_CONNECT_FAILED: return "Wrong password?";
    default: return "Couldn't join";
  }
}

}  // namespace

void begin(const std::string& ssid, const std::string& pass, const std::string& tz) {
  tzRule = tz;
  setenv("TZ", tz.c_str(), 1);
  tzset();
  mbedtls_platform_set_calloc_free(tlsCalloc, free);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(kHostName);
  WiFi.setAutoReconnect(true);
  apPw = store::apPassword();
  wantSsid = ssid;
  wantPass = pass;
  xTaskCreate(rssiTask, "rssi", 3072, nullptr, 1, nullptr);
  if (wantSsid.empty())
    startAp();
  else
    begin_join();
}

void connect(const std::string& ssid, const std::string& pass) {
  wantSsid = ssid;
  wantPass = pass;
  lastError.clear();
  if (wantSsid.empty()) {
    WiFi.disconnect(false);
    state = State::Idle;
    startAp();
    return;
  }
  begin_join();
}

void setTimezone(const std::string& tz) {
  tzRule = tz;
  setenv("TZ", tz.c_str(), 1);
  tzset();
}

void loop() {
  if (ap) dns.processNextRequest();
  const uint32_t now = millis();
  const wl_status_t s = WiFi.status();
  switch (state) {
    case State::Connecting:
      if (s == WL_CONNECTED) {
        joined();
      } else if (!scanBusy && (s == WL_CONNECT_FAILED || s == WL_NO_SSID_AVAIL || now - stateMs > kJoinTimeoutMs)) {
        lastError = reason(s);
        Serial.printf("[wifi] %s: %s\n", wantSsid.c_str(), lastError.c_str());
        state = State::Failed;
        stateMs = now;
        startAp();
      }
      break;
    case State::Failed:
      if (s == WL_CONNECTED)
        joined();
      else if (!scanBusy && now - stateMs > kRetryMs)
        begin_join();
      break;
    case State::Connected:
      if (s != WL_CONNECTED) {
        state = State::Connecting;  // auto-reconnect is on
        stateMs = now;
      }
      break;
    default:
      break;
  }
}

bool connected() { return state == State::Connected; }
bool connecting() { return state == State::Connecting; }
std::string ip() { return connected() ? WiFi.localIP().toString().c_str() : ""; }
std::string ssid() { return wantSsid; }
int rssi() { return connected() ? cachedRssi.load() : 0; }
std::string error() { return lastError; }
bool apUp() { return ap; }
std::string apSsid() { return kApName; }
std::string apPassword() { return apPw; }
bool timeSet() { return time(nullptr) > 1700000000; }

std::mutex& tlsLock() {
  static std::mutex m;
  return m;
}

void startScan() {
  if (scanBusy) return;
  // A join in progress keeps the radio busy; the scan goes first.
  if (state == State::Connecting) {
    WiFi.disconnect(false);
    state = State::Failed;
    stateMs = millis();
  }
  WiFi.scanDelete();
  scanBusy = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
}

bool scanning() { return scanBusy; }

bool scanResults(std::vector<Network>& out) {
  const int16_t n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return false;
  scanBusy = false;
  out.clear();
  for (int i = 0; i < n; ++i) {
    std::string name = WiFi.SSID(i).c_str();
    if (name.empty()) continue;
    auto it = std::find_if(out.begin(), out.end(), [&](const Network& x) { return x.ssid == name; });
    const int r = WiFi.RSSI(i);
    if (it != out.end()) {
      it->rssi = std::max(it->rssi, r);
      continue;
    }
    out.push_back({name, r, WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
  }
  std::sort(out.begin(), out.end(), [](const Network& a, const Network& b) { return a.rssi > b.rssi; });
  if (n >= 0) WiFi.scanDelete();
  return true;
}

}  // namespace net
