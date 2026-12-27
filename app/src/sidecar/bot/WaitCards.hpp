// What waits on the person beside a page of the Bot's: every agent's approvals, for the
// feed (T5), and the deliveries that a review held (T71), for the feed and for what is
// left open (T35). Each shows whole what is decided. It holds the controllers itself, for
// as long as the page is in sight. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/RunCards.hpp"
#include "sidecar/bot/RunOpener.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class WaitCards : public Gtk::Box {
 public:
  // `over` is the page they stand on.
  WaitCards(Gtk::Widget& over, const ScreenContext& context, BotLinkPtr link, bool approvals);
  ~WaitCards() override;

  using Approvals = urnet::SidecarAgentApprovalsSnapshot;
  using Deliveries = urnet::SidecarDeliveriesSnapshot;
  void ShowSample(const std::optional<Approvals>& approvals,
                  const std::optional<Deliveries>& deliveries);

 private:
  using ApprovalsHolder = ControllerHolder<urnet::SidecarAgentApprovalsViewController, Approvals>;
  using DeliveriesHolder = ControllerHolder<urnet::SidecarDeliveriesViewController, Deliveries>;

  void Attach();
  void SetShown(bool shown);
  void Draw();
  void ShowDelivery(const std::string& text);

  Gtk::Widget& over_;
  const ScreenContext context_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  RunOpener opener_;
  std::optional<Approvals> shownApprovals_;
  std::optional<Deliveries> shownDeliveries_;
  RunCards* cards_ = nullptr;
  MessageCard unread_;
  Gtk::Label* reading_ = nullptr;
  std::unique_ptr<LiveSheet> delivery_;
  std::unique_ptr<ApprovalsHolder> approvals_;
  std::unique_ptr<DeliveriesHolder> deliveries_;
  std::vector<sigc::connection> connections_;
  std::unique_ptr<InSight> sight_;
};

}  // namespace urnw::sidecar::bot
