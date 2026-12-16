// The connect status row's decision table, pinned.
//
// This defect was reported FOUR times and survived three fixes, every one of
// which added a condition to ApplyConnectStatus and none of which was
// exercised by anything. The table below is the review that did not happen:
// every row states an input combination and the exact three channels it must
// produce, so a change that moves one channel without the others fails here
// rather than on the owner's screen.
//
// Connected, "Finding providers…", the degrade hold and "Connection degraded"
// are the sdk's (ConnectSnapshot.DisplayState; owner, 2026-12-08: "Extras for
// all apps"), as is the main control's rule (urnet::connectMainControlFor):
// the sdk's tests pin those, and this table pins that the row draws them.
//
// SPDX-License-Identifier: MPL-2.0
#include "Health.hpp"
#include "TestHarness.hpp"

#include <string>

namespace {

using namespace urnw::health;

// A session that is up: a destination is selected AND the daemon's tunnel is
// still ours. Everything the row can say beyond "Disconnected" needs this.
Signals Session(Display display, SdkStatus sdk = SdkStatus::Connecting) {
  Signals s;
  s.sdk = sdk;
  s.display = display;
  s.destinationSelected = true;
  s.tunnelBound = true;
  return s;
}

// The tone the sdk gives a row with this dot (ConnectDotTone*), so a row reads
// as the page draws it: Render's dot for this platform's own states, the sdk's
// tone for the rest (the sdk's tests pin which tone each display state takes).
const char* ToneOf(Dot dot) {
  switch (dot) {
    case Dot::Green:
      return "CONNECTED";
    case Dot::Connecting:
      return "CONNECTING";
    case Dot::Coral:
      return "FAILURE";
    case Dot::Idle:
    case Dot::Amber:
      break;
  }
  return "IDLE";
}

// Assert all three channels of one row at once. Taking them together is the
// point: three previous fixes moved the headline without the hero, or the
// hero without the headline.
void ExpectRow(const char* what, const Signals& in, State state, const char* textEnglish, Dot dot,
               Hero hero) {
  const Reading r = WithTone(Render(in), ToneOf(dot));
  if (r.state != state) UR_FAIL(std::string(what) + ": wrong state");
  if (std::string(r.textEnglish) != textEnglish) {
    UR_FAIL(std::string(what) + ": headline is \"" + r.textEnglish + "\", expected \"" +
            textEnglish + "\"");
  }
  if (r.dot != dot) UR_FAIL(std::string(what) + ": wrong dot");
  if (r.hero != hero) UR_FAIL(std::string(what) + ": wrong hero pose");
}

}  // namespace

// ---- the vocabulary --------------------------------------------------------

UR_TEST(sdkStatusParsesTheControllersOwnAlphabet) {
  UR_EXPECT_TRUE(ParseSdkStatus("CONNECTED") == SdkStatus::Connected);
  UR_EXPECT_TRUE(ParseSdkStatus("connected") == SdkStatus::Connected);
  UR_EXPECT_TRUE(ParseSdkStatus("CONNECTING") == SdkStatus::Connecting);
  UR_EXPECT_TRUE(ParseSdkStatus("DESTINATION_SET") == SdkStatus::DestinationSet);
  UR_EXPECT_TRUE(ParseSdkStatus("CONNECT_FAILED") == SdkStatus::Failed);
  UR_EXPECT_TRUE(ParseSdkStatus("DISCONNECTED") == SdkStatus::Disconnected);
  // UNKNOWN IS NOT DISCONNECTED. An empty or unrecognised token is the absence
  // of evidence, and reading it as "not connected" is how a carrying tunnel
  // gets a "Disconnected" headline the instant a controller is reopened.
  UR_EXPECT_TRUE(ParseSdkStatus("") == SdkStatus::Unknown);
  UR_EXPECT_TRUE(ParseSdkStatus("WAT") == SdkStatus::Unknown);
}

// The sdk's ConnectDisplay* values, and nothing else.
UR_TEST(displayParsesTheSdksDisplayStates) {
  UR_EXPECT_TRUE(ParseDisplay("CONNECTED") == Display::Connected);
  UR_EXPECT_TRUE(ParseDisplay("FINDING_PROVIDERS") == Display::FindingProviders);
  UR_EXPECT_TRUE(ParseDisplay("CONNECTING") == Display::Connecting);
  UR_EXPECT_TRUE(ParseDisplay("DEGRADED") == Display::Degraded);
  UR_EXPECT_TRUE(ParseDisplay("FAILED") == Display::Failed);
  UR_EXPECT_TRUE(ParseDisplay("DISCONNECTED") == Display::Disconnected);
  UR_EXPECT_TRUE(ParseDisplay("") == Display::Unknown);
  UR_EXPECT_TRUE(ParseDisplay("SOMETHING_NEW") == Display::Unknown);
}

// ---- THE STATE TABLE -------------------------------------------------------

UR_TEST(stateTableConnected) {
  // The requirement, verbatim: "Connected" appears whenever the tunnel is up
  // AND the SDK says connected.
  ExpectRow("carrying", Session(Display::Connected, SdkStatus::Connected), State::Connected,
            "Connected", Dot::Green, Hero::Connected);
  // the sdk's degrade hold: its window dropped below the minimum and the
  // status says connecting, and the sdk still says connected while it holds
  ExpectRow("a blip in the sdk's hold", Session(Display::Connected, SdkStatus::Connecting),
            State::Connected, "Connected", Dot::Green, Hero::Connected);
}

UR_TEST(stateTableConnectingAndEvaluating) {
  // "Connecting to providers" ONLY before that, and only over a live session.
  ExpectRow("dialling", Session(Display::Connecting), State::Connecting,
            "Connecting to providers", Dot::Connecting, Hero::Connecting);
  // providers active and the window short of its minimum: the sdk's finding
  // providers. Android and apple said "Connecting to providers" here and
  // windows "Connected"; the sdk now says it for all four.
  ExpectRow("finding providers", Session(Display::FindingProviders), State::Evaluating,
            "Finding providers…", Dot::Connecting, Hero::Connecting);
  UR_EXPECT_TRUE(std::string(Render(Session(Display::FindingProviders)).textKey) ==
                 "conn_finding_providers");
  // a controller that has not reported yet is still "coming up", not connected,
  // and so is one freshly opened that still says disconnected
  ExpectRow("no status yet", Session(Display::Unknown, SdkStatus::Unknown), State::Connecting,
            "Connecting to providers", Dot::Connecting, Hero::Connecting);
  ExpectRow("a reopened controller", Session(Display::Disconnected, SdkStatus::Disconnected),
            State::Connecting, "Connecting to providers", Dot::Connecting, Hero::Connecting);
  // the status alone no longer says connected: the sdk's display state does
  ExpectRow("connected status, connecting display", Session(Display::Connecting, SdkStatus::Connected),
            State::Connecting, "Connecting to providers", Dot::Connecting, Hero::Connecting);
}

UR_TEST(stateTableFailedAndDisconnected) {
  ExpectRow("window failed", Session(Display::Failed, SdkStatus::Failed), State::Failed,
            "Couldn't connect", Dot::Coral, Hero::Error);
  ExpectRow("idle", Signals{}, State::Disconnected, "Disconnected", Dot::Idle, Hero::Disconnected);
  UR_EXPECT_TRUE(Render(Signals{}).showNotProtected);
  UR_EXPECT_TRUE(!Render(Session(Display::Connected, SdkStatus::Connected)).showNotProtected);
}

UR_TEST(stateTableDisconnectingAndBalance) {
  // "Disconnecting…" ONLY while a teardown the user asked for is in flight —
  // and it outranks the balance override, because an insufficient balance is
  // not the answer to "what is happening right now".
  Signals tearingDown = Session(Display::Connected, SdkStatus::Connected);
  tearingDown.disconnectRequested = true;
  tearingDown.insufficientBalance = true;
  tearingDown.processing = true;
  ExpectRow("teardown in flight", tearingDown, State::Disconnecting, "Disconnecting…", Dot::Amber,
            Hero::Processing);

  // The balance row replaces the headline; the session stays disconnectable
  // (the sdk's main control: a press that disconnects is always taken).
  Signals blocked = Session(Display::Connected, SdkStatus::Connected);
  blocked.insufficientBalance = true;
  UR_EXPECT_TRUE(std::string(Render(blocked).textKey) == "out_of_data_free_title");
  ExpectRow("out of balance", blocked, State::Blocked,
            "You've used today's free data", Dot::Coral, Hero::Error);
  UR_EXPECT_TRUE(PressStops(blocked));

  // ... and with no session there is nothing for a press to stop. The
  // headline is the thing the user has to act on either way: the out-of-data
  // title, never "Insufficient balance" (parity P17).
  Signals blockedIdle;
  blockedIdle.insufficientBalance = true;
  ExpectRow("out of balance, no session", blockedIdle, State::Blocked,
            "You've used today's free data", Dot::Coral, Hero::Error);
  UR_EXPECT_FALSE(PressStops(blockedIdle));
}

// While the purchase confirmation poll runs, the row says processing, with
// the processing hero, as android, apple and windows have it; it used to say
// "Insufficient balance — add balance or a plan" with the error hero for a
// balance the purchase was about to clear (WithPlan took no poll flag).
UR_TEST(aPurchaseBeingConfirmedSaysProcessingNotInsufficientBalance) {
  Signals refused = Session(Display::Connected, SdkStatus::Connected);
  refused.insufficientBalance = true;
  ExpectRow("confirming over a refusal",
            WithPlan(refused, /*pro=*/false, /*dataLimit=*/false, /*processing=*/true),
            State::Processing, "Processing subscription balance...", Dot::Connecting,
            Hero::Processing);
  UR_EXPECT_TRUE(std::string(Render(WithPlan(refused, false, false, true)).textKey) ==
                 "processing_subscription_balance");
  ExpectRow("confirming over a data limit", WithPlan(refused, true, true, true),
            State::Processing, "Processing subscription balance...", Dot::Connecting,
            Hero::Processing);
  // over no session too: the poll is the account's, not the connection's
  Signals idle;
  idle.insufficientBalance = true;
  ExpectRow("confirming with no session", WithPlan(idle, false, false, true), State::Processing,
            "Processing subscription balance...", Dot::Connecting, Hero::Processing);
  // once the poll ends, the refusal it did not clear stands
  ExpectRow("the poll ended", WithPlan(refused, false, false, false), State::Blocked,
            "You've used today's free data", Dot::Coral, Hero::Error);
  // processing is not proven, and holds no traffic
  const Signals confirming = WithPlan(refused, false, false, true);
  UR_EXPECT_FALSE(Proven(Render(confirming)));
  UR_EXPECT_FALSE(TrafficHeld(Render(confirming), confirming));
}

// A paying account is not told to add balance. Its refusal reads as the data limit,
// the same row in words for the limit, with its Disconnect. A refusal from before
// the purchase that has not cleared says nothing, and the connection reading stands.
UR_TEST(aPayingAccountsRefusalReadsAsItsDataLimit) {
  Signals refused = Session(Display::Connected, SdkStatus::Connected);
  refused.insufficientBalance = true;
  ExpectRow("at the limit", WithPlan(refused, /*pro=*/true, /*dataLimit=*/true, false),
            State::Blocked, "Data limit reached", Dot::Coral, Hero::Error);
  ExpectRow("the refusal from before the purchase",
            WithPlan(refused, /*pro=*/true, /*dataLimit=*/false, false), State::Connected,
            "Connected", Dot::Green, Hero::Connected);
  ExpectRow("not Pro", WithPlan(refused, /*pro=*/false, /*dataLimit=*/false, false),
            State::Blocked, "You've used today's free data", Dot::Coral,
            Hero::Error);
  Signals fine = Session(Display::Connected, SdkStatus::Connected);
  ExpectRow("no refusal, Pro", WithPlan(fine, /*pro=*/true, /*dataLimit=*/false, false),
            State::Connected, "Connected", Dot::Green, Hero::Connected);
}

// ---- THE REPORTED DEFECT ---------------------------------------------------

UR_TEST(destinationSetOverACarryingTunnelIsNotConnecting) {
  // THE BUG, four reports and three failed fixes.
  //
  // On this platform DESTINATION_SET is a STEADY-STATE token: it means "a
  // destination is selected", it is true for the entire life of a carrying
  // session, and the feed that produced it could emit nothing else — so the
  // row read "Connecting to providers" with a yellow dot over a tunnel moving
  // megabytes, beside a button reading "Disconnect".
  //
  // A token can no longer decide this on its own. What settles it is whether
  // the sdk says connected.
  Signals carrying = Session(Display::Connected, SdkStatus::DestinationSet);
  const Reading connected = Render(carrying);
  UR_EXPECT_TRUE(connected.state == State::Connected);
  UR_EXPECT_TRUE(std::string(connected.textEnglish) == "Connected");
  // and its dot is the sdk's tone for connected
  UR_EXPECT_TRUE(std::string(SdkDisplayState(connected.state)) == "CONNECTED");

  // The same session before the providers attached: still a live session, so
  // still something for a press to stop, but honestly yellow.
  Signals comingUp = Session(Display::Connecting, SdkStatus::DestinationSet);
  const Reading dialling = Render(comingUp);
  UR_EXPECT_TRUE(dialling.state == State::Connecting);
  UR_EXPECT_TRUE(PressStops(comingUp));
}

UR_TEST(aStaleTokenWithNoSessionCannotClaimAnythingIsHappening) {
  // The other half of the same defect: the row must not read "Connecting to
  // providers" — or offer Disconnect — off a token left over from a session
  // that is gone. Every one of these has a status that used to be enough on
  // its own to render Connecting.
  for (const Display display : {Display::Connecting, Display::FindingProviders,
                                Display::Connected, Display::Degraded, Display::Failed}) {
    Signals noTunnel;
    noTunnel.display = display;
    noTunnel.sdk = SdkStatus::Connected;
    noTunnel.destinationSelected = true;  // the token's own precondition
    noTunnel.tunnelBound = false;         // ... but the daemon's tunnel is gone
    const Reading r = Render(noTunnel);
    UR_EXPECT_TRUE(r.state == State::Disconnected);
    UR_EXPECT_FALSE(PressStops(noTunnel));
    UR_EXPECT_TRUE(r.showNotProtected);

    Signals noDestination;
    noDestination.display = display;
    noDestination.destinationSelected = false;
    noDestination.tunnelBound = true;
    UR_EXPECT_TRUE(Render(noDestination).state == State::Disconnected);
    UR_EXPECT_FALSE(PressStops(noDestination));
  }
}

UR_TEST(theSessionAndTheHeadlineComeFromTheSameReading) {
  // THE INVARIANT THE FOUR REPORTS WERE ABOUT. Over every representable
  // combination of the reading's inputs, a press stops something exactly when
  // the row describes something to disconnect from — never a "Disconnect"
  // beside "Disconnected". The main control's word is the sdk's rule over
  // this same session (urnet::connectMainControlFor), so it cannot disagree.
  for (int displayI = 0; displayI <= static_cast<int>(Display::Failed); ++displayI) {
    for (int destination = 0; destination < 2; ++destination) {
      for (int bound = 0; bound < 2; ++bound) {
        for (int balance = 0; balance < 2; ++balance) {
          for (int confirming = 0; confirming < 2; ++confirming) {
            for (int intent = 0; intent < 2; ++intent) {
              Signals s;
              s.display = static_cast<Display>(displayI);
              s.destinationSelected = destination != 0;
              s.tunnelBound = bound != 0;
              s.insufficientBalance = balance != 0;
              s.processing = confirming != 0;
              s.disconnectRequested = intent != 0;
              const Reading r = Render(s);
              // The settled-idle row is the ONLY one that may claim the user's
              // traffic is unprotected.
              if (r.showNotProtected != (r.state == State::Disconnected)) {
                UR_FAIL("\"not protected\" appeared on a non-idle row");
              }
              // A row that says "Disconnected" has nothing for a press to stop.
              if (r.state == State::Disconnected && PressStops(s)) {
                UR_FAIL("a Disconnected row over something to stop");
              }
              // The failed row is only ever over a session, so its Retry
              // always has a session for the Disconnect beside it to stop.
              if (r.state == State::Failed && !SessionUp(s)) {
                UR_FAIL("a failed row with no session");
              }
              // The dot of a state the sdk shares is the sdk's tone: this table
              // sets none of its own, so no row looks connected but by the sdk.
              if (SdkDisplayState(r.state) != nullptr && r.dot != Dot::Idle) {
                UR_FAIL("the table set a dot the sdk's tone decides");
              }
              if (r.dot == Dot::Green) UR_FAIL("the table set a green dot of its own");
              if ((r.hero == Hero::Connected) != (r.state == State::Connected)) {
                UR_FAIL("the Connected hero pose on a row that is not Connected");
              }
              // "Connected" requires BOTH halves of the requirement.
              if (r.state == State::Connected &&
                  !(SessionUp(s) && s.display == Display::Connected)) {
                UR_FAIL("\"Connected\" without a live session AND the sdk saying connected");
              }
            }
          }
        }
      }
    }
  }
}

// ---- the sdk's degrade hold ---------------------------------------------------

// The dot of every state this table shares with the sdk's display vocabulary is
// the sdk's tone (urnet::connectDotToneFor, applied by WithTone): degraded and
// failed take the failure colour on every app (owner, 2026-12-08). This
// platform's own states, a teardown in flight and a block on the balance, keep
// theirs whatever the tone.
UR_TEST(theDotIsTheSdksToneForItsStates) {
  UR_EXPECT_TRUE(std::string(SdkDisplayState(State::Connected)) == "CONNECTED");
  UR_EXPECT_TRUE(std::string(SdkDisplayState(State::Evaluating)) == "FINDING_PROVIDERS");
  UR_EXPECT_TRUE(std::string(SdkDisplayState(State::Degraded)) == "DEGRADED");
  UR_EXPECT_TRUE(std::string(SdkDisplayState(State::Failed)) == "FAILED");
  UR_EXPECT_TRUE(std::string(SdkDisplayState(State::Connecting)) == "CONNECTING");
  UR_EXPECT_TRUE(std::string(SdkDisplayState(State::Disconnected)) == "DISCONNECTED");
  UR_EXPECT_TRUE(std::string(SdkDisplayState(State::Processing)).empty());
  UR_EXPECT_TRUE(SdkDisplayState(State::Disconnecting) == nullptr);
  UR_EXPECT_TRUE(SdkDisplayState(State::Blocked) == nullptr);

  UR_EXPECT_TRUE(DotForTone("CONNECTED") == Dot::Green);
  UR_EXPECT_TRUE(DotForTone("CONNECTING") == Dot::Connecting);
  UR_EXPECT_TRUE(DotForTone("FAILURE") == Dot::Coral);
  UR_EXPECT_TRUE(DotForTone("IDLE") == Dot::Idle);
  UR_EXPECT_TRUE(DotForTone("SOMETHING_NEW") == Dot::Idle);

  // the sdk's states take the tone; Render leaves their dot to it
  const Signals degraded = Session(Display::Degraded);
  UR_EXPECT_TRUE(Render(degraded).dot == Dot::Idle);
  UR_EXPECT_TRUE(WithTone(Render(degraded), "FAILURE").dot == Dot::Coral);
  // this platform's own states keep theirs
  Signals leaving = Session(Display::Connected, SdkStatus::Connected);
  leaving.disconnectRequested = true;
  UR_EXPECT_TRUE(WithTone(Render(leaving), "CONNECTED").dot == Dot::Amber);
  Signals blocked = Session(Display::Connected, SdkStatus::Connected);
  blocked.insufficientBalance = true;
  UR_EXPECT_TRUE(WithTone(Render(blocked), "CONNECTED").dot == Dot::Coral);
}

// The hold itself is the sdk's (connect_view_controller_snapshot.go); the row
// draws its verdict.
UR_TEST(stateTableDegraded) {
  Signals lost = Session(Display::Degraded, SdkStatus::Connecting);
  ExpectRow("a loss past the hold", lost, State::Degraded, "Connection degraded — reconnecting",
            Dot::Coral, Hero::Connecting);
  UR_EXPECT_TRUE(std::string(Render(lost).textKey) == "conn_degraded");
  // a session that was working and settled on failure since is still the
  // sdk's degraded
  lost.sdk = SdkStatus::Failed;
  ExpectRow("lost, then failed", lost, State::Degraded, "Connection degraded — reconnecting",
            Dot::Coral, Hero::Connecting);
  // the user's Disconnect and a session that is down still outrank it
  lost.disconnectRequested = true;
  UR_EXPECT_TRUE(Render(lost).state == State::Disconnecting);
  Signals down = lost;
  down.disconnectRequested = false;
  down.tunnelBound = false;
  UR_EXPECT_TRUE(Render(down).state == State::Disconnected);
}

UR_TEST(trafficIsHeldOnlyWhileNothingProvenCarriesASession) {
  Signals evaluating = Session(Display::FindingProviders);
  UR_EXPECT_TRUE(TrafficHeld(Render(evaluating), evaluating));
  Signals failed = Session(Display::Failed, SdkStatus::Failed);
  UR_EXPECT_TRUE(TrafficHeld(Render(failed), failed));
  Signals lost = Session(Display::Degraded);
  UR_EXPECT_TRUE(TrafficHeld(Render(lost), lost));
  for (const Signals& s : {Session(Display::Connected, SdkStatus::Connected),
                           Session(Display::Connecting), Signals{}}) {
    UR_EXPECT_FALSE(TrafficHeld(Render(s), s));
  }
  // the held line claims "blocked, not exposed" only with the floor in force
  UR_EXPECT_TRUE(std::string(HeldLineFor(true).key) == "conn_traffic_blocked");
  UR_EXPECT_TRUE(std::string(HeldLineFor(false).key) == "conn_traffic_blocked_unprotected");
}

// The tray's connected icon means proven: a held blip still is, and nothing
// that is building, held, degraded, failed, blocked or going down is.
UR_TEST(onlyAProvenConnectionIsProven) {
  // the sdk's hold says connected over a connecting status, and is proven
  Signals held = Session(Display::Connected, SdkStatus::Connecting);
  UR_EXPECT_TRUE(Proven(Render(Session(Display::Connected, SdkStatus::Connected))));
  UR_EXPECT_TRUE(Proven(Render(held)));
  Signals lost = Session(Display::Degraded);
  Signals blocked = Session(Display::Connected, SdkStatus::Connected);
  blocked.insufficientBalance = true;
  Signals leaving = Session(Display::Connected, SdkStatus::Connected);
  leaving.disconnectRequested = true;
  for (const Signals& s : {Session(Display::Connecting), Session(Display::FindingProviders),
                           Session(Display::Failed, SdkStatus::Failed), lost, blocked, leaving,
                           Signals{}}) {
    UR_EXPECT_FALSE(Proven(Render(s)));
  }
}

// The tray keeps a session's own claim while no status has been observed for
// it (started or still unproven with the window hidden), icon and words, and
// never upgrades one that was observed.
UR_TEST(theTrayKeepsTheSessionsClaimWithNoStatusObserved) {
  const Signals hidden = Session(Display::Unknown, SdkStatus::Unknown);
  const Reading claimed = TrayReading(Render(hidden), hidden, /*statusObserved=*/false);
  UR_EXPECT_TRUE(Proven(claimed));
  UR_EXPECT_TRUE(std::string(claimed.textKey) == "connected");
  UR_EXPECT_TRUE(std::string(claimed.textEnglish) == "Connected");
  // an observed Connecting, or one building in the window, is not proven
  const Signals building = Session(Display::Connecting);
  const Reading observed = TrayReading(Render(building), building, /*statusObserved=*/true);
  UR_EXPECT_FALSE(Proven(observed));
  UR_EXPECT_TRUE(std::string(observed.textEnglish) == "Connecting to providers");
  UR_EXPECT_FALSE(Proven(TrayReading(Render(hidden), hidden, /*statusObserved=*/true)));
  // no session, a teardown and a block read as the window's, evidence or not
  Signals leaving = hidden;
  leaving.disconnectRequested = true;
  Signals blocked = hidden;
  blocked.insufficientBalance = true;
  for (const Signals& s : {Signals{}, leaving, blocked}) {
    const Reading tray = TrayReading(Render(s), s, /*statusObserved=*/false);
    UR_EXPECT_FALSE(Proven(tray));
    UR_EXPECT_TRUE(tray.state == Render(s).state);
  }
  // an observed proof stays proven
  const Signals carrying = Session(Display::Connected, SdkStatus::Connected);
  UR_EXPECT_TRUE(Proven(TrayReading(Render(carrying), carrying, /*statusObserved=*/true)));
}

// ---- the reason line (the SDK's window diagnosis) --------------------------

UR_TEST(theReasonLineNamesTheStallWhileTheAttemptIsNotThere) {
  struct Row {
    const char* reason;
    const char* key;
  };
  const Row rows[] = {{"platform-unreachable", "conn_reason_platform"},
                      {"providers-unresponsive", "conn_reason_providers"},
                      {"rate-limited", "conn_reason_rate_limited"},
                      {"auth-failing", "conn_reason_auth"}};
  for (const State state :
       {State::Connecting, State::Evaluating, State::Degraded, State::Failed}) {
    for (const Row& row : rows) {
      const ReasonLine line = ReasonLineFor(state, row.reason);
      if (!line.key || std::string(line.key) != row.key) UR_FAIL(std::string(row.reason));
    }
    // evaluating, an unknown token and an SDK without the field say nothing
    // the headline does not
    for (const char* quiet : {"evaluating", "", "something-new"}) {
      const ReasonLine line = ReasonLineFor(state, quiet);
      const bool expectDetail = state == State::Failed;
      if ((line.key != nullptr) != expectDetail) UR_FAIL(std::string("quiet: ") + quiet);
    }
  }
  // a failure with no reason says what Retry does
  UR_EXPECT_TRUE(std::string(ReasonLineFor(State::Failed, "").key) == "conn_failed_detail");
  // and nothing is said over a connection, an idle page, a teardown or a block
  for (const State state :
       {State::Connected, State::Disconnected, State::Disconnecting, State::Blocked}) {
    UR_EXPECT_TRUE(ReasonLineFor(state, "providers-unresponsive").key == nullptr);
  }
}
