// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "config.h"

// Settings backups: the whole Config (Wi-Fi password included) as JSON with
// a header, as files named philo-YYYYMMDD-HHMMSS.json.
namespace philo {

constexpr size_t kMaxBackupBytes = 16 * 1024;

struct BackupMeta {
  std::string board, firmware;
  int64_t epochSec = 0;
};

std::string backupToJson(const Config& c, const BackupMeta& m);
// Replaces out with the backup's config. False with err when it isn't a
// Philo backup, is newer than this firmware reads, or doesn't validate.
bool backupFromJson(std::string_view json, Config& out, std::string& err);

// A fresh name: the UTC time, or philo-nodate-N with the clock unset; a
// "-2", "-3"... suffix keeps it clear of existing.
std::string backupFileName(int64_t epochSec, const std::vector<std::string>& existing);
bool validBackupName(std::string_view name);
void sortBackupNames(std::vector<std::string>& names);  // newest first

}  // namespace philo
