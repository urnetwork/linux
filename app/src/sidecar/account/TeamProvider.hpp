// What an Owner or an admin changes of a Team's provider once it is connected (TM8,
// sidecar_team_sign_in_changes.go), and an Owner's repair of it (TeamRepair.hpp), which asks
// for the same in the same way.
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

using ProviderChange = urnet::SidecarTeamSignInChange;
using LatePerson = urnet::SidecarTeamLatePerson;

// The providers, each with what can be done with it under it.
struct ProviderActs {
  std::function<void(const std::string& id)> renew;
  std::function<void(const std::string& id)> remove;
};
struct ProviderRights {
  bool renew = false;
  bool remove = false;
};
void ShowProviders(KeyedGroup& group, const std::vector<urnet::SidecarTeamProviderRow>& providers,
                   bool required, ProviderRights rights, const ProviderActs& acts);

// "Member · Ended Dec 20, 2026", and who it is where they have no address.
std::string LateLine(const LatePerson& person);

// The one change that is open: asked first, then what came of it. A new secret goes to the
// controller as it is typed, and is kept nowhere but in the field.
class ProviderChangeSheet {
 public:
  struct Acts {
    std::function<void(int64_t id, const std::string& secret)> secret;
    std::function<void(int64_t id)> confirm;
    std::function<void(int64_t id)> close;
  };
  // `refusal` is what an error says that is this page's own, "" for one of every page's.
  ProviderChangeSheet(Gtk::Widget& over, Acts acts,
                      std::function<std::string(const std::string& errorId)> refusal = {});

  void Show(const std::optional<ProviderChange>& change);

 private:
  std::string Refusal(const ProviderChange& change) const;

  const Acts acts_;
  const std::function<std::string(const std::string&)> refusal_;
  ActSheet sheet_;
  LineField* secret_ = nullptr;  // in sheet_, while it asks for one
  Why* why_ = nullptr;           // in sheet_, while it asks
  bool failed_ = false;
};

}  // namespace urnw::sidecar::account
