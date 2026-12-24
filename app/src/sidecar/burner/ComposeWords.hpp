// What Burner says of a message on its way (DESIGN.md §18.5): what sending it would
// meet at a domain, what became of it there, and why it was not sent.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <utility>

#include "sidecar/Kit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

using Said = std::pair<std::string, Tone>;

Said SendLineText(const urnet::SidecarMailSendLine& line);
Said OutcomeText(const urnet::SidecarMailSentDomain& domain);
// Why a message was not sent, by the sdk's id.
std::string SendRefusalText(const std::string& errorId);
// The computer's mail was busy for a moment: nothing went, and nothing is wrong with the
// message.
inline constexpr const char* kMailBusy = "MAIL_BUSY";

}  // namespace urnw::sidecar::burner
