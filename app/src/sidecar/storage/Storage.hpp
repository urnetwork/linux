// Account > Storage: where the network's data lives, this device's part of it, the
// devices it pairs with, and a move (DESIGN-UI.md Storage).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "sidecar/Areas.hpp"

namespace urnw::sidecar::storage {

// The move's route (ST7) as the purchase of a Team opens it: that needs the storage on our
// servers, and the page leads back there once the settings have arrived.
inline constexpr const char* kMoveForTeam = "team";
// The same as Storage opens it for a person on UR Pro, whose plan includes some of it.
inline constexpr const char* kMoveForPro = "pro";
// The storage from our servers to this device, and to another of the person's devices.
inline constexpr const char* kMoveHome = "home";
inline constexpr const char* kMoveToDevice = "device";
// The storage's page (ST3) with its export open.
inline constexpr const char* kExport = "export";
// The same with the sheet of a new repository open.
inline constexpr const char* kNewRepository = "new_repository";
// The same with the page of one repository open: who may use it. "" is its list alone.
inline constexpr const char* kOneRepository = "repository\n";
inline Route RepositoryRoute(const std::string& key) {
  return key.empty() ? Route{"ST3"} : Route{"ST3", kOneRepository + key};
}
// The page of the readable copy of everything. No route says what is copied, or where to.
inline constexpr const char* kTakeout = "ST21";
// This computer's own files, and an export's, into the storage in use, and the devices that
// keep all of it too.
inline constexpr const char* kStorageJoin = "storage_join";
// ST3 of a computer that is out of the network and still keeps its storage
inline constexpr const char* kSignedOutStorage = "storage_signed_out";
inline constexpr const char* kStorageBringBack = "storage_bring_back";
inline constexpr const char* kStorageCopies = "storage_copies";

void AddStorageHome(Areas& areas);       // ST2 to ST5
void AddRepositoryFolders(Areas& areas);
void AddStorageMove(Areas& areas);       // ST7 to ST16
void AddPairedDevices(Areas& areas);     // ST18
void AddOldVersions(Areas& areas);       // ST19
void AddStorageConflicts(Areas& areas);  // ST20
void AddTakeout(Areas& areas);           // ST21
void AddStorageJoin(Areas& areas);
void AddStorageBringBack(Areas& areas);
void AddStorageCopies(Areas& areas);

}  // namespace urnw::sidecar::storage
