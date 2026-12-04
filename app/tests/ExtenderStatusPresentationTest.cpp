// The extender panel's reading of ExtenderStatus: the gossip state to color
// and label mapping, the active ring set and the "N of M" figures
// (EXTENDER.md K4/K5), with Windows' rules for no status, an entry with no
// address and a count with nothing usable.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>
#include <vector>

#include "ExtenderStatusPresentation.hpp"

using urnw::extender::Entry;
using urnw::extender::GossipState;
using urnw::extender::GossipStateFor;
using urnw::extender::kMaxPanelRings;
using urnw::extender::Panel;
using urnw::extender::PanelFor;
using urnw::extender::StatusDot;

namespace {
std::vector<Entry> TwoActiveOneIdle() {
  return {
      Entry{"192.0.2.1", "3cdd67", 2},
      Entry{"198.51.100.7", "a1b2c3", 0},
      Entry{"2001:db8::1", "dd4f3c", 1},
  };
}
}  // namespace

// The three SDK words map to the three dots; anything else -- including the
// empty string an older SDK sends -- is RED. Green would claim a mesh that may
// not exist.
UR_TEST(ExtenderStatus_GossipStateMapsToTheThreeDots) {
  UR_EXPECT_TRUE(GossipStateFor("connected") == GossipState::Connected);
  UR_EXPECT_TRUE(GossipStateFor("connecting") == GossipState::Connecting);
  UR_EXPECT_TRUE(GossipStateFor("disconnected") == GossipState::Disconnected);
  UR_EXPECT_TRUE(GossipStateFor("") == GossipState::Disconnected);
  UR_EXPECT_TRUE(GossipStateFor("degraded") == GossipState::Disconnected);
  UR_EXPECT_TRUE(GossipStateFor("Connected") == GossipState::Disconnected);  // case matters

  UR_EXPECT_TRUE(urnw::extender::DotFor(GossipState::Connected) == StatusDot::Green);
  UR_EXPECT_TRUE(urnw::extender::DotFor(GossipState::Connecting) == StatusDot::Yellow);
  UR_EXPECT_TRUE(urnw::extender::DotFor(GossipState::Disconnected) == StatusDot::Red);
}

// The label keys are the store's, and the yellow state's key is NOT
// "connecting" -- the store carries it as gossip_connecting.
UR_TEST(ExtenderStatus_StateLabelsAreTheStoreKeys) {
  const Panel connected = PanelFor({}, 0, 0, "connected", 0);
  UR_EXPECT_TRUE(std::string(connected.stateLabelKey()) == "connected");
  UR_EXPECT_TRUE(std::string(connected.stateLabelEnglish()) == "Connected");

  const Panel connecting = PanelFor({}, 0, 0, "connecting", 0);
  UR_EXPECT_TRUE(std::string(connecting.stateLabelKey()) == "gossip_connecting");
  UR_EXPECT_TRUE(std::string(connecting.stateLabelEnglish()) == "Connecting");

  const Panel disconnected = PanelFor({}, 0, 0, "disconnected", 0);
  UR_EXPECT_TRUE(std::string(disconnected.stateLabelKey()) == "disconnected");
  UR_EXPECT_TRUE(std::string(disconnected.stateLabelEnglish()) == "Disconnected");
}

// No status at all (no session) is read as the empty status, as Windows reads
// its default view: the disconnected network, a red dot, "0 of 0" drawn faint
// and no rings. The panel shows it rather than hiding.
UR_TEST(ExtenderStatus_NoStatusReadsAsTheDisconnectedNetwork) {
  const Panel none = PanelFor({}, 0, 0, std::string(), 0);
  UR_EXPECT_TRUE(none.gossip == GossipState::Disconnected);
  UR_EXPECT_TRUE(none.dot() == StatusDot::Red);
  UR_EXPECT_TRUE(std::string(none.stateLabelKey()) == "disconnected");
  UR_EXPECT_EQ(0, static_cast<int>(none.ringColorHexes.size()));
  UR_EXPECT_EQ(0, none.active);
  UR_EXPECT_EQ(0, none.reserve);
  UR_EXPECT_EQ(0, none.eventsPerMinute);
  UR_EXPECT_TRUE(none.countFaint());
}

// "0 of 0" is faint so it does not read as a figure to act on; anything usable
// is drawn muted.
UR_TEST(ExtenderStatus_TheCountIsFaintOnlyWithNothingUsable) {
  UR_EXPECT_TRUE(PanelFor({}, 0, 0, "connected", 0).countFaint());
  UR_EXPECT_FALSE(PanelFor({}, 0, 9, "connected", 0).countFaint());
  UR_EXPECT_FALSE(PanelFor(TwoActiveOneIdle(), 2, 9, "connected", 0).countFaint());
}

// An entry with no address is not an extender, so it gets no ring, whatever
// it says about traffic; the figures still come from the counts.
UR_TEST(ExtenderStatus_AnEntryWithNoAddressIsNotARing) {
  const Panel panel = PanelFor({Entry{"", "3cdd67", 3}, Entry{"192.0.2.1", "dd4f3c", 1}}, 2, 2,
                               "connected", 0);
  UR_EXPECT_EQ(1, static_cast<int>(panel.ringColorHexes.size()));
  UR_EXPECT_TRUE(panel.ringColorHexes[0] == "dd4f3c");
  UR_EXPECT_EQ(2, panel.active);
}

// A ring per extender CARRYING TRAFFIC, in the SDK's order and color. An idle
// directory entry is reserve, not a ring.
UR_TEST(ExtenderStatus_RingsAreTheInUseExtendersInOrder) {
  const Panel panel = PanelFor(TwoActiveOneIdle(), 2, 9, "connected", 4);
  UR_EXPECT_EQ(2, static_cast<int>(panel.ringColorHexes.size()));
  UR_EXPECT_TRUE(panel.ringColorHexes[0] == "3cdd67");
  UR_EXPECT_TRUE(panel.ringColorHexes[1] == "dd4f3c");
  UR_EXPECT_EQ(0, panel.hiddenRings);
  UR_EXPECT_EQ(2, panel.active);
  UR_EXPECT_EQ(9, panel.reserve);
  UR_EXPECT_EQ(4, panel.eventsPerMinute);
}

// The FIGURES come from the status counts, not from the entry list: K5 defines
// ActiveCount and ReserveCount as the authority, and a truncated extender list
// must not silently restate the count.
UR_TEST(ExtenderStatus_FiguresComeFromTheCountsNotTheEntries) {
  const Panel panel = PanelFor(TwoActiveOneIdle(), 5, 40, "connected", 0);
  UR_EXPECT_EQ(2, static_cast<int>(panel.ringColorHexes.size()));
  UR_EXPECT_EQ(5, panel.active);
  UR_EXPECT_EQ(40, panel.reserve);
}

// A negative figure is a bug elsewhere; "-1 of 3" is not something a user can
// read, so everything clamps at zero.
UR_TEST(ExtenderStatus_NegativeCountsClampToZero) {
  const Panel panel = PanelFor({}, -1, -7, "connected", -3);
  UR_EXPECT_EQ(0, panel.active);
  UR_EXPECT_EQ(0, panel.reserve);
  UR_EXPECT_EQ(0, panel.eventsPerMinute);
}

// A runaway status cannot build an unbounded row of widgets; the overflow is
// counted, and the figures beside the rings still state the real number.
UR_TEST(ExtenderStatus_RingsAreCapped) {
  std::vector<Entry> many;
  for (int i = 0; i < kMaxPanelRings + 5; ++i) many.push_back(Entry{"192.0.2.1", "3cdd67", 1});
  const Panel panel = PanelFor(many, kMaxPanelRings + 5, kMaxPanelRings + 5, "connected", 0);
  UR_EXPECT_EQ(kMaxPanelRings, static_cast<int>(panel.ringColorHexes.size()));
  UR_EXPECT_EQ(5, panel.hiddenRings);
  UR_EXPECT_EQ(kMaxPanelRings + 5, panel.active);
}

// An extender with no color still gets its ring: the count of rings must match
// the count of live extenders whatever the SDK filled in.
UR_TEST(ExtenderStatus_ColorlessActiveExtenderStillRings) {
  const Panel panel = PanelFor({Entry{"192.0.2.1", "", 1}}, 1, 1, "connecting", 0);
  UR_EXPECT_EQ(1, static_cast<int>(panel.ringColorHexes.size()));
  UR_EXPECT_TRUE(panel.ringColorHexes[0].empty());
  UR_EXPECT_TRUE(panel.dot() == StatusDot::Yellow);
}

// sdk EXTENDER-ALWAYS.md: the status's word that no extender is reachable is
// part of the reading, so a change of it alone redraws the panel.
UR_TEST(ExtenderStatus_NoExtenderReachableIsPartOfTheReading) {
  const Panel reachable = PanelFor({}, 0, 0, "disconnected", 0);
  const Panel unreachable = PanelFor({}, 0, 0, "disconnected", 0, true);
  UR_EXPECT_FALSE(reachable.noExtenderReachable);
  UR_EXPECT_TRUE(unreachable.noExtenderReachable);
  UR_EXPECT_TRUE(reachable != unreachable);
}

// With no device the always use extenders switch is off and insensitive: no
// device takes its write. A device's answer shows it and enables it.
UR_TEST(ExtenderStatus_AlwaysUseExtendersFollowsTheDevicesAnswer) {
  using urnw::extender::AlwaysUseExtendersToggle;
  const AlwaysUseExtendersToggle none;
  UR_EXPECT_FALSE(none.on);
  UR_EXPECT_FALSE(none.enabled);
  const AlwaysUseExtendersToggle seeded = none.Seeded(true);
  UR_EXPECT_TRUE(seeded.on);
  UR_EXPECT_TRUE(seeded.enabled);
  const AlwaysUseExtendersToggle gone = seeded.Seeded(std::nullopt);
  UR_EXPECT_FALSE(gone.on);
  UR_EXPECT_FALSE(gone.enabled);
}

// The device's answer and a tap hold until a status agrees: a status from
// before a tap, or the last one the remote knew before a queued write reached
// urnetworkd, does not turn the switch back. Then statuses are followed.
UR_TEST(ExtenderStatus_AlwaysUseExtendersHoldsUntilAStatusAgrees) {
  using urnw::extender::AlwaysUseExtendersToggle;
  const AlwaysUseExtendersToggle seeded = AlwaysUseExtendersToggle{}.Seeded(true);
  UR_EXPECT_TRUE(seeded.WithStatus(false).on);
  const AlwaysUseExtendersToggle agreed = seeded.WithStatus(false).WithStatus(true);
  UR_EXPECT_TRUE(agreed.on);
  UR_EXPECT_FALSE(agreed.held.has_value());
  UR_EXPECT_FALSE(agreed.WithStatus(false).on);

  const AlwaysUseExtendersToggle tapped = AlwaysUseExtendersToggle{}.Seeded(false).Tapped(true);
  UR_EXPECT_TRUE(tapped.on);
  UR_EXPECT_TRUE(tapped.enabled);
  UR_EXPECT_TRUE(tapped.WithStatus(false).on);
  // the latest tap wins over the status of the one before it
  UR_EXPECT_FALSE(tapped.Tapped(false).WithStatus(true).on);
}

// "No extender reachable" shows only with the switch on, and a switch just
// turned off drops it at once.
UR_TEST(ExtenderStatus_NoExtenderReachableShowsOnlyWithTheSwitchOn) {
  using urnw::extender::AlwaysUseExtendersToggle;
  const AlwaysUseExtendersToggle on = AlwaysUseExtendersToggle{}.Seeded(true);
  UR_EXPECT_TRUE(on.NoExtenderReachableShown(true));
  UR_EXPECT_FALSE(on.NoExtenderReachableShown(false));
  UR_EXPECT_FALSE(on.Tapped(false).NoExtenderReachableShown(true));
  UR_EXPECT_FALSE(AlwaysUseExtendersToggle{}.NoExtenderReachableShown(true));
}
