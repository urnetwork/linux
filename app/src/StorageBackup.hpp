// The GUI's sdk storage stays out of backups (owner, 2026-12-18: "Yes, exclude
// from backup"). The directory main.cpp hands the sdk ($XDG_DATA_HOME/urnetwork)
// holds each network space's sign-in token (.auth_state) and this device's
// keys. Déjà Dup, the desktop's Backups app, backs up the whole home folder by
// default, this directory included, so a restore onto another machine brought
// the first one's sign-in and keys with it. Android keeps the same storage out
// of backups and device transfer, and the Apple apps mark it excluded from
// backup.
//
// Déjà Dup leaves out any folder with a .deja-dup-ignore file in it, so the
// marker is left in the storage directory before the sdk opens it, at every
// launch: a directory restored or copied without it gets it back. A restored
// machine signs in again, as on Android. CACHEDIR.TAG would do the same for
// more tools, but says the folder is a cache that can be thrown away, which a
// sign-in is not.
//
// urnetworkd's storage (/var/lib/urnetwork, root only) is outside every home
// backup; a system snapshot of it is a restore point of the same machine.
//
// Pure C++17 and POSIX, so tests/StorageBackupTest.cpp runs it anywhere.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <fcntl.h>
#include <unistd.h>

#include <string>

namespace urnw {
namespace storage_backup {

inline constexpr const char* kIgnoreMarkerName = ".deja-dup-ignore";

// Leaves the marker in `dir`, an existing directory, and leaves everything else
// in it as it is. False when the marker could not be made.
inline bool Exclude(const std::string& dir) {
  const std::string marker = dir + "/" + kIgnoreMarkerName;
  const int fd = ::open(marker.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0) return false;
  ::close(fd);
  return true;
}

}  // namespace storage_backup
}  // namespace urnw
