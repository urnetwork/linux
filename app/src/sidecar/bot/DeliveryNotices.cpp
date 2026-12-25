// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/DeliveryNotices.hpp"

#include "I18n.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kNotice = "bot-delivery-review";

}  // namespace

DeliveryNotices::DeliveryNotices(Host& host, Notices& notices)
    : notices_(notices),
      following_(
          host,
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openDeliveriesViewController(api);
          },
          [this](const urnet::SidecarDeliveriesSnapshot* snapshot) {
            if (snapshot) {
              Tell(*snapshot);
            } else {
              // the next controller counts from the start
              told_ = 0;
            }
          }) {}

void DeliveryNotices::Tell(const urnet::SidecarDeliveriesSnapshot& snapshot) {
  if (!snapshot.has_notice) {
    if (shown_) notices_.Withdraw(kNotice);
    shown_ = false;
    return;
  }
  // one that was told is not told again; where no desktop took it, the next answer tells it
  if (snapshot.notice_id == told_) return;
  if (!notices_.Post(kNotice, T_("delivery_review_failed", "Didn’t pass review"), {}, Section::Bot,
                     FeedRoute()))
    return;
  told_ = snapshot.notice_id;
  shown_ = true;
}

}  // namespace urnw::sidecar::bot
