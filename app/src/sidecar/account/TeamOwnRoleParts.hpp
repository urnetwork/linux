// What the pages of a Team's own roles (TM5, TM6) share: the words of the rights that a role can
// give, the question whether to turn own roles on, and the change of who has which right, asked
// once with what each person gets and loses.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// "" for one that this version of the app doesn't know. It isn't shown then.
std::string RightTitle(const std::string& id);
// Why the person can't change it, or can't give the rights to somebody. "" where they can.
std::string RightReason(const std::string& id);
// Under a person's address: what they get, and what they lose.
std::string RightsLines(const urnet::SidecarTeamRightsPerson& person);
// What a role gets to manage, and what no longer. "" where that stays as it is.
std::string RightsMovedLines(const std::optional<urnet::StringList>& before,
                             const std::optional<urnet::StringList>& after);
// Whether it says something, and this version of the app has words for all of it. Nobody
// signs another here. A role that nobody has moves nobody's rights, so its own are asked too.
bool SaysRights(const std::optional<urnet::StringList>& before,
                const std::optional<urnet::StringList>& after,
                const std::optional<urnet::SidecarTeamRightsPersonList>& people);
// How many devices a role's range has room for, or that it has none.
std::string RangeSizeWords(int64_t size);

// The first own role of a Team that was there before them: it turns on what can't be turned
// off again, and names the devices that pause until they are updated.
class TurnOnSheet {
 public:
  struct Acts {
    std::function<void(int64_t id)> confirm;
    std::function<void(int64_t id)> cancel;
  };
  TurnOnSheet(Gtk::Widget& over, Acts acts) : sheet_(over), acts_(std::move(acts)) {}
  void Show(const std::optional<urnet::SidecarTeamRolesTurnOn>& question);

 private:
  void Fill(const urnet::SidecarTeamRolesTurnOn& question);

  ActSheet sheet_;
  const Acts acts_;
};

// Owners and Admins sign it: each person by name, with what they get and what they lose.
class RightsChangeSheet {
 public:
  using Change = urnet::SidecarTeamRightsChange;
  struct Acts {
    std::function<void(int64_t id)> confirm;
    std::function<void(int64_t id)> cancel;
  };
  RightsChangeSheet(Gtk::Widget& over, Acts acts) : sheet_(over), acts_(std::move(acts)) {}
  // `role`: its name, as the page has it.
  void Show(const std::optional<Change>& change, const std::string& role);

 private:
  void Fill(const Change& change, const std::string& role);

  ActSheet sheet_;
  const Acts acts_;
};

}  // namespace urnw::sidecar::account
