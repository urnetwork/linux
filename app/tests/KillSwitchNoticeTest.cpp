// The status the kill switch notice reads (owner, 2026-12-07): the page's
// reading in the sdk's words (health::SdkStatusToken), which the Connect page
// passes to the sdk's rule, urnet::killSwitchNoticeVisible, with the stored
// kill switch (KillSwitchNoticeWiringTest.cpp reads that call). The rule shows
// the notice only for DISCONNECTED, so this pins when the page says it: with
// nothing to disconnect from and no teardown in flight, whatever the headline
// says, and never over a session, whatever its controller says.
//
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "Health.hpp"
#include "TestHarness.hpp"

namespace {

using urnw::health::Signals;
using urnw::health::SdkStatus;
using urnw::health::SdkStatusToken;

// A session that is up: a destination selected and the tunnel bound.
Signals SessionWith(SdkStatus sdk) {
  Signals s;
  s.sdk = sdk;
  s.destinationSelected = true;
  s.tunnelBound = true;
  return s;
}

void ExpectToken(const char* expected, const Signals& s, const char* what) {
  const std::string token = SdkStatusToken(s);
  if (token != expected) {
    UR_FAIL(std::string(what) + ": expected " + expected + ", got " + token);
  }
}

}  // namespace

// Nothing to disconnect from: DISCONNECTED, whatever the controller last said
// and whatever the headline says over it.
UR_TEST(KillSwitchNotice_NothingToDisconnectFromIsDisconnected) {
  for (const SdkStatus sdk : {SdkStatus::Unknown, SdkStatus::Disconnected, SdkStatus::Connecting,
                              SdkStatus::DestinationSet, SdkStatus::Connected, SdkStatus::Failed}) {
    Signals idle;
    idle.sdk = sdk;
    ExpectToken("DISCONNECTED", idle, "no destination, no tunnel");

    // a destination left selected with no tunnel bound is a leftover
    Signals leftover = idle;
    leftover.destinationSelected = true;
    ExpectToken("DISCONNECTED", leftover, "a destination with no tunnel");
  }

  // an out of balance account with no session: the headline says Blocked, the
  // network is still disconnected
  Signals blocked;
  blocked.insufficientBalance = true;
  UR_EXPECT_TRUE(urnw::health::Render(blocked).state == urnw::health::State::Blocked);
  ExpectToken("DISCONNECTED", blocked, "out of balance with no session");
}

// A session is never DISCONNECTED: the controller's status, and CONNECTING
// while it has said nothing of the session or still says DISCONNECTED.
UR_TEST(KillSwitchNotice_ASessionIsNeverDisconnected) {
  ExpectToken("CONNECTING", SessionWith(SdkStatus::Unknown), "a session, no status yet");
  ExpectToken("CONNECTING", SessionWith(SdkStatus::Disconnected), "a session, a stale DISCONNECTED");
  ExpectToken("CONNECTING", SessionWith(SdkStatus::Connecting), "a session connecting");
  ExpectToken("DESTINATION_SET", SessionWith(SdkStatus::DestinationSet), "a session, destination set");
  ExpectToken("CONNECTED", SessionWith(SdkStatus::Connected), "a session connected");
  ExpectToken("CONNECT_FAILED", SessionWith(SdkStatus::Failed), "a session whose window failed");

  Signals blocked = SessionWith(SdkStatus::Connected);
  blocked.insufficientBalance = true;
  ExpectToken("CONNECTED", blocked, "out of balance over a session");
}

// A teardown the user asked for is still a connection until it reads down.
UR_TEST(KillSwitchNotice_ATeardownInFlightIsNotDisconnectedYet) {
  Signals ending = SessionWith(SdkStatus::Connected);
  ending.disconnectRequested = true;
  ExpectToken("CONNECTED", ending, "a teardown over a live session");

  Signals readsDown;
  readsDown.disconnectRequested = true;
  ExpectToken("CONNECTING", readsDown, "a teardown not settled yet");
}

// Every token is one the sdk knows, and reads back as the status it names.
UR_TEST(KillSwitchNotice_TheTokensAreTheSdks) {
  const std::vector<Signals> readings = {
      Signals{},
      SessionWith(SdkStatus::Unknown),
      SessionWith(SdkStatus::Connecting),
      SessionWith(SdkStatus::DestinationSet),
      SessionWith(SdkStatus::Connected),
      SessionWith(SdkStatus::Failed),
  };
  for (const Signals& s : readings) {
    const SdkStatus parsed = urnw::health::ParseSdkStatus(SdkStatusToken(s));
    UR_EXPECT_TRUE(parsed != SdkStatus::Unknown);
    // DISCONNECTED exactly when there is nothing to disconnect from
    UR_EXPECT_TRUE((parsed == SdkStatus::Disconnected) == !urnw::health::SessionUp(s));
  }
}
