// The plans of the person who is signed in (T63 to T68): one controller for the whole
// window, its sheet over whichever page asked for it, and what it asks the app to do. What
// a payment has come to is on disk before its page opens, so a restart in the middle of
// one never sells it again as if nothing had been pressed. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <sigc++/sigc++.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/Area.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/compute/PlanSheet.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class Plans {
 public:
  using Controller = urnet::SidecarComputePlansViewController;
  using Snapshot = urnet::SidecarComputePlansSnapshot;

  explicit Plans(const ScreenContext& context);
  ~Plans();
  Plans(const Plans&) = delete;
  Plans& operator=(const Plans&) = delete;

  // The page that uses them now: from there its sheet leads on.
  void Use(const ScreenContext& context);

  // The last snapshot, null before the first and where there is none to be had.
  const Snapshot* snapshot() const { return holder_.snapshot().get(); }
  sigc::signal<void()>& signal_changed() { return changed_; }

  // Opens a sheet (SidecarComputeSheet*), or with "" the one that `action` needs.
  void Open(const std::string& sheet, const std::string& action = "enclave");
  // T67: a machine for the network's mail, or for its agents. `why` stands first in it:
  // why it opened where a press elsewhere should have been enough.
  void OpenEnclave(bool indexer, const std::string& why = {});
  // What a member asked for. It shows a plan and approves nothing.
  void OpenRequest(const std::string& key);
  void Act(std::function<void(const Controller&)> action) { holder_.Act(std::move(action)); }

 private:
  // What outlives a restart, for one member, by a digest that names nobody. On the worker.
  class Kept;

  void OpenController();
  void Ask(std::function<void(const Controller&)> open);
  void Draw(const std::shared_ptr<const Snapshot>& snapshot);
  void DrawSheet();
  void DropSheet();
  void Run(const urnet::SidecarComputeHandoff& handoff);
  void TellAccount();

  Host& host_;
  std::function<void(Route)> open_;
  std::function<void(Section, std::vector<Route>)> follow_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::shared_ptr<Kept> kept_;
  ControllerHolder<Controller, Snapshot> holder_;
  std::unique_ptr<PlanSheet> sheet_;
  std::string why_;  // of the enclave's form that was opened last
  std::unique_ptr<TiersTask> tiers_;  // over the sheet, for an enclave that waits for it
  // a sheet that is asked for while the sidecar still opens isn't lost, nor one that is
  // open as it comes: the controller is another one then
  std::function<void(const Controller&)> asked_;
  int64_t askedAt_ = 0;
  sigc::signal<void()> changed_;
  std::vector<sigc::connection> connections_;
  sigc::connection active_;
  int64_t paid_ = 0;  // the purchase that the account was read again for
};

// Does what a controller asks of the app on the way of a payment, a compute plan's or the
// Team's, and tells `done` what came of it (SidecarComputeOutcome*), at once or later. `why`:
// what the account's sign-in is for, where that is asked.
void RunHandoff(Host& host, const urnet::SidecarComputeHandoff& handoff,
                Host::AccountSignInFor why, std::function<void(const char* outcome)> done);

// The controller of the plans, told what this build is. On the worker. Without a sidecar
// it is the same one over the account's sign-in, and what needs a device can't be done.
urnet::SidecarComputePlansViewController OpenPlans(const urnet::Sidecar* sidecar,
                                                   const urnet::Api& api);

// The window's plans, made with the first page that uses them.
Plans& PlansFor(const BotLinkPtr& link, const ScreenContext& context);

}  // namespace urnw::sidecar::bot
