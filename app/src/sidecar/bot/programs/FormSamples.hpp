// Values for the previews of a program's schedule, its file, its link and an import
// (T15 to T18). Nothing in them is anyone's: the names and addresses are made up.
// Compiled into a developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// What Anthropic's text says, for a review that asks for it.
urnet::SidecarDisclosureText ProviderTextOf();

urnet::SidecarProgramScheduleSnapshot ScheduleOf();
// Under review: what is new first, a text to accept, and the terms.
urnet::SidecarProgramScheduleSnapshot ScheduleTermsOf();
urnet::SidecarProgramArchiveSnapshot ExportOf();
// A smaller program, as its model made it.
urnet::SidecarProgramArchiveSnapshot ProposalOf();
urnet::SidecarProgramArchiveSnapshot ShareOf();
// For the network's members alone; and before it is known whom it is for.
urnet::SidecarProgramArchiveSnapshot ShareTeamOf();
urnet::SidecarProgramArchiveSnapshot ShareUnsaidOf();
// Once the link is made.
urnet::SidecarProgramArchiveSnapshot SharedOf();
urnet::SidecarProgramImportSnapshot ImportOf();
urnet::SidecarProgramImportSnapshot ImportUnreadableOf();
urnet::SidecarReviewerSnapshot ReviewerOf();
// A choice under review: its price, and its provider's text to accept.
urnet::SidecarReviewerSnapshot ReviewerTermsOf();

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
