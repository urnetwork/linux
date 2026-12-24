// Values for the Bot's previews (BotPreviews.hpp). Nothing in them is anyone's: the
// names, folders and addresses are made up. Compiled into a developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <cstdint>
#include <string>

#include <glib.h>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

inline constexpr const char* kAgent = "0123456789abcdef";
inline constexpr const char* kRun = "fedcba9876543210";
inline constexpr int64_t kDollar = 1'000'000'000;
inline constexpr int64_t kCent = kDollar / 100;
inline constexpr int64_t kMinuteMillis = 60'000;

inline int64_t Now() { return g_get_real_time() / 1000; }

urnet::SidecarAgentApprovalsSnapshot ApprovalOf(const std::string& text);
urnet::SidecarDeliveriesSnapshot DeliveryOf();
urnet::SidecarAgentsFeedSnapshot FeedOf();
urnet::SidecarPrivacySnapshot SecretsOf(const std::string& run);
urnet::SidecarLeftOpenSnapshot LeftOpenListOf();
urnet::SidecarLeftOpenSnapshot LeftOpenItemSampleOf();
urnet::SidecarLeftOpenSnapshot LeftOpenReviewOf(const std::string& verb);
// With the run that stands at `open` in it whole, counted from 1; 0 for none.
urnet::SidecarAttachedRunsSnapshot AttachedOf(size_t open = 0);
urnet::SidecarAttachedSend SendOf(const std::string& step);
urnet::SidecarAgentInstructionsSnapshot InstructionsOf();
urnet::SidecarModelSettingsSnapshot ExitsOf();

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
