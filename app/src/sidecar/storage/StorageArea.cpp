// Account > Storage: ST3 and what it opens (DESIGN-UI.md Storage).
// Its sources are listed in this directory's meson.build, its tests there too, and
// its strings in the block of po/POTFILES.in with its name.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/Storage.hpp"

namespace urnw::sidecar {

void AddStorage(Areas& areas) {
  storage::AddStorageHome(areas);
  storage::AddRepositoryFolders(areas);
  storage::AddStorageMove(areas);
  storage::AddPairedDevices(areas);
  storage::AddOldVersions(areas);
  storage::AddStorageConflicts(areas);
  storage::AddTakeout(areas);
  storage::AddStorageJoin(areas);
  storage::AddStorageBringBack(areas);
  storage::AddStorageCopies(areas);
}

}  // namespace urnw::sidecar
