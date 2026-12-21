// The connect inspector's quick actions and the activity rows' menu run on
// GTK and the SDK, so this reads their sources: the sdk's controller answers
// every button (SplitRulesViewController.QuickActionsFor) and makes every
// press (RunQuickAction), the press offers Undo by the id it made, the
// inspector's buttons and the row menu share it, and the toast slot confirms
// it. The rules themselves are the sdk's (split_rules_view_controller_test.go);
// no copy of them is left here (QuickAction.hpp is gone).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadQuickSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// From the definition that starts with `signature` to the closing brace in
// column 0 that ends it.
std::string QuickBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool QuickMentions(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

// Every needle occurs, in this order.
bool QuickInSequence(const std::string& text, std::initializer_list<const char*> needles) {
  size_t at = 0;
  for (const char* needle : needles) {
    at = text.find(needle, at);
    if (at == std::string::npos) return false;
    at += 1;
  }
  return true;
}

}  // namespace

// The host reads the controller for a connection and makes the press on the
// command queue, handing the made rule's id to the main loop.
UR_TEST(QuickActionWiring_TheHostAsksTheSdk) {
  const std::string host = ReadQuickSource("SdkHost.cpp");
  UR_EXPECT_TRUE(QuickMentions(QuickBody(host, "std::optional<urnet::SplitQuickActions> SdkHost::SplitQuickActionsFor("),
                               "return splitRulesVc_->quickActionsFor(action);"));
  UR_EXPECT_TRUE(QuickInSequence(QuickBody(host, "void SdkHost::RunSplitQuickAction("),
                                 {"RunCommand(", "std::scoped_lock lock(mutex_);",
                                  "*created = splitRulesVc_->runQuickAction(action, kind);",
                                  "if (done) done(*created);"}));
  // the host no longer builds host rules of its own
  UR_EXPECT_FALSE(QuickMentions(host, "SdkHost::AddHostBlockRule("));
  UR_EXPECT_FALSE(QuickMentions(host, "SdkHost::AddHostRouteRule("));
}

// A press asks the controller what the button means now, makes it there, and
// confirms; a press that made a rule offers its Undo, which removes it by id.
UR_TEST(QuickActionWiring_APressWritesThenOffersUndo) {
  const std::string page = ReadQuickSource("ConnectPage.cpp");
  UR_EXPECT_TRUE(QuickInSequence(
      QuickBody(page, "void ConnectPage::RunQuickAction("),
      {"host_.SplitQuickActionsFor(action)", "if (!state.Enabled) return;",
       "split_text::QuickActionToast(state.Label, state.Active);",
       "host_.RunSplitQuickAction(action, kind,", "if (created.empty()) {",
       "quickToast_.Show(*this, message);", "T_(\"adv_undo\", \"Undo\")",
       "rules.removeRule(created);"}));
  UR_EXPECT_FALSE(QuickMentions(page, "quick_action::"));
  UR_EXPECT_FALSE(QuickMentions(page, "QuickAction.hpp"));
}

// Each inspector render reads the controller's answer for the selection, and
// the buttons draw it: the label, the sensitivity and the on state.
UR_TEST(QuickActionWiring_TheInspectorButtonsReadTheLiveRules) {
  const std::string page = ReadQuickSource("ConnectPage.cpp");
  UR_EXPECT_TRUE(QuickInSequence(QuickBody(page, "void ConnectPage::ApplyInspector("),
                                 {"host_.SplitQuickActionsFor(*action)",
                                  "ApplyQuickActionButton(*inspectorBlockButton_,",
                                  "ApplyQuickActionButton(*inspectorRouteButton_,"}));
  UR_EXPECT_TRUE(QuickInSequence(QuickBody(page, "void ConnectPage::ApplyQuickActionButton("),
                                 {"split_text::QuickActionLabel(quick.Label)",
                                  "button.set_sensitive(quick.Enabled);", "if (quick.Active) {",
                                  "T_(\"adv_rule_active\", \"rule active, click to remove\")"}));
  // a rule written anywhere re-renders the inspector
  UR_EXPECT_TRUE(QuickInSequence(QuickBody(page, "void ConnectPage::OnHostEvent("),
                                 {"case DrawerEvent::SplitRules:", "ApplySplitRules(/*force=*/true);",
                                  "if (!selectedConnectionId_.empty()) ApplyInspector();"}));
}

// The row menu asks the same controller for the row (a group as its host) and
// presses through the same RunQuickAction.
UR_TEST(QuickActionWiring_TheRowMenuSharesTheInspectorsPress) {
  const std::string page = ReadQuickSource("ConnectPage.cpp");
  const std::string menu = QuickBody(page, "void ConnectPage::OpenConnectionRowMenu(");
  UR_EXPECT_TRUE(QuickInSequence(
      menu, {"host_.SplitQuickActionsFor(target->action)",
             "RunQuickAction(action, urnet::SplitQuickKindBlock);",
             "RunQuickAction(action, urnet::SplitQuickKindRoute);"}));
}

// The words: what the press leaves behind, an active rule's removal named as
// its inverse.
UR_TEST(QuickActionWiring_TheLabelsNameWhatThePressLeaves) {
  const std::string text = ReadQuickSource("SplitModeText.hpp");
  UR_EXPECT_TRUE(QuickInSequence(
      QuickBody(text, "inline std::string QuickActionLabel("),
      {"label == urnet::SplitQuickLabelBlock || label == urnet::SplitQuickLabelRemoveAllow",
       "T_(\"adv_block_host\", \"Block this host\")",
       "label == urnet::SplitQuickLabelAllow || label == urnet::SplitQuickLabelRemoveBlock",
       "T_(\"adv_allow_host\", \"Allow this host\")",
       "label == urnet::SplitQuickLabelTunnel || label == urnet::SplitQuickLabelRemoveBypass",
       "T_(\"adv_always_tunnel\", \"Always tunnel\")",
       "T_(\"adv_bypass_tunnel\", \"Bypass the tunnel\")"}));
}

// One confirmation at a time, with the Undo button's callback owned by the
// toast and run when the button is pressed.
UR_TEST(QuickActionWiring_TheToastSlotShowsOneAtATime) {
  const std::string show = QuickBody(ReadQuickSource("Ui.cpp"), "void ToastSlot::Show(");
  UR_EXPECT_TRUE(QuickInSequence(show, {"ADW_IS_TOAST_OVERLAY(widget)", "Dismiss();",
                                        "adw_toast_new(message.c_str());",
                                        "adw_toast_set_button_label(toast, buttonLabel.c_str());",
                                        "\"button-clicked\"", "g_object_add_weak_pointer(",
                                        "adw_toast_overlay_add_toast(overlay, toast);"}));
}
