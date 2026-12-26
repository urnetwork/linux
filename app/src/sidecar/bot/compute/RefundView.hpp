// What the question whether to give a credit back to its card shows (T7, Credits): which
// line comes first, whether the amounts stand under it, and what its buttons do. The sdk
// decides all of it; this only reads its state. An answer that was lost is neither a
// failure nor a refund: it says that it isn't known, and may be sent again.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

namespace urnw::sidecar::bot {

struct RefundView {
  enum class Said { Nothing, Unknown, Done, Changed, Spent, NotAllowed, Failed };
  enum class Send { None, Refund, Again, Sending };

  Said said = Said::Nothing;
  bool amounts = false;  // what goes back, and with them the two below
  bool stays = false;    // a part of it stays as credit
  bool after = false;    // what is left to spend after it
  Send send = Send::None;
  bool isOver = false;  // nothing is left to answer: the button that closes says Done
};

// `Refund` is the sdk's SidecarComputeRefund.
template <typename Refund>
RefundView RefundViewOf(const Refund& refund) {
  using Said = RefundView::Said;
  using Send = RefundView::Send;
  RefundView view;
  if (refund.state == "done") {
    view.said = Said::Done;
    view.isOver = true;
    return view;
  }
  // without a revision there is nothing to send
  view.amounts = !refund.revision.empty();
  view.stays = view.amounts && refund.stays_nano_usd > 0;
  view.after = view.amounts && refund.after_known;
  if (view.amounts) view.send = Send::Refund;
  if (refund.state == "sending") {
    view.send = Send::Sending;
  } else if (refund.state == "unknown") {
    view.said = Said::Unknown;
    if (view.amounts) view.send = Send::Again;
  } else if (refund.state == "failed") {
    view.said = refund.error_id == "offer_changed"    ? Said::Changed
                : refund.error_id == "not_refundable" ? Said::Spent
                : refund.error_id == "may_not_refund" ? Said::NotAllowed
                                                      : Said::Failed;
    view.isOver = !view.amounts;
  }
  return view;
}

}  // namespace urnw::sidecar::bot
