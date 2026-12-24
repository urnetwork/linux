// Values for the previews of skills (T54 to T58). Nothing in them is anyone's: the names
// and addresses are made up. Compiled into a developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

urnet::SidecarSkillsSnapshot SkillsOf();
// One of the release's, before anything is read of its source; and its review, with a
// provider's text to accept.
urnet::SidecarSkillGetSnapshot SkillOf();
urnet::SidecarSkillGetSnapshot SkillReviewOf();
// An import that runs, one that was taken out of the release, the update of the first,
// and an act on it, a SidecarSkillAct* value.
urnet::SidecarSkillImportSnapshot SkillImportOf();
urnet::SidecarSkillImportSnapshot SkillWithdrawnOf();
urnet::SidecarSkillImportSnapshot SkillUpdateOf();
urnet::SidecarSkillImportSnapshot SkillActOf(const std::string& act);

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
