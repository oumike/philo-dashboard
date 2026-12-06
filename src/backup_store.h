// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Settings backups (backup.h) as a download, and on the microSD card under
// /philo/backups. Every SD call mounts the card, works, then unmounts it.
// Backups carry the Wi-Fi password, so their text is never logged.
namespace backupstore {

struct Result {
  bool ok = false;
  std::string message;  // for the user
};

struct FileInfo {
  std::string name;
  size_t size = 0;
};

// The current settings as a backup, and a download name.
void current(std::string& json, std::string& fileName);

Result saveToSd();
Result listSd(std::vector<FileInfo>& out);  // newest first
Result readSd(const std::string& name, std::string& json);
Result deleteSd(const std::string& name);
// Replaces the settings with the backup's, saves them and restarts shortly.
Result applyAndRestart(std::string_view json);

}  // namespace backupstore
