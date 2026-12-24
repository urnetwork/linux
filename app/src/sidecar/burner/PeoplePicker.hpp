// The people of a group (B15 to B17): how each is called, and choosing among the
// Team's, or why there is nobody but the person.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <optional>
#include <string>

#include "sidecar/Screen.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

// What a person is called: by the Team, else by their address, else by their role.
std::string PersonName(const urnet::SidecarMailPerson& person);
std::string PersonLine(const urnet::SidecarMailPerson& person);

Words GroupUnconfirmed();

class PeoplePicker : public Column {
 public:
  PeoplePicker();
  std::function<void(const std::string& memberId, bool chosen)> onChoose;
  std::function<void(const std::string& query)> onSearch;
  std::function<void()> onMore;
  std::function<void()> onRefresh;
  std::function<void()> onTeam;

  // Every snapshot, whether or not the picker shows: its list is what changed.
  void Show(const std::optional<urnet::SidecarMailPeople>& people,
            const std::optional<urnet::SidecarListWindow>& list,
            const std::optional<urnet::SidecarMailPersonList>& rows);

 private:
  HeldRows<urnet::SidecarMailPerson> held_;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows* rows_ = nullptr;
  MoreRows* more_ = nullptr;
  MessageCard* message_ = nullptr;
  Group* way_ = nullptr;
  Row* wayRow_ = nullptr;
};

}  // namespace urnw::sidecar::burner
