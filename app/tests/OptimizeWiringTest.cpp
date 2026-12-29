// The connect page's Optimize row in the app (owner, 2026-12-26: "a subtle
// "optimize" button under "connected to N providers" on the connect screen").
// The page needs GTK and the SDK, so this reads their sources with the
// comments blanked (WiringSource.hpp); what the row draws is pure and runs in
// OptimizePresentationTest.cpp.
//
// The contracts: the row is in the first pane's status block at every width,
// under the headline and the provider count, which shows in one place at a
// time; its box and the count's are there in every state, so nothing moves;
// it draws the sdk's snapshot whole and decides nothing; and a tap is the
// controller's Optimize, while closing the controller never ends a run.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

bool OptimizeInOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// Under the headline: the count line, then Optimize, over the hero.
UR_TEST(OptimizeWiring_TheRowIsUnderTheProviderCount) {
  const std::string pane =
      wiring::FunctionBody(wiring::ReadCode("ConnectPage.cpp"), "void ConnectPage::BuildPaneA() {");
  UR_EXPECT_TRUE(OptimizeInOrder(
      pane, {"statusColumn->append(*statusText_);",
             "statusCountLine_->signal_clicked().connect([this] { OpenProviderLocations(); });",
             "statusColumn->append(*providerCountSlot_);",
             "optimizeRow_ = Gtk::make_managed<OptimizeRow>();",
             "optimizeRow_->on_optimize = [this] { host_.StartOptimize(); };",
             "statusColumn->append(*optimizeRow_);", "paneAContent_->append(*statusRow);",
             "hero_ = Gtk::make_managed<Gtk::Button>();"}));
}

// One provider count on screen: the statistics pane's row, or while that pane
// is folded the line in the first pane, over the same providers sheet and from
// the same reading. Optimize itself does not follow the fold.
UR_TEST(OptimizeWiring_TheCountShowsInOnePlace) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  const std::string fold = wiring::FunctionBody(page, "void ConnectPage::ApplyFold(bool force) {");
  UR_EXPECT_TRUE(wiring::Contains(
      fold, "providerCountSlot_->set_visible(connect_fold::FoldDoorsShown(panes));"));
  UR_EXPECT_FALSE(wiring::Contains(fold, "optimizeRow_"));
  const std::string group =
      wiring::FunctionBody(page, "void ConnectPage::ApplyLiveStatsGroup() {");
  UR_EXPECT_TRUE(OptimizeInOrder(
      group, {"const Glib::ustring count =", "TN_(\"connected_provider_count\",",
              "statusCountText_->set_text(count);",
              "providerCountSlot_->set_visible_child(connected ? \"line\" : \"empty\");"}));
}

// No jump: both boxes keep the height of their line while they are empty, and
// nothing about them is animated.
UR_TEST(OptimizeWiring_TheBoxesKeepTheirHeight) {
  const std::string pane =
      wiring::FunctionBody(wiring::ReadCode("ConnectPage.cpp"), "void ConnectPage::BuildPaneA() {");
  UR_EXPECT_TRUE(OptimizeInOrder(
      pane, {"providerCountSlot_->set_vhomogeneous(true);",
             "providerCountSlot_->set_transition_type(Gtk::StackTransitionType::NONE);"}));
  const std::string row = wiring::ReadCode("OptimizeRow.cpp");
  const std::string build = wiring::FunctionBody(row, "OptimizeRow::OptimizeRow() {");
  UR_EXPECT_TRUE(OptimizeInOrder(build, {"set_vhomogeneous(true);",
                                         "set_transition_type(Gtk::StackTransitionType::NONE);",
                                         "empty_->set_size_request(-1, kLineHeight);",
                                         "line_->set_size_request(-1, kLineHeight);"}));
  // empty, never gone
  const std::string apply =
      wiring::FunctionBody(row, "void OptimizeRow::Apply(const optimize::Snapshot& snapshot) {");
  UR_EXPECT_TRUE(OptimizeInOrder(
      apply, {"if (!row.shows) {", "set_visible_child(*empty_);", "return;"}));
  UR_EXPECT_FALSE(wiring::Contains(wiring::ReadCode("ConnectPage.cpp"), "optimizeRow_->set_visible"));
}

// The row draws the snapshot, all of it the sdk's: no state of the page's own,
// and the tap only where the snapshot takes one.
UR_TEST(OptimizeWiring_TheRowDrawsTheSnapshot) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  const std::string apply = wiring::FunctionBody(page, "void ConnectPage::ApplyOptimize() {");
  UR_EXPECT_TRUE(OptimizeInOrder(
      apply, {"host_.Optimize();", "row.shown = snapshot.Shown;", "row.state = snapshot.State;",
              "row.canTap = snapshot.CanTap;", "row.progress = snapshot.Progress;",
              "row.automatic = snapshot.Automatic;", "row.result = snapshot.Result;",
              "snapshot.RemovedCount", "row.textKey = snapshot.TextKey;", "optimizeRow_->Apply(row);"}));
  for (const char* own : {"ConnectedNow", "ConnectingNow", "renderedState_", "stats_"}) {
    UR_EXPECT_FALSE(wiring::Contains(apply, own));
  }
  // at each change, and with the page's whole refresh (a device's arrival, a
  // window shown again)
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("ConnectPage.hpp"),
                                  "void OnOptimizeEvent() { ApplyOptimize(); }"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(page, "void ConnectPage::RefreshFeeds(bool force) {"), "ApplyOptimize();"));
  const std::string row = wiring::ReadCode("OptimizeRow.cpp");
  UR_EXPECT_TRUE(OptimizeInOrder(row, {"if (!optimize::RowFor(snapshot_).tap || !on_optimize) return;",
                                       "tapped_ = true;", "on_optimize();"}));
  // its ring is the speed check's, at the sdk's progress
  UR_EXPECT_TRUE(wiring::Contains(row, "ring_->SetProgress(snapshot.progress, Glib::ustring());"));
}

// The words, looked up where they show.
UR_TEST(OptimizeWiring_TheWordsAreTheCatalogs) {
  const std::string row = wiring::ReadCode("OptimizeRow.cpp");
  for (const char* words :
       {"T_(\"connect_optimize\", \"Optimize\")", "T_(\"connect_optimizing\", \"Optimizing…\")",
        "TN_(\"connect_optimize_removed\", \"Removed {} slow provider\",",
        "T_(\"connect_optimize_none\", \"No slow providers to remove\")",
        "T_(\"connect_optimize_failed\", \"Couldn't test the providers\")",
        "T_(\"connect_optimize_hint\","}) {
    UR_EXPECT_TRUE_MSG(words, wiring::Contains(row, words));
  }
}

// To assistive tech the line keeps its place and its focus in every state it
// draws: never insensitive, but off where a tap does nothing, named with its
// percent while a run goes, and what the user should hear is announced.
UR_TEST(OptimizeWiring_TheLineReadsToAssistiveTech) {
  const std::string row = wiring::ReadCode("OptimizeRow.cpp");
  UR_EXPECT_TRUE(OptimizeInOrder(
      row, {"optimize::Announces(snapshot_, snapshot, tapped_);",
            "if (snapshot.state != optimize::kStateReady) tapped_ = false;", "advanced::SpeedRingName(",
            "kit::SetAccessibleLabel(*line_, name);", "GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, hint.c_str()",
            "GTK_ACCESSIBLE_STATE_DISABLED", "row.tap ? FALSE : TRUE",
            "if (announces && get_mapped()) {", "gtk_accessible_announce("}));
  UR_EXPECT_FALSE(wiring::Contains(row, "set_sensitive("));
  UR_EXPECT_FALSE(wiring::Contains(row, "set_focusable(false)"));
}

// The controller opens and closes with the presentation, on the device; its
// close never ends a run, and the row draws what its listener told, also while
// a command holds the device's lock.
UR_TEST(OptimizeWiring_TheControllerFollowsTheDevice) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(OptimizeInOrder(
      wiring::FunctionBody(host, "void SdkHost::OpenOptimizeLocked() {"),
      {"if (!device_ || optimizeVc_) return;", "device_->openOptimizeViewController();",
       "toldOptimize_.Bind();", "optimizeVc_->addListener(",
       "toldOptimize_.Tell(bind, std::move(*snapshot));", "EmitDrawerEvent(DrawerEvent::Optimize);"}));
  const std::string close = wiring::FunctionBody(host, "void SdkHost::CloseOptimizeLocked() {");
  UR_EXPECT_TRUE(OptimizeInOrder(close, {"optimizeSub_.reset();", "toldOptimize_.Drop();",
                                         "optimizeVc_->close();", "optimizeVc_.reset();"}));
  UR_EXPECT_FALSE(wiring::Contains(close, "stopTest"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "void SdkHost::SubscribeDrawer() {"), "OpenOptimizeLocked();"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "void SdkHost::ClosePresentationLocked() {"),
      "CloseOptimizeLocked();"));
  UR_EXPECT_TRUE(OptimizeInOrder(
      wiring::FunctionBody(host, "urnet::OptimizeSnapshot SdkHost::Optimize() {"),
      {"toldOptimize_.LastOr(", "optimizeVc_->getSnapshot()"}));
  UR_EXPECT_TRUE(OptimizeInOrder(
      wiring::FunctionBody(host, "void SdkHost::StartOptimize() {"),
      {"RunCommand(ConnectCommandQueue::Kind::Device,", "if (optimizeVc_) optimizeVc_->optimize();"}));
  // the window hands the event on before it would hold it for a busy queue
  UR_EXPECT_TRUE(OptimizeInOrder(
      wiring::ReadCode("MainWindow.cpp"),
      {"if (event == DrawerEvent::Optimize) {",
       "if (windowVisible_ && connectPage_) connectPage_->OnOptimizeEvent();", "return;",
       "if (host_.CommandsBusy()) {", "drawerEventsOwed_ = true;"}));
}
