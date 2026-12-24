// The GUI's sdk storage stays out of backups (StorageBackup.hpp, owner
// 2026-12-18). Déjà Dup, the desktop's Backups app, backs up the whole home
// folder by default and leaves out a folder with a .deja-dup-ignore file in it;
// until 2026-12-18 nothing left one in $XDG_DATA_HOME/urnetwork, where the sdk
// keeps the sign-in token and this device's keys.
//
// The marker is tested on a synthetic storage directory laid out as the sdk
// lays out its own, and main.cpp's launch is read from its source: it needs
// GTK and the SDK, and a marker with no caller marks nothing.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "StorageBackup.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadStorageBackupFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

void WriteStorageBackupFile(const std::string& path, const std::string& contents) {
  std::ofstream out(path, std::ios::binary);
  out << contents;
}

bool IsRegularFile(const std::string& path) {
  struct stat info {};
  return ::lstat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
}

// A storage directory as the sdk leaves it: the manager's file and one
// network space's sign-in and keys (synthetic values).
struct TempStorage {
  std::string directory;
  std::vector<std::pair<std::string, std::string>> files;

  TempStorage() {
    char pattern[] = "/tmp/urnetwork-storage-backup-test-XXXXXX";
    const char* made = ::mkdtemp(pattern);
    if (made == nullptr) return;
    directory = made;
    const std::string space = directory + "/network_spaces/api.example/default";
    ::mkdir((directory + "/network_spaces").c_str(), 0700);
    ::mkdir((directory + "/network_spaces/api.example").c_str(), 0700);
    ::mkdir(space.c_str(), 0700);
    files = {
        {directory + "/.network_spaces", R"({"network_spaces":[]})"},
        {space + "/.auth_state", R"({"by_jwt":"c3ludGhldGljLWp3dA"})"},
        {space + "/.device_local_key_material", "c3ludGhldGljLWtleS1tYXRlcmlhbA"},
    };
    for (const auto& [path, contents] : files) WriteStorageBackupFile(path, contents);
  }

  ~TempStorage() {
    if (directory.empty()) return;
    for (const auto& [path, contents] : files) ::unlink(path.c_str());
    ::unlink((directory + "/" + urnw::storage_backup::kIgnoreMarkerName).c_str());
    ::rmdir((directory + "/network_spaces/api.example/default").c_str());
    ::rmdir((directory + "/network_spaces/api.example").c_str());
    ::rmdir((directory + "/network_spaces").c_str());
    ::rmdir(directory.c_str());
  }
};

}  // namespace

// The storage carries Déjà Dup's marker, and the sdk's files are untouched.
UR_TEST(StorageBackup_TheStorageCarriesTheBackupIgnoreMarker) {
  TempStorage storage;
  if (storage.directory.empty()) {
    UR_FAIL("no temporary storage directory");
    return;
  }
  const std::string marker = storage.directory + "/.deja-dup-ignore";
  UR_EXPECT_FALSE(IsRegularFile(marker));

  UR_EXPECT_TRUE(urnw::storage_backup::Exclude(storage.directory));

  UR_EXPECT_TRUE(IsRegularFile(marker));
  for (const auto& [path, contents] : storage.files) {
    if (ReadStorageBackupFile(path) != contents) UR_FAIL(path + " changed");
  }
}

// Every launch leaves the marker: a second keeps it, and storage copied back
// without it gets it again.
UR_TEST(StorageBackup_EveryLaunchLeavesTheMarker) {
  TempStorage storage;
  if (storage.directory.empty()) {
    UR_FAIL("no temporary storage directory");
    return;
  }
  const std::string marker = storage.directory + "/.deja-dup-ignore";
  UR_EXPECT_TRUE(urnw::storage_backup::Exclude(storage.directory));
  UR_EXPECT_TRUE(urnw::storage_backup::Exclude(storage.directory));
  UR_EXPECT_TRUE(IsRegularFile(marker));

  ::unlink(marker.c_str());
  UR_EXPECT_TRUE(urnw::storage_backup::Exclude(storage.directory));
  UR_EXPECT_TRUE(IsRegularFile(marker));
  for (const auto& [path, contents] : storage.files) {
    if (ReadStorageBackupFile(path) != contents) UR_FAIL(path + " changed");
  }
}

// The launch marks the directory it hands the sdk, before the sdk opens it.
UR_TEST(StorageBackup_LaunchMarksTheStorageBeforeTheSdkOpensIt) {
  const std::string source = ReadStorageBackupFile(std::string(UR_SRC_DIR) + "/main.cpp");
  if (source.empty()) {
    UR_FAIL("cannot read main.cpp");
    return;
  }
  const std::vector<std::string> steps = {
      "const std::string storageDir = EnsureDir(Glib::get_user_data_dir(), \"urnetwork\");",
      "urnw::storage_backup::Exclude(storageDir)",
      "host->Initialize(storageDir, logDir)",
  };
  size_t at = 0;
  for (const auto& step : steps) {
    const size_t next = source.find(step, at);
    if (next == std::string::npos) {
      UR_FAIL("main.cpp: no " + step + " after the steps before it: the sdk storage is backed up");
      return;
    }
    at = next + step.size();
  }
  // one sdk storage in the GUI
  if (source.find("host->Initialize(", at) != std::string::npos) {
    UR_FAIL("main.cpp initializes the sdk twice: mark each storage it hands the sdk");
  }
}
