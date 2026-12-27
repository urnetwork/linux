// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/WaitCards.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {

using ApprovalsController = urnet::SidecarAgentApprovalsViewController;
using DeliveriesController = urnet::SidecarDeliveriesViewController;

WaitCards::WaitCards(Gtk::Widget& over, const ScreenContext& context, BotLinkPtr link,
                     bool approvals)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 12),
      over_(over),
      context_(context),
      opener_(over, context, std::move(link)) {
  CardActions act;
  act.decide = [this](const std::string& key, int64_t version, bool approve) {
    if (!approvals_) return;
    approvals_->Act([=](const ApprovalsController& c) {
      c.decide(key, version, approve ? "approve" : "deny");
    });
  };
  act.canAskPassword = [this] {
    const auto& can = context_.host.window().passwordWindow;
    return !can || can();
  };
  act.sendDelivery = [this](const std::string& key, int64_t revision) {
    deliveries_->Act([=](const DeliveriesController& c) { c.send(key, revision); });
  };
  act.refuseDelivery = [this](const std::string& key, int64_t revision) {
    deliveries_->Act([=](const DeliveriesController& c) { c.refuse(key, revision); });
  };
  act.showDelivery = [this](const std::string& text) { ShowDelivery(text); };
  act.openRun = [this](const std::string& run) {
    opener_.Open(run, T_("delivery_review_failed", "Didn’t pass review"));
  };
  cards_ = Gtk::make_managed<RunCards>(std::move(act));
  append(*cards_);
  append(unread_);
  reading_ = MakeNote(T_("bot_agents_requests_unread",
                         "Still reading your agents' requests. Some may be missing here."));
  reading_->set_visible(false);
  append(*reading_);
  set_visible(false);

  const Loops loops = context_.host.loops();
  if (approvals) {
    approvals_ = std::make_unique<ApprovalsHolder>(
        loops, [this](const ApprovalsHolder::SnapshotPtr& snapshot) {
          shownApprovals_ = snapshot ? std::optional(*snapshot) : std::nullopt;
          Draw();
        });
  }
  deliveries_ = std::make_unique<DeliveriesHolder>(
      loops, [this](const DeliveriesHolder::SnapshotPtr& snapshot) {
        shownDeliveries_ = snapshot ? std::optional(*snapshot) : std::nullopt;
        Draw();
      });
  // with nothing to show this is hidden, so the page says when it is in sight
  SetShown(over_.get_mapped());
  sight_ = std::make_unique<InSight>(over_, [this](bool shown) { SetShown(shown); });
  connections_.push_back(context_.host.signal_sidecar().connect([this] { Attach(); }));
  Attach();
}

WaitCards::~WaitCards() {
  for (sigc::connection& connection : connections_) connection.disconnect();
}

void WaitCards::SetShown(bool shown) {
  if (approvals_) approvals_->SetShown(shown);
  deliveries_->SetShown(shown);
}

// What waited for the member before goes with the controllers that read it.
void WaitCards::Attach() {
  shownApprovals_.reset();
  shownDeliveries_.reset();
  delivery_.reset();
  Draw();
  const Attached& attached = context_.host.attached();
  if (!attached.sidecar) {
    if (approvals_) approvals_->Close();
    deliveries_->Close();
    return;
  }
  if (approvals_) {
    approvals_->Open(
        [attached] { return attached.sidecar->openAgentApprovalsViewController(*attached.api); });
  }
  deliveries_->Open(
      [attached] { return attached.sidecar->openDeliveriesViewController(*attached.api); });
}

void WaitCards::Draw() {
  cards_->Begin();
  if (shownApprovals_) {
    for (const auto& approval : ValuesOf(shownApprovals_->approvals)) cards_->Show(approval);
  }
  if (shownDeliveries_) {
    for (const auto& delivery : ValuesOf(shownDeliveries_->deliveries)) cards_->Show(delivery);
  }
  if (cards_->End()) {
    Announce(*this,
             Format(T_("program_status_needs_you", "Needs you ({})"), CountText(cards_->count())));
  }
  // the requests couldn't be read, which is not that there are none
  const bool failed = shownApprovals_ && shownApprovals_->read &&
                      shownApprovals_->read->state == urnet::SidecarReadFailed;
  unread_.Show(failed ? JoinFacts({T_("settings_pending_approvals", "Pending approvals"),
                                   T_("something_went_wrong", "Something went wrong.")})
                      : "",
               Action{T_("retry", "Retry"), [this] {
                        approvals_->Act([](const ApprovalsController& c) { c.retry(); });
                      }});
  // while they are still read, what stands here isn't all of them
  const bool reading = !failed && shownApprovals_ && shownApprovals_->requests_unread;
  reading_->set_visible(reading);
  cards_->set_visible(cards_->count() > 0);
  set_visible(failed || reading || cards_->count() > 0);
}

void WaitCards::ShowDelivery(const std::string& text) {
  delivery_ =
      std::make_unique<LiveSheet>(over_, T_("delivery_request", "The whole request"), [this] {
        // a sheet can't let itself go
        Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_)] {
          if (!alive.expired()) delivery_.reset();
        });
      });
  delivery_->column().append(*MakeExact(text));
  delivery_->present();
}

void WaitCards::ShowSample(const std::optional<Approvals>& approvals,
                           const std::optional<Deliveries>& deliveries) {
  shownApprovals_ = approvals;
  shownDeliveries_ = deliveries;
  Draw();
}

}  // namespace urnw::sidecar::bot
