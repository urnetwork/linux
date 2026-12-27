// Signing another admin's change and changing a person's role (TM1, TM7): what is signed is
// what the page said, and only after its end was on screen.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/account/TeamSignRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::account::MissingAfter;
using urnw::sidecar::account::SignSteps;
using Open = SignSteps::Open;

}  // namespace

UR_TEST(SidecarTeamSign_IsOpenedOnceForWhatTheChangeSays) {
  SignSteps steps;
  UR_EXPECT_TRUE(!steps.Opens("", "", nullptr));
  UR_EXPECT_TRUE(steps.Opens("1", "ana: member to admin", nullptr));
  UR_EXPECT_TRUE(!steps.Opens("1", "ana: member to admin", nullptr));
  const Open open{7, "1"};
  UR_EXPECT_TRUE(!steps.Opens("1", "ana: member to admin", &open));
  // it says something else now
  UR_EXPECT_TRUE(steps.Opens("1", "ana: member to owner", &open));
  // the page was left and is open again
  UR_EXPECT_TRUE(!steps.Opens("", "", &open));
  UR_EXPECT_TRUE(steps.Opens("1", "ana: member to owner", &open));
}

UR_TEST(SidecarTeamSign_AFailedTryIsOfferedAgainAndAFailedOpeningIsNot) {
  SignSteps steps;
  steps.Opens("1", "a", nullptr);
  Open open{7, "1", false, true};
  // never opened: another ask would fail the same way, without an end
  UR_EXPECT_TRUE(!steps.Opens("1", "a", &open));
  steps.Confirmed(7);
  UR_EXPECT_TRUE(steps.Opens("1", "a", &open));
  UR_EXPECT_TRUE(!steps.Opens("1", "a", &open));
}

UR_TEST(SidecarTeamSign_WhatMayBeSignedIsNotOfferedAgainAtOnce) {
  SignSteps steps;
  steps.Opens("1", "a", nullptr);
  steps.Confirmed(7);
  const Open open{7, "1", false, true, true};
  UR_EXPECT_TRUE(!steps.Opens("1", "a", &open));
  // the page was left, and the list was looked at
  UR_EXPECT_TRUE(!steps.Opens("", "", &open));
  UR_EXPECT_TRUE(steps.Opens("1", "a", &open));
}

UR_TEST(SidecarTeamSign_WhatIsOnItsWayIsLeftAlone) {
  SignSteps steps;
  steps.Opens("1", "a", nullptr);
  const Open sending{7, "1", true};
  UR_EXPECT_TRUE(!steps.Opens("1", "b", &sending));
  UR_EXPECT_TRUE(!steps.Closes("", &sending));
}

UR_TEST(SidecarTeamSign_LeavingItsPageLetsGoOnce) {
  SignSteps steps;
  const Open open{7, "1"};
  UR_EXPECT_TRUE(!steps.Closes("1", &open));
  UR_EXPECT_TRUE(steps.Closes("", &open));
  UR_EXPECT_TRUE(!steps.Closes("", &open));
  const Open next{8, "1"};
  UR_EXPECT_TRUE(steps.Closes("2", &next));
  UR_EXPECT_TRUE(!steps.Closes("2", nullptr));
}

UR_TEST(SidecarTeamSign_CountsWhatIsMissingAfterThisOne) {
  UR_EXPECT_TRUE(MissingAfter(3, 1) == 1);
  UR_EXPECT_TRUE(MissingAfter(2, 1) == 0);
  UR_EXPECT_TRUE(MissingAfter(2, 2) == 0);
}

UR_TEST(SidecarTeamSign_NothingIsSignedBeforeItsEndWasSeen) {
  const std::string rules = wiring::ReadCode("sidecar/account/TeamRulesScreen.cpp");
  UR_EXPECT_TRUE(wiring::CountOf(rules, "c.confirmSign(") == 1);
  UR_EXPECT_TRUE(wiring::Contains(rules, "sign.approves = true;"));
  UR_EXPECT_TRUE(wiring::Contains(rules, "SetFootRequest(may ? request : std::string());"));
  const std::string role = wiring::ReadCode("sidecar/account/TeamRoleChange.cpp");
  UR_EXPECT_TRUE(wiring::Contains(role, "face.act->approves = asks;"));
  // the sdk's own message is for a log
  UR_EXPECT_TRUE(!wiring::Contains(role, "error_message"));
}

UR_TEST(SidecarTeamSign_AnOlderProgramNeedsANewerVersionAndIsNotStillToCome) {
  // why an act is off, why it failed, and a page that can't be read
  UR_EXPECT_EQ(size_t{3}, wiring::CountOf(wiring::ReadCode("sidecar/account/TeamWords.cpp"),
                                          "urnet::SidecarViewUpdateRequired) "));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/TeamRulesChange.cpp"),
                                  "urnet::SidecarViewUpdateRequired) return NewerVersion();"));
}

UR_TEST(SidecarTeamSign_NoAdminIsToldToStopAnOwnersRecovery) {
  const std::string words = wiring::ReadCode("sidecar/account/TeamAccessWords.cpp");
  const size_t owner = words.find("if (change.recovery_wait && change.recovery_owner)");
  UR_EXPECT_TRUE(owner != std::string::npos &&
                 owner < words.find("else if (change.recovery_wait)", owner));
}

UR_TEST(SidecarTeamSign_SaysWhereAnOwnerHasToSign) {
  for (const char* sheet : {"TeamRoleChange.cpp", "TeamOwnRoleParts.cpp", "TeamPeopleScreen.cpp"}) {
    const std::string page = wiring::ReadCode(std::string("sidecar/account/") + sheet);
    UR_EXPECT_TRUE(wiring::Contains(page, "needs_owner) words.append(*MakeParagraph(OwnerSigns()))"));
  }
  const std::string words = wiring::ReadCode("sidecar/account/TeamAccessWords.cpp");
  UR_EXPECT_TRUE(wiring::Contains(words, "if (change.needs_owner) notes.push_back(OwnerSigns());"));
  // "still missing: 0" is no answer where an Owner's signature is
  const std::string rules = wiring::ReadCode("sidecar/account/TeamRulesScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(rules, "else if (0 < missing)"));
}

// Further seats of a Team whose first ones a store sold are bought without a note, and a button
// that waits for the end of nothing would never do anything.
UR_TEST(SidecarTeamPlan_WaitsOnlyForTheNotesThatThereAre) {
  const std::string plan = wiring::ReadCode("sidecar/account/TeamPlanScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      plan, "proceed.approves = Buys(button) && !ValuesOf(now.notes).empty();"));
}

// The page of the person's own new device goes once that is in. Where another admin has to
// sign too it isn't, and a page that went without a word would say that it is.
UR_TEST(SidecarTeamSign_AnApprovalThatStillWaitsIsSaid) {
  const std::string code = wiring::ReadCode("sidecar/account/TeamWaitingScreen.cpp");
  const size_t page = code.find("class DeviceApprovalScreen");
  UR_EXPECT_TRUE(page != std::string::npos);
  const std::string draws = wiring::FunctionBody(code.substr(page), "void Draw(");
  UR_EXPECT_TRUE(
      wiring::Contains(draws, "const bool waits = approved == urnet::SidecarTeamApprovedSigned;"));
  UR_EXPECT_TRUE(wiring::Before(draws, "if (waits) {", "signal_idle()"));
}

// Refusing a waiting device is asked about first, and only by who may. The request that is
// drawn is the one that is refused, and one that shows another number can't be approved after
// a refusal of it failed.
UR_TEST(SidecarTeamSign_RefusingADeviceIsAskedAboutFirst) {
  const std::string code = wiring::ReadCode("sidecar/account/TeamWaitingScreen.cpp");
  const std::string buttons =
      wiring::FunctionBody(code, "std::vector<FootButton> RequestButtons(");
  UR_EXPECT_TRUE(wiring::Contains(buttons, "if (request->can_refuse)"));
  UR_EXPECT_TRUE(wiring::Before(buttons, "if (Mismatched(*request))", "acts.approve"));
  UR_EXPECT_FALSE(wiring::Contains(buttons, "c.refuse("));
  for (const char* page : {"class TeamWaitingScreen", "class DeviceApprovalScreen"}) {
    const size_t at = code.find(page);
    UR_EXPECT_TRUE(at != std::string::npos);
    if (at == std::string::npos) return;
    const std::string draws = wiring::FunctionBody(code.substr(at), "void Draw(");
    UR_EXPECT_TRUE(wiring::Contains(draws, "c.openRefusal(id);"));
    UR_EXPECT_TRUE(wiring::Before(draws, "refusal_.Show(", "c.refuse(id);"));
    UR_EXPECT_TRUE(wiring::Contains(draws, "c.cancelRefusal(id);"));
  }
}

// Where the recovery code alone isn't enough, the waiting device says who has to sign. It has no
// time to say then.
UR_TEST(SidecarTeamSign_AWaitingDeviceSaysThatSomebodyHasToSign) {
  const std::string entered = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/WaitingScreen.cpp"), "std::string EnteredText(");
  const size_t at = entered.find("if (code == urnet::SidecarWaitingCodeSignature)");
  UR_EXPECT_TRUE(at != std::string::npos);
  if (at == std::string::npos) return;
  const std::string said = entered.substr(at, entered.find(';', at) - at);
  UR_EXPECT_TRUE(wiring::Contains(said, "\"waiting_code_signature\""));
  UR_EXPECT_FALSE(wiring::Contains(said, "Millis"));
}

UR_TEST(SidecarTeamSign_ARecoveryCodeSaysWhatItReplacesAndWhenToSign) {
  const std::string words = wiring::ReadCode("sidecar/account/TeamAccessWords.cpp");
  const size_t notes = words.find("ChangeNotes(");
  UR_EXPECT_TRUE(notes != std::string::npos);
  const size_t code = words.find("SidecarTeamChangeRecoveryCode", notes);
  const size_t replaces = words.find("team_change_recovery_code_replaces", code);
  const size_t body = words.find("team_change_recovery_code_body", code);
  UR_EXPECT_TRUE(code != std::string::npos && replaces != std::string::npos);
  UR_EXPECT_TRUE(replaces < words.find("team_change_recovery_code_first", code));
  UR_EXPECT_TRUE(words.find("team_change_recovery_code_compromised", code) < body);
  // the words of a lost device aren't those of a code
  UR_EXPECT_TRUE(wiring::Contains(words, "if (change.compromised && !code)"));
}

// A browser is let in only after the sentence on what the site's code can do there (decision
// 1550): it stands last over the buttons, Approve waits until it was seen, and the sdk hears of
// it on both pages, for the request that is drawn.
UR_TEST(SidecarTeamSign_ABrowserIsLetInAfterItsSentence) {
  const std::string code = wiring::ReadCode("sidecar/account/TeamWaitingScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(code, "other_ = column.AddNote(", "column.AddBlock(*browser_);"));
  const std::string parts = wiring::FunctionBody(
      code, "void Show(const Request* request, const std::string& notRefused)");
  UR_EXPECT_TRUE(wiring::Before(parts, "Set(*browser_, browser);", "asked_ = offered"));
  UR_EXPECT_TRUE(wiring::Contains(parts, "letsIn + \"\\n\" + browser"));
  const std::string note = wiring::FunctionBody(code, "std::string BrowserNote(");
  UR_EXPECT_TRUE(wiring::Contains(note, "words.empty() ? Outside(request.browser_note_text)"));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(code, "c.sayBrowserNoteShown(id);"));
  for (const char* page : {"class TeamWaitingScreen", "class DeviceApprovalScreen"}) {
    const size_t at = code.find(page);
    UR_EXPECT_TRUE(at != std::string::npos);
    if (at == std::string::npos) return;
    const std::string draws = wiring::FunctionBody(code.substr(at), "void Draw(");
    UR_EXPECT_TRUE(wiring::Before(draws, "request_.Show(request,",
                                  "if (request_.saysBrowser()) Act("));
    UR_EXPECT_TRUE(wiring::Before(draws, "if (request_.saysBrowser()) Act(", "c.approve(id);"));
  }
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/settings/OtherDevicesScreen.cpp"),
                                  "device.browser ? T_(\"waiting_device_browser\""));
}

// A yes to an invited person's first device also lets the person into the Team (decision 1575):
// that and the role stand over the buttons, and are part of what the yes is for. The sdk gives
// the request another id where any of it changes.
UR_TEST(SidecarTeamSign_AnInvitedPersonsDeviceLetsThePersonIn) {
  const std::string code = wiring::ReadCode("sidecar/account/TeamWaitingScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/TeamWords.hpp"),
                                  "asked.invited && !asked.in_team ? LetsPersonIn("));
  UR_EXPECT_TRUE(wiring::Before(code, "column.AddBlock(*letsIn_);", "column.AddBlock(*browser_);"));
  const std::string parts = wiring::FunctionBody(
      code, "void Show(const Request* request, const std::string& notRefused)");
  UR_EXPECT_TRUE(wiring::Before(parts, "Set(*letsIn_, letsIn);", "asked_ = offered"));
  UR_EXPECT_TRUE(wiring::Contains(parts, "+ letsIn +"));

  // and where it is approved under Pending approvals
  const std::string approvals = wiring::ReadCode("sidecar/settings/ApprovalsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(approvals, "inner().AddBlock(*letsIn_);", "SetFootRequestEnd("));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(approvals, "std::string RequestOf("),
                                  "add(account::LetsPersonIn(detail));"));
}
