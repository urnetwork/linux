// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/RefundSheet.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/compute/RefundView.hpp"

namespace urnw::sidecar::bot {
namespace {

using Said = RefundView::Said;
using Send = RefundView::Send;

std::string Balance(int64_t nanoUsd) { return MoneyText(nanoUsd, Money::Balance); }

std::string FailedWords(Said said) {
  switch (said) {
    case Said::Changed:
      return T_("compute_refund_changed", "The amount changed, so nothing was refunded yet.");
    case Said::Spent:
      return T_("compute_refund_none", "Nothing of this credit can be refunded now.");
    case Said::NotAllowed:
      return T_("compute_refund_not_allowed",
                "Only an Owner or a Billing admin can refund a credit.");
    case Said::Failed:
      return T_("compute_refund_failed", "The refund didn’t go through. Nothing was changed.");
    case Said::Nothing:
    case Said::Unknown:
    case Said::Done:
      break;
  }
  return {};
}

void Say(Gtk::Label& label, bool shows, const std::string& words) {
  if (shows) SetWords(label, words);
  label.set_visible(shows);
}

}  // namespace

RefundSheet::RefundSheet(Gtk::Widget& over, std::function<void(const std::string&)> send,
                         std::function<void()> left)
    : LiveSheet(over, T_("compute_refund_title", "Refund this credit?"), std::move(left)),
      send_(std::move(send)) {
  column().append(failed_);
  for (Gtk::Label** line : {&said_, &card_, &stays_, &after_}) {
    *line = MakeWords({});
    (*line)->set_visible(false);
    column().append(**line);
  }
  leave_ = FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] { close(); });
  act_ = FootButtonOf(foot_, ButtonKind::Primary, T_("compute_refund", "Refund"), [this] {
    if (!revision_.empty()) send_(revision_);
  });
  SetFoot(foot_);
  // so that Return alone refunds nothing
  set_focus(*leave_);
}

void RefundSheet::Show(const urnet::SidecarComputeRefund& refund) {
  const RefundView view = RefundViewOf(refund);
  const std::string amount = Balance(refund.amount_nano_usd);
  revision_ = refund.revision;

  failed_.Show(FailedWords(view.said));
  const std::string said =
      view.said == Said::Done
          ? Format(T_("compute_refund_done",
                      "{} refunded. It’s on its way to the card that paid for it. The card "
                      "company decides when it shows there."),
                   amount)
      : view.said == Said::Unknown
          ? std::string(T_("compute_refund_unknown",
                           "We don’t know yet if the refund went through. Trying again is safe: "
                           "a credit is never refunded twice."))
          : std::string();
  const bool isNew = !said.empty() && (!said_->get_visible() || said_->get_text().raw() != said);
  Say(*said_, !said.empty(), said);
  if (isNew) Announce(*this, said);
  Say(*card_, view.amounts,
      Format(T_("compute_refund_card",
                "{} goes back to the card that paid for it. The card company decides when it "
                "shows there."),
             amount));
  Say(*stays_, view.stays,
      Format(T_("compute_refund_stays",
                "{} stays in the balance, because it’s in use or set aside. A credit can be "
                "refunded only once, so this part can’t be refunded later."),
             Balance(refund.stays_nano_usd)));
  Say(*after_, view.after,
      Format(T_("compute_refund_after", "{} of compute is left after that."),
             Balance(refund.after_nano_usd)));

  leave_->set_label(view.isOver ? T_("done", "Done") : T_("cancel", "Cancel"));
  WrapButton(*leave_);
  act_->set_label(view.send == Send::Again
                      ? std::string(T_("try_again", "Try again"))
                      : Format(T_("compute_refund_act", "Refund {}"), amount));
  WrapButton(*act_);
  act_->set_visible(view.send != Send::None);
  SetButtonBusy(*act_, view.send == Send::Sending);
  if (state_ != refund.state) {
    state_ = refund.state;
    leave_->grab_focus();
  }
}

StoreRefundSheet::StoreRefundSheet(Gtk::Widget& over, const std::string& refundBy,
                                   std::function<void(const std::string&)> open)
    : LiveSheet(over, T_("compute_refund", "Refund"), {}) {
  const bool isApple = refundBy == urnet::SidecarComputeRefundByAppStore;
  column().append(*MakeWords(
      isApple ? T_("compute_refund_app_store",
                   "This credit was bought in the App Store. Apple decides about the refund and "
                   "pays it.")
              : T_("compute_refund_google_play",
                   "This credit was bought in Google Play. Google decides about the refund and "
                   "pays it.")));
  const std::string address = isApple ? urnet::SidecarComputeRefundAppStoreUrl
                                      : urnet::SidecarComputeRefundGooglePlayUrl;
  FootButtonOf(foot_, ButtonKind::Primary,
               isApple ? T_("compute_refund_app_store_open", "Ask Apple")
                       : T_("compute_refund_google_play_open", "Ask Google"),
               [this, address, open = std::move(open)] {
                 open(address);
                 close();
               });
  SetFoot(foot_);
}

}  // namespace urnw::sidecar::bot
