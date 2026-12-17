// Per-app exclusion's availability (AppSplit.hpp) and the Exclude apps sheet's
// reading of it (AppSplitPresentation.hpp). On a kernel without nftables
// socket cgroupv2 matching the daemon never emits the urnetwork-exclude
// slice's rules, so excluded apps stay in the tunnel; it only logged that, and
// the sheet went on making "(outside VPN)" launchers. These pin the answer the
// daemon now reports in every status, the wire that carries it, and what the
// sheet makes of it. AppSplitWiringTest.cpp pins the call sites.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include <nlohmann/json.hpp>

#include "AppSplit.hpp"
#include "AppSplitPresentation.hpp"
#include "ControlProtocol.hpp"

namespace {

using urnw::appsplit::Availability;
using urnw::appsplit::HostFacts;
using urnw::appsplit::Reason;
using urnw::appsplit::State;

// A host that runs the unified hierarchy alone and has nft, as the daemon
// finds it once it checked; each case changes one fact.
HostFacts CheckedHost() {
  HostFacts facts;
  facts.cgroupV2Only = true;
  facts.checked = true;
  facts.nftInstalled = true;
  facts.socketCgroupMatch = true;
  return facts;
}

// The status a daemon with `facts` serves, through the wire and back.
urnw::ctl::StatusReply ServedStatus(const HostFacts& facts) {
  urnw::ctl::StatusReply status;
  urnw::appsplit::ReportInto(status, urnw::appsplit::StateFor(facts));
  return nlohmann::json(status).get<urnw::ctl::StatusReply>();
}

}  // namespace

// The root cause: a kernel that rejects nftables `socket cgroupv2` matching.
// The daemon's status says per-app exclusion is unavailable, and why, and the
// app reads that back; before, the status said nothing and the sheet drew
// exclusion as working.
UR_TEST(AppSplit_UnsupportedKernelIsReportedUnavailable) {
  HostFacts facts = CheckedHost();
  facts.socketCgroupMatch = false;
  const State state = urnw::appsplit::StateFor(facts);
  UR_EXPECT_TRUE(state.availability == Availability::Unavailable);
  UR_EXPECT_TRUE(state.reason == Reason::SocketCgroupUnsupported);

  urnw::ctl::StatusReply status;
  urnw::appsplit::ReportInto(status, state);
  const nlohmann::json wire = status;
  UR_EXPECT_TRUE(wire.value("app_split", "") == "unavailable");
  UR_EXPECT_TRUE(wire.value("app_split_reason", "") == "socket_cgroup_unsupported");

  const State read = urnw::appsplit::FromStatus(ServedStatus(facts));
  UR_EXPECT_TRUE(read == state);
  UR_EXPECT_TRUE(urnw::appsplit::ShowsUnavailableNotice(read));
  UR_EXPECT_FALSE(urnw::appsplit::CanAddExclusion(read.availability));
}

// Each fact the daemon learns, and the order they answer in: the hierarchy is
// known before nftables is asked, and after a check the first missing piece is
// the reason.
UR_TEST(AppSplit_StateFollowsTheHostFacts) {
  UR_EXPECT_TRUE(urnw::appsplit::StateFor(CheckedHost()) ==
                 (State{Availability::Available, Reason::None}));

  // nothing checked yet: unknown, never available
  HostFacts unchecked;
  unchecked.cgroupV2Only = true;
  UR_EXPECT_TRUE(urnw::appsplit::StateFor(unchecked) == State{});

  // not the unified hierarchy alone: known at construction, checked or not
  HostFacts hybrid;
  UR_EXPECT_TRUE(urnw::appsplit::StateFor(hybrid) ==
                 (State{Availability::Unavailable, Reason::NotCgroupV2}));
  hybrid = CheckedHost();
  hybrid.cgroupV2Only = false;
  UR_EXPECT_TRUE(urnw::appsplit::StateFor(hybrid) ==
                 (State{Availability::Unavailable, Reason::NotCgroupV2}));

  HostFacts noNft = CheckedHost();
  noNft.nftInstalled = false;
  noNft.socketCgroupMatch = false;
  UR_EXPECT_TRUE(urnw::appsplit::StateFor(noNft) ==
                 (State{Availability::Unavailable, Reason::NftMissing}));

  // the kernel took the match but refused the slice's rules (no nftables NAT)
  HostFacts refused = CheckedHost();
  refused.rulesRefused = true;
  UR_EXPECT_TRUE(urnw::appsplit::StateFor(refused) ==
                 (State{Availability::Unavailable, Reason::RulesRefused}));
  refused.rulesRefused = false;  // a later install carried a slice
  UR_EXPECT_TRUE(urnw::appsplit::StateFor(refused).availability == Availability::Available);
}

// Every answer survives the wire, and what an older daemon or a redacted
// status sends reads as unknown, which draws the sheet as before.
UR_TEST(AppSplit_WireReadsBackAndOlderDaemonsReadUnknown) {
  for (const State state : {State{}, State{Availability::Available, Reason::None},
                            State{Availability::Unavailable, Reason::NotCgroupV2},
                            State{Availability::Unavailable, Reason::NftMissing},
                            State{Availability::Unavailable, Reason::SocketCgroupUnsupported},
                            State{Availability::Unavailable, Reason::RulesRefused}}) {
    urnw::ctl::StatusReply status;
    urnw::appsplit::ReportInto(status, state);
    const auto back = nlohmann::json(status).get<urnw::ctl::StatusReply>();
    UR_EXPECT_TRUE(urnw::appsplit::FromStatus(back) == state);
  }

  // a daemon that predates the fields
  nlohmann::json older = urnw::ctl::StatusReply{};
  older.erase("app_split");
  older.erase("app_split_reason");
  UR_EXPECT_TRUE(urnw::appsplit::FromStatus(older.get<urnw::ctl::StatusReply>()) == State{});

  // another user's session: the daemon names nothing of it
  HostFacts facts = CheckedHost();
  facts.socketCgroupMatch = false;
  urnw::ctl::StatusReply full;
  urnw::appsplit::ReportInto(full, urnw::appsplit::StateFor(facts));
  UR_EXPECT_TRUE(urnw::appsplit::FromStatus(urnw::ctl::RedactStatusForForeignUid(full)) ==
                 State{});

  // spellings this build does not know
  UR_EXPECT_TRUE(urnw::appsplit::FromWire("maybe", "socket_cgroup_unsupported") == State{});
  UR_EXPECT_TRUE(urnw::appsplit::FromWire("unavailable", "a_later_reason") ==
                 (State{Availability::Unavailable, Reason::SocketCgroupUnsupported}));
  UR_EXPECT_TRUE(urnw::appsplit::FromWire("available", "nft_missing") ==
                 (State{Availability::Available, Reason::None}));
}

// While unavailable no launcher is made: an app without one offers no switch,
// a launcher already made is kept and its switch only turns off, and the
// notice shows. Unknown and available draw the sheet as before.
UR_TEST(AppSplit_UnavailableSheetMakesNoNewLauncher) {
  using urnw::appsplit::AllowsChange;
  using urnw::appsplit::SwitchSensitive;
  const Availability unavailable = Availability::Unavailable;
  UR_EXPECT_FALSE(SwitchSensitive(unavailable, /*hasCopy=*/false, /*appInstalled=*/true));
  UR_EXPECT_TRUE(SwitchSensitive(unavailable, /*hasCopy=*/true, /*appInstalled=*/true));
  UR_EXPECT_FALSE(AllowsChange(unavailable, /*excluded=*/true, /*appInstalled=*/true));
  UR_EXPECT_TRUE(AllowsChange(unavailable, /*excluded=*/false, /*appInstalled=*/true));
  UR_EXPECT_TRUE(urnw::appsplit::ShowsUnavailableNotice(
      State{unavailable, Reason::SocketCgroupUnsupported}));

  for (const Availability drawnAsBefore : {Availability::Unknown, Availability::Available}) {
    UR_EXPECT_TRUE(urnw::appsplit::CanAddExclusion(drawnAsBefore));
    UR_EXPECT_TRUE(SwitchSensitive(drawnAsBefore, false, true));
    UR_EXPECT_TRUE(SwitchSensitive(drawnAsBefore, true, true));
    UR_EXPECT_TRUE(AllowsChange(drawnAsBefore, true, true));
    UR_EXPECT_FALSE(urnw::appsplit::ShowsUnavailableNotice(State{drawnAsBefore, Reason::None}));
  }

  // a copy whose app is gone can be removed, and never made again
  for (const Availability any :
       {Availability::Unknown, Availability::Available, Availability::Unavailable}) {
    UR_EXPECT_TRUE(SwitchSensitive(any, /*hasCopy=*/true, /*appInstalled=*/false));
    UR_EXPECT_FALSE(SwitchSensitive(any, /*hasCopy=*/false, /*appInstalled=*/false));
    UR_EXPECT_FALSE(AllowsChange(any, /*excluded=*/true, /*appInstalled=*/false));
  }
}
