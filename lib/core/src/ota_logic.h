// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

// The portable half of over-the-air updates: where releases live and how
// versions compare. The device half is src/ota.cpp. Ported from
// monster-cyberspace.
namespace philo::ota {

// GitHub answers this with a redirect to /releases/tag/<tag> of the newest
// release, so the tag comes from the Location header (no API, no JSON, and
// no API rate limit).
constexpr const char* kLatestUrl = "https://github.com/oumike/philo-dashboard/releases/latest";

// Numeric parts before any '-' or '+' ("v0.2.10+abc" -> 0,2,10); missing parts
// count as 0. Returns -1, 0 or 1.
int compareVersions(const char* a, const char* b);

// "v<major>.<minor>.<patch>" from a .../releases/tag/<tag> Location, else "".
// Anything else (prereleases included) is never offered as an update.
std::string tagFromLocation(const std::string& location);

// philo-dashboard-<board>-<tag>-ota.bin, as scripts/release.sh names it; the
// detached signature is the same URL plus ".sig".
std::string assetName(const std::string& board, const std::string& tag);
std::string assetUrl(const std::string& board, const std::string& tag);

}  // namespace philo::ota
