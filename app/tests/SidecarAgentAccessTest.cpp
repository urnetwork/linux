// A teammate's session (owner decisions 1490, 1513, 1516 and 1517): asking, using, answering,
// sending an answer and ending are each a press of the person's own on what was on the screen,
// what it can't do for a guest is never left out, and nothing goes by itself. The pages need
// GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Team() { return wiring::ReadCode("sidecar/account/TeamAgentsScreen.cpp"); }
std::string Own() { return wiring::ReadCode("sidecar/bot/AgentAccess.cpp"); }
std::string Approvals() { return wiring::ReadCode("sidecar/settings/ApprovalsScreen.cpp"); }

}  // namespace

UR_TEST(SidecarAgentAccess_AnActNamesWhatItWasPressedOn) {
  const std::string team = Team();
  for (const char* act : {"c.sendAsk(id)", "c.sendTask(id, text)", "c.stopTask(id)",
                          "c.confirmEnd(id)", "c.takeBack(key)", "c.askGiveUp(key)"})
    UR_EXPECT_TRUE_MSG(act, wiring::CountOf(team, act) == 1);
  UR_EXPECT_TRUE(wiring::Contains(team, "if (ask->id != askId_) ask_.Close();"));
  UR_EXPECT_TRUE(wiring::Contains(team, "if (id != giveUpId_) giveUp_.Close();"));
  const std::string own = Own();
  for (const char* act : {"c.sendAnswer(id)", "c.keepAnswer(id)", "c.confirmEnd(id)",
                          "c.askEnd(key)", "c.setShown(on)"})
    UR_EXPECT_TRUE_MSG(act, wiring::CountOf(own, act) == 1);
  UR_EXPECT_TRUE(wiring::Contains(own, "if (id != endId_) end_.Close();"));
}

// Both sentences are whole, over the act they belong to, and missing at a look alone.
UR_TEST(SidecarAgentAccess_WhatItCantDoStandsOverTheAct) {
  const std::string team = Team();
  const std::string ask = wiring::FunctionBody(team, "void ShowAsk(");
  UR_EXPECT_TRUE(wiring::Before(ask, "ask->level_id == urnet::SidecarAgentLevelLook", "AgentCant("));
  // it has to have been on screen before Send turns on, with what is replaced
  UR_EXPECT_TRUE(wiring::Contains(
      ask, "replaces + (replaces.empty() || cant.empty() ? \"\" : \"\\n\") + cant);"));
  const std::string use = wiring::FunctionBody(team, "void ShowUse(");
  UR_EXPECT_TRUE(wiring::Contains(use, "tasks ? AgentCant(agent.person_name, agent.device_name)"));
  const std::string approvals = Approvals();
  const std::string terms = wiring::FunctionBody(approvals, "SessionTermsOf(const SessionAsk&");
  UR_EXPECT_TRUE(wiring::Before(terms, "agent.level_id != urnet::SidecarAgentLevelLook",
                                "account::AgentCantYours()"));
  const std::string decisions = wiring::FunctionBody(approvals, "void ShowDecisions(");
  UR_EXPECT_TRUE(wiring::Before(decisions, "SessionTermsOf(*detail.agent)", "ShowReasons("));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(approvals, "std::string RequestOf("),
                                  "ApprovalDigest(SessionTermsOf(agent))"));
}

// Without its facts a request for a session takes no yes.
UR_TEST(SidecarAgentAccess_NoYesWithoutTheFacts) {
  const std::string decisions = wiring::FunctionBody(Approvals(), "void ShowDecisions(");
  UR_EXPECT_TRUE(wiring::Contains(
      decisions, "offers = detail.offers_approve && (!AsksSession(detail) || detail.agent);"));
  UR_EXPECT_TRUE(wiring::Contains(decisions, "if (offers) buttons.push_back(approve);"));
  UR_EXPECT_FALSE(
      wiring::Contains(decisions, "if (detail.offers_approve) buttons.push_back(approve);"));
}

// One press sends one task: the field is emptied once the task was taken and never at the
// press, and an answer that nobody knows of sends nothing again.
UR_TEST(SidecarAgentAccess_ATaskIsSentByAPressAlone) {
  const std::string team = Team();
  UR_EXPECT_TRUE(wiring::Contains(team, "use->sent_count > sentCount_"));
  UR_EXPECT_FALSE(wiring::Contains(wiring::FunctionBody(team, "void ShowSend("), "Replace("));
  UR_EXPECT_FALSE(wiring::Contains(team, "SidecarTeamProjectErrorUnsure"));
  UR_EXPECT_FALSE(wiring::Contains(team, "signal_timeout"));
}

// The answer before it goes out: whole, by the id of its very text, over two answers of the
// same weight. Pending approvals only leads to it.
UR_TEST(SidecarAgentAccess_AnAnswerIsReadWholeBeforeItGoes) {
  const std::string own = Own();
  const std::string card = wiring::FunctionBody(own, "AgentAccess::MakeAnswer(");
  UR_EXPECT_TRUE(wiring::Before(card, "MakeWords(answer.text", "c.keepAnswer(id)"));
  UR_EXPECT_TRUE(wiring::Before(card, "MakeWords(answer.text", "c.sendAnswer(id)"));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(card, "MakeButton(ButtonKind::Secondary"));
  UR_EXPECT_FALSE(wiring::Contains(card, "ButtonKind::Primary"));
  UR_EXPECT_FALSE(wiring::Contains(card, "set_ellipsize"));
  UR_EXPECT_FALSE(wiring::Contains(card, "grab_focus"));
  UR_EXPECT_TRUE(wiring::Contains(own, "cards.extract(answer.id)"));
  const std::string rows = wiring::FunctionBody(Approvals(), "void ShowAnswers(");
  UR_EXPECT_TRUE(wiring::Contains(rows, "bot::AgentRoute(name)"));
  UR_EXPECT_FALSE(wiring::Contains(rows, "endAnswer("));
}

// A session that has ended still has answers that wait and access that somebody holds: they
// stand beside what is read of it, never inside.
UR_TEST(SidecarAgentAccess_AnEndedSessionStillShowsThem) {
  const std::string page = wiring::ReadCode("sidecar/bot/AgentScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "column().AddBlock(shared_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "access_.emplace(*this, shared_, name_,"));
  UR_EXPECT_FALSE(wiring::Contains(page, "content_.AddBlock(shared_)"));
  // shown by what it holds, whatever was read of the session
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "shared_.set_visible("));
  UR_EXPECT_TRUE(wiring::Contains(page, "shared_.set_visible(access_->isShown());"));
  // while its End goes with the session
  UR_EXPECT_TRUE(wiring::Contains(page, "if (!reads) end_.Show({},"));
}

// Only the device that the session is on has the switch, the list and the answers.
UR_TEST(SidecarAgentAccess_AnotherDeviceOnlySaysWhere) {
  const std::string own = Own();
  UR_EXPECT_TRUE(wiring::Contains(own, "manages = shows && page->can_manage;"));
  UR_EXPECT_TRUE(wiring::Contains(own, "ShowAnswers(manages ? ValuesOf(page->answers)"));
  UR_EXPECT_TRUE(wiring::Contains(own, "people = manages ? ValuesOf(page->access)"));
  UR_EXPECT_TRUE(wiring::Contains(own, "can = page && page->can_manage && page->can_show;"));
  const std::string shown = wiring::FunctionBody(own, "void AgentAccess::ShowShown(");
  UR_EXPECT_TRUE(wiring::Before(shown, "account::AgentOnlyOn(", "row.SetSwitch("));
}

// No way in but the pages: neither a link, a menu, a notification nor a tool has one of the
// acts.
UR_TEST(SidecarAgentAccess_NothingElseActs) {
  for (const char* file :
       {"MainWindow.cpp", "TrayDestination.hpp", "sidecar/settings/ApprovalsScreen.cpp",
        "sidecar/bot/AgentScreen.cpp", "sidecar/bot/ThreadRow.cpp"}) {
    const std::string code = wiring::ReadCode(file);
    for (const char* act : {"sendAnswer(", "keepAnswer(", "sendTask(", "sendAsk(", "setShown("})
      UR_EXPECT_TRUE_MSG(std::string(file) + " " + act, !wiring::Contains(code, act));
  }
}

// In the conversation a teammate's text bears their name and never the person's own weight.
UR_TEST(SidecarAgentAccess_ATeammatesTextIsNamed) {
  const std::string row = wiring::ReadCode("sidecar/bot/ThreadRow.cpp");
  UR_EXPECT_TRUE(wiring::Before(row, "row.is_guest", "\"agent_access_from\""));
  UR_EXPECT_TRUE(wiring::Contains(row, "row.person ? \"ur-bot-person\" : \"ur-bot-muted\""));
}

// A person reads "session", never "agent": what is shared is one, whole.
UR_TEST(SidecarAgentAccess_NoTextSaysAgent) {
  for (const char* file : {"sidecar/account/TeamAgentsScreen.cpp",
                           "sidecar/account/AgentAccessWords.cpp", "sidecar/bot/AgentAccess.cpp"}) {
    const std::string code = wiring::ReadCode(file);
    for (const char* word : {" agent ", " agents", "Agent ", "harness session"}) {
      for (size_t at = code.find("T_(\""); at != std::string::npos; at = code.find("T_(\"", at + 1)) {
        const std::string text = code.substr(at, code.find(")", at) - at);
        UR_EXPECT_TRUE_MSG(std::string(file) + " " + text, !wiring::Contains(text, word));
      }
    }
  }
}

// Which folder is copied, and that an answer can quote the conversation, is read before the
// session is shown; and what is worked on in a copy is said to both sides.
UR_TEST(SidecarAgentAccess_ACopyIsReadBeforeItIsMade) {
  const std::string part = Own();
  const std::string shown = wiring::FunctionBody(part, "void AgentAccess::ShowShown(");
  UR_EXPECT_TRUE(wiring::Contains(shown, "if (can && page->is_copied) {"));
  UR_EXPECT_TRUE(
      wiring::Contains(shown, "AgentCopyYours(page->harness_name, page->folder, page->shown)"));
  UR_EXPECT_TRUE(wiring::Before(part, "into.AddCard(shown_);", "copied_ = into.AddNote("));
  const std::string words = wiring::ReadCode("sidecar/account/AgentAccessWords.cpp");
  const std::string yours = wiring::FunctionBody(words, "std::string AgentCopyYours(");
  // whole: neither cut nor made one line of
  UR_EXPECT_TRUE(wiring::Contains(yours, "Outside(folder)"));
  UR_EXPECT_TRUE(!wiring::Contains(yours, "OneLineOf(folder)"));
  // a copy that goes on after its session has files, and no folder is known
  UR_EXPECT_TRUE(wiring::Before(yours, "else if (!shown)", "agent_access_copy_no_folder"));
  const std::string terms = wiring::FunctionBody(Approvals(), "SessionTermsOf(const SessionAsk&");
  UR_EXPECT_TRUE(wiring::Before(terms, "AgentCopyAsked(agent.harness_name)", "AgentCantYours()"));
  UR_EXPECT_TRUE(wiring::CountOf(Team(), "AgentCopyTheirs(") == 2);
}
