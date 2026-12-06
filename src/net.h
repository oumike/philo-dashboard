// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

// Wi-Fi: joins the saved network; with none saved, or while it can't join,
// the setup hotspot Philo-AP (WPA2, with a captive portal) is up too. Once
// joined the hotspot goes down and the web config stays on the network,
// with mDNS (philo.local) and NTP.
namespace net {

constexpr const char* kHostName = "philo";

void begin(const std::string& ssid, const std::string& pass, const std::string& tz);
void loop();
void connect(const std::string& ssid, const std::string& pass);
void setTimezone(const std::string& tz);

bool connected();
bool connecting();
std::string ip();
std::string ssid();
int rssi();
// Why the last attempt failed, for the user; empty when it didn't.
std::string error();

bool apUp();
std::string apSsid();
std::string apPassword();
constexpr const char* kApIp = "192.168.4.1";

bool timeSet();

// Held around every outgoing HTTPS request: each TLS session takes ~40 KB of
// internal RAM, and running several at once starves the C6 radio link.
std::mutex& tlsLock();

struct Network {
  std::string ssid;
  int rssi;
  bool secure;
};
void startScan();
// True once the scan is done; out strongest first, one entry per name.
bool scanResults(std::vector<Network>& out);
bool scanning();

}  // namespace net
