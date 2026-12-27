// Changing a person's built-in role in the Team, as one sheet over their page (TM1): the
// roles to choose from, what the change does before the person signs it, and what became of
// it. The controller works all of that out.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// Why a signature of this device didn't go through: the person's unlock where that failed,
// else the Team's own reason. "" for none.
std::string SignatureError(const std::string& errorId, const std::string& presenceId);
// That the address beside a person isn't theirs for all the server knows, "" where it is.
// Whoever may edit the access rules can write a colleague's address beside their own
// membership, so it stands wherever somebody gives a role or a right.
std::string AddressWords(const std::string& addressId);
// The names of a person's devices, "" for none.
std::string DeviceNames(const std::optional<urnet::SidecarTeamAccessSubjectList>& devices);
// What became of a change that this device signed, and when it ends by itself where others
// have to sign it too.
std::vector<std::string> SignedWords(const std::string& signatureId, const std::string& done,
                                     int64_t endsMillis);

class RoleChangeSheet {
 public:
  using Change = urnet::SidecarTeamRoleChange;
  struct Acts {
    std::function<void(int64_t id, const std::string& roleId)> choose;
    // the yes to what may be lost with it
    std::function<void(int64_t id, bool loses)> lose;
    std::function<void(int64_t id)> confirm;
    std::function<void(int64_t id)> cancel;
  };
  RoleChangeSheet(Gtk::Widget& over, Acts acts) : sheet_(over), acts_(std::move(acts)) {}

  // None closes it.
  void Show(const std::optional<Change>& change);

 private:
  void Fill(const Change& change, bool told);
  void AddChoices(const Change& change);

  ActSheet sheet_;
  const Acts acts_;
  Gtk::Widget* choices_ = nullptr;  // while the sheet has them
  bool chose_ = false;              // the person's hand is on the choices
};

}  // namespace urnw::sidecar::account
