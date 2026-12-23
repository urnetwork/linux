// What an independent reviewer found in something a run would send (T70, T71): its
// reasons, then what would go out, every value of it. All of it is a model's and the
// run's words. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

namespace urnet {
struct SidecarDeliveryReview;
}

namespace urnw::sidecar::bot {

// For a card: it has no margins of its own.
Gtk::Widget* MakeVerdict(const urnet::SidecarDeliveryReview& review);

}  // namespace urnw::sidecar::bot
