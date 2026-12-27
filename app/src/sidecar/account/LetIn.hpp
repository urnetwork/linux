// What let a device into the network, as its row in the network's log says it: a person, or an
// auth key that lets devices in without a question. A name in it is other people's words.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// What the Team calls a key, by which its rows and its devices name it.
inline std::string KeyTitle(const std::string& name) {
  return name.empty() ? T_("team_key_unnamed", "Key without a name") : Outside(name);
}

// "" where this device can't tell. The key's own standing is a line of its own.
inline std::string LetInText(const std::optional<urnet::SidecarDeviceLetIn>& in) {
  if (!in) return {};
  const std::string& way = in->way_id;
  if (way == urnet::SidecarLetInFirst) return T_("device_let_in_first", "Made this network");
  if (way == urnet::SidecarLetInOwn)
    return T_("device_let_in_own", "Approved from another device of yours");
  if (way == urnet::SidecarLetInPerson)
    return Format(T_("device_let_in_person", "Approved by {}"),
                  InSentence(PersonName(in->person)));
  if (way != urnet::SidecarLetInKey) return {};
  std::string text = Format(T_("device_let_in_key", "Let in by the key {0}, made by {1}"),
                            InSentence(KeyTitle(in->key_name)), InSentence(PersonName(in->person)));
  if (!in->role.empty())
    text += "\n" + Format(T_("device_let_in_role", "Role: {}"), InSentence(Outside(in->role)));
  if (in->key_stands)
    text += "\n" + std::string(T_("device_let_in_key_stands",
                                  "This key can still let devices in."));
  return text;
}

}  // namespace urnw::sidecar::account
