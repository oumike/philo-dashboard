// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Over-the-air updates straight from this repo's GitHub releases, over HTTPS
// with the certificate bundle:
//   https://github.com/oumike/philo-dashboard/releases/latest -> tag (redirect)
//   .../releases/download/<tag>/philo-dashboard-tab5-<tag>-ota.bin
//   ... -ota.bin.sig  detached ECDSA P-256 signature (scripts/release.sh)
// The image is hashed as it streams and its signature checked against the key
// baked into the firmware (ota_signing_pubkey.h) before the new slot is made
// bootable. A new image that doesn't stay up for 30 s is rolled back by the
// bootloader. Settings (NVS and LittleFS) are never touched.
//
// A background task checks 20 s after joining Wi-Fi and then daily, and
// installs on its own only when Config::autoUpdate is on. Everything else
// starts from the device's settings or the web config. Ported from
// monster-cyberspace.
namespace ota {

enum class State : uint8_t { Idle, Checking, UpToDate, Available, Installing, Done, Failed };

struct Status {
  State state = State::Idle;
  std::string latest;             // newest release tag, once a check worked
  std::string error;              // set in Failed
  size_t written = 0, total = 0;  // install progress (total 0 = unknown)
  bool supported = true;          // false on a flash layout OTA must not touch
};

void begin();  // starts the scheduler; call once from setup()
Status status();
const char* stateName(State s);
// False when busy, off Wi-Fi, already installed, or on an unsupported layout.
bool startCheck();
// Installs the release the last check found; restarts when done.
bool startInstall();
int percent(const Status& s);  // 0..100, or -1 when the size is unknown

}  // namespace ota
