// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The web config on port 80: pairing (one-time code or Allow on the device),
// then layout, settings, Wi-Fi and backups with a bearer token.
namespace web {

void begin();
void loop();

}  // namespace web
