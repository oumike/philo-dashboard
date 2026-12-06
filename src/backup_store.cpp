// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup_store.h"

#include <FS.h>

#include <ctime>
#include <map>

#include "app.h"
#include "backup.h"
#include "board.h"
#include "store.h"

namespace backupstore {
namespace {

constexpr const char* kRoot = "/philo";
constexpr const char* kDir = "/philo/backups";

struct SdGuard {
  fs::FS* fs = nullptr;
  SdGuard() { fs = board::sdMount(); }
  ~SdGuard() {
    if (fs) board::sdUnmount();
  }
  SdGuard(const SdGuard&) = delete;
  SdGuard& operator=(const SdGuard&) = delete;
};

std::string baseName(const char* p) {
  std::string s(p ? p : "");
  const size_t slash = s.find_last_of('/');
  return slash == std::string::npos ? s : s.substr(slash + 1);
}

philo::BackupMeta meta() {
  return {board::name(), PHILO_VERSION, static_cast<int64_t>(time(nullptr))};
}

void listNames(fs::FS& fs, std::map<std::string, size_t>& out) {
  File dir = fs.open(kDir);
  if (dir && dir.isDirectory()) {
    for (File e = dir.openNextFile(); e; e = dir.openNextFile()) {
      const std::string n = baseName(e.name());
      const bool isDir = e.isDirectory();
      const size_t sz = e.size();
      e.close();
      if (!isDir && philo::validBackupName(n)) out[n] = sz;
    }
  }
  if (dir) dir.close();
}

}  // namespace

void current(std::string& json, std::string& fileName) {
  const philo::BackupMeta m = meta();
  json = philo::backupToJson(app::cfg(), m);
  fileName = philo::backupFileName(m.epochSec, {});
}

Result saveToSd() {
  SdGuard sd;
  if (!sd.fs) return {false, "No SD card"};
  std::map<std::string, size_t> files;
  listNames(*sd.fs, files);
  std::vector<std::string> existing;
  for (auto& f : files) existing.push_back(f.first);

  const philo::BackupMeta m = meta();
  std::string json = philo::backupToJson(app::cfg(), m);
  const std::string name = philo::backupFileName(m.epochSec, existing);
  if (!sd.fs->exists(kRoot)) sd.fs->mkdir(kRoot);
  if (!sd.fs->exists(kDir)) sd.fs->mkdir(kDir);
  const std::string path = std::string(kDir) + "/" + name;
  File f = sd.fs->open(path.c_str(), "w");
  bool ok = false;
  if (f) {
    ok = f.write(reinterpret_cast<const uint8_t*>(json.data()), json.size()) == json.size();
    f.close();  // close() nulls f, so test it before this
  }
  if (!ok) sd.fs->remove(path.c_str());
  store::wipe(json);
  return ok ? Result{true, "Saved " + name} : Result{false, "SD write failed"};
}

Result listSd(std::vector<FileInfo>& out) {
  out.clear();
  SdGuard sd;
  if (!sd.fs) return {false, "No SD card"};
  std::map<std::string, size_t> files;
  listNames(*sd.fs, files);
  std::vector<std::string> names;
  for (auto& f : files) names.push_back(f.first);
  philo::sortBackupNames(names);
  for (auto& n : names) out.push_back({n, files[n]});
  return {true, ""};
}

Result readSd(const std::string& name, std::string& json) {
  if (!philo::validBackupName(name)) return {false, "Bad file name"};
  SdGuard sd;
  if (!sd.fs) return {false, "No SD card"};
  const std::string path = std::string(kDir) + "/" + name;
  File f = sd.fs->open(path.c_str(), "r");
  if (!f) return {false, "SD read failed"};
  const size_t sz = f.size();
  if (sz > philo::kMaxBackupBytes) {
    f.close();
    return {false, "Backup is over 16 KB"};
  }
  json.resize(sz);
  const size_t got = sz ? f.read(reinterpret_cast<uint8_t*>(&json[0]), sz) : 0;
  f.close();
  if (got != sz) {
    store::wipe(json);
    return {false, "SD read failed"};
  }
  return {true, ""};
}

Result deleteSd(const std::string& name) {
  if (!philo::validBackupName(name)) return {false, "Bad file name"};
  SdGuard sd;
  if (!sd.fs) return {false, "No SD card"};
  const std::string path = std::string(kDir) + "/" + name;
  if (!sd.fs->remove(path.c_str())) return {false, "SD delete failed"};
  return {true, "Deleted " + name};
}

Result applyAndRestart(std::string_view json) {
  philo::Config c;
  std::string err;
  if (!philo::backupFromJson(json, c, err)) return {false, "Restore failed: " + err};
  store::save(c);
  store::wipe(c.pass);
  app::restartSoon(1500);
  return {true, "Restored. Restarting..."};
}

}  // namespace backupstore
