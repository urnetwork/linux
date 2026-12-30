// Values for the previews of skills (T54 to T58). Nothing in them is anyone's: the names
// and addresses are made up. Compiled into a developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

urnet::SidecarSkillsSnapshot SkillsOf();
// A search that finds nothing of the release's, and three of SkillHub's: one to get, one that
// the person has, and one whose copy failed. `state` is how far the library's search is, a
// SidecarRead* value, and its rows are there with "content" alone.
urnet::SidecarSkillsSnapshot SkillsSearchOf(const std::string& state);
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
