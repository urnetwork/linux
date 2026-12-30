// The sidecar's pages of Settings. Its sources are listed in this directory's
// meson.build, its tests there too, and its strings in the block of
// po/POTFILES.in with its name.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar {

void AddSettings(Areas& areas) {
  settings::AddApprovals(areas);
  settings::AddAssistants(areas);
  settings::AddAutoApprovals(areas);
  settings::AddLastingApprovals(areas);
  settings::AddDisclosures(areas);
  settings::AddOtherDevices(areas);
  settings::AddToConfirm(areas);
  settings::AddRemovedDeletions(areas);
  settings::AddHiddenTexts(areas);
  settings::AddCalendars(areas);
  settings::AddConnections(areas);
  settings::AddMemory(areas);
  settings::AddPrivacy(areas);
  settings::AddRecordErase(areas);
  settings::AddPrivateInput(areas);
  settings::AddSkillLibrary(areas);
}

}  // namespace urnw::sidecar
