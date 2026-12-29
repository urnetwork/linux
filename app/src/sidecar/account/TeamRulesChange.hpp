// A change of a Team's access policy (TM7, TM6), asked once with all that it does: who gains
// and who loses what, what to think of twice, and each rule before and after; and then what
// became of it. The page of the rules and the page of a group's people share it, since they
// share one draft.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// What keeps the switch for people's own Bot sessions from being changed here.
std::string OwnSessionsReason(const std::string& id);

// What to think of twice before a change of who reaches what, and the person's yes to it
// where the sdk asks for one: on the rules' own sheet, and where a role follows a group.
void AddRulesWarnings(Gtk::Box& words,
                      const std::optional<urnet::SidecarTeamRulesWarningList>& warnings,
                      bool needsUnderstood, bool understood,
                      std::function<void(bool understood)> understand);
// Whether this version has words for each of them. Nobody confirms another here.
bool KnowsRulesWarnings(const std::optional<urnet::SidecarTeamRulesWarningList>& warnings);

// What somebody gains or loses, a row for each, on `card`.
void AddEffectRows(Group& card,
                   const std::optional<urnet::SidecarTeamRulesEffectList>& effects);

// What a change does to the addresses of the Team's devices.
void AddAddresses(Gtk::Box& words, const urnet::SidecarTeamAddressMoves& addresses);

class RulesChangeSheet {
 public:
  // The controller's five calls, each with the change's id.
  struct Calls {
    std::function<void(int64_t id)> confirm;
    std::function<void(int64_t id)> close;
    std::function<void(int64_t id, bool understood)> understand;
    std::function<void(int64_t id, const std::string& key)> removeCheck;
    std::function<void(int64_t id)> dropDeparted;
    // the row that a problem is about, "" for one that isn't there
    std::function<std::string(const std::string& key)> rowTitle;
  };
  template <typename Controller>
  static Calls CallsOf(std::function<void(std::function<void(const Controller&)>)> act,
                       std::function<std::string(const std::string&)> rowTitle) {
    return {[act](int64_t id) { act([id](const Controller& c) { c.confirmChange(id); }); },
            [act](int64_t id) { act([id](const Controller& c) { c.closeChange(id); }); },
            [act](int64_t id, bool understood) {
              act([id, understood](const Controller& c) { c.setChangeUnderstood(id, understood); });
            },
            [act](int64_t id, const std::string& key) {
              act([id, key](const Controller& c) { c.removeCheck(id, key); });
            },
            [act](int64_t id) { act([id](const Controller& c) { c.dropDeparted(id); }); },
            std::move(rowTitle)};
  }

  RulesChangeSheet(Gtk::Widget& over, Calls calls);
  void Show(const std::optional<urnet::SidecarTeamRulesChange>& change);

 private:
  void Fill(const urnet::SidecarTeamRulesChange& change);
  void FillBlocked(const urnet::SidecarTeamRulesChange& change);
  void FillAsked(const urnet::SidecarTeamRulesChange& change);

  const Calls calls_;
  ActSheet sheet_;
};

// Discard and Review under a page with something unsaved, none without.
std::vector<FootButton> DraftFoot(Gtk::Widget& over, int64_t edits,
                                  const std::string& reviewReasonId,
                                  std::function<void()> discard, std::function<void()> review);

}  // namespace urnw::sidecar::account
