// The App split rules row, drawn from per-app rules' availability on this
// machine (AppSplit.hpp, which urnetworkd reports and SettingsPage::
// SetAppSplit hands on). Windows' twin is App/AppSplitPresentation.h. Pure
// C++17, so tests/AppSplitTest.cpp runs the code the row runs.
//
// Unavailable: app rules cannot take effect here (a kernel without nftables
// socket cgroupv2 matching, most often), and the Settings row says so under
// its title. What the sheet then offers is the sdk's (AppSplitViewController:
// a row only its own mode, so a rule can be removed and none made), and no new
// launcher is written (ExcludeLauncher.hpp PlanCopies, canWrite). Unknown
// (nothing checked yet, or a daemon too old to say) and Available draw the row
// as before this existed.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "AppSplit.hpp"

namespace urnw::appsplit {

// The line under the Settings row in place of its own: shown while
// unavailable. The text is app_split_unavailable (the sheet draws the
// controller's Availability with app_split_unavailable_linux_note under it).
inline bool ShowsUnavailableNotice(const State& state) {
  return state.availability == Availability::Unavailable;
}

}  // namespace urnw::appsplit
