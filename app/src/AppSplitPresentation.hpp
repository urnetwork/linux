// The Exclude apps sheet and its Settings row, drawn from per-app exclusion's
// availability on this machine (AppSplit.hpp, which urnetworkd reports and
// SettingsPage::SetAppSplit hands on). Windows' twin is
// App/AppSplitPresentation.h. Pure C++17, so tests/AppSplitTest.cpp runs the
// code the sheet runs.
//
// Unavailable: excluded apps cannot leave outside the tunnel here (a kernel
// without nftables socket cgroupv2 matching, most often). Nothing may make a
// new "(outside VPN)" launcher, so an app without one offers no switch. A
// launcher already made is kept, as Windows keeps a rule, and can only be
// removed: its switch turns off and stays off. The sheet says the feature is
// not available, and why, in place of its note on what a launcher does, and
// the Settings row says it under its title.
//
// Unknown (nothing checked yet, or a daemon too old to say) and Available draw
// the sheet as before this existed.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "AppSplit.hpp"

namespace urnw::appsplit {

// Whether a new launcher copy may be written.
inline bool CanAddExclusion(Availability availability) {
  return availability != Availability::Unavailable;
}

// Whether an app's switch takes input. `hasCopy`: its launcher copy exists
// (the switch is on). `appInstalled`: the app the copy is made from is still
// offered (false for a copy whose app is gone). A copy can always be removed;
// one can be made only for an app still installed, and only while it can take
// effect.
inline bool SwitchSensitive(Availability availability, bool hasCopy, bool appInstalled) {
  return hasCopy || (appInstalled && CanAddExclusion(availability));
}

// Whether turning an app's switch to `excluded` may be written: what
// SwitchSensitive offers, for a change that reaches the switch anyway (a
// keyboard toggle, a row drawn before the availability moved). Removing never
// makes a launcher, so it is always allowed.
inline bool AllowsChange(Availability availability, bool excluded, bool appInstalled) {
  return !excluded || (appInstalled && CanAddExclusion(availability));
}

// The sheet's notice in place of its launcher note, and the line under the
// Settings row in place of its own: shown while unavailable. The text is
// app_split_unavailable over app_split_unavailable_linux_note.
inline bool ShowsUnavailableNotice(const State& state) {
  return state.availability == Availability::Unavailable;
}

}  // namespace urnw::appsplit
