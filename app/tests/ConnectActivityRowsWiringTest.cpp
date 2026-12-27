// The connect page's activity pane carries Windows' two status rows under the
// transport bar: the ip family status row (connect/IPV6.md D2), fed by the
// stats push's provider grid, and the extender panel (EXTENDER.md K4), fed by
// the device's extender status. Both are plain rows, always shown: with no
// session the row reads three "disconnected" columns and the panel the
// disconnected network. The panel's one control is the always use extenders
// switch under its rows (sdk EXTENDER-ALWAYS.md), seeded from the device and
// written through it, and with no device read from and written to the
// account's saved setting. The rules themselves are IpFamilyStatusTest.cpp's and
// ExtenderStatusPresentationTest.cpp's; the page, the panel and the host need
// GTK and the SDK, so this reads their sources. So do the routing-decision
// rows under them, which are reconciled in place (KeyedReconcileTest.cpp has
// the plan), aged by the clock, filtered by verdict and search and folded by
// host (ConnectionFilterTest.cpp has the rules).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "ThemePalette.hpp"

#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadActivitySource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// From the definition that starts with `signature` to the closing brace in
// column 0 that ends it.
std::string ActivityBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool Mentions(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

// Every needle occurs, in this order.
bool InSequence(const std::string& text, std::initializer_list<const char*> needles) {
  size_t at = 0;
  for (const char* needle : needles) {
    at = text.find(needle, at);
    if (at == std::string::npos) return false;
    at += 1;
  }
  return true;
}

}  // namespace

// Windows' order: the remote chart, the transport bar, the ip family status
// row, the extender panel, then the connections group.
UR_TEST(ConnectActivity_TheTwoRowsSitUnderTheTransportBar) {
  const std::string pane =
      ActivityBody(ReadActivitySource("ConnectPage.cpp"), "void ConnectPage::BuildPaneB()");
  UR_EXPECT_TRUE(InSequence(pane, {"paneB_.content->append(*chartRow);",
                                   "paneB_.content->append(*transportRow);",
                                   "ipFamilyStatusRow_ = Gtk::make_managed<IpFamilyStatusRow>();",
                                   "paneB_.content->append(*ipFamilyStatusRow_);",
                                   "extenderPanel_ = Gtk::make_managed<ExtenderPanel>();",
                                   "paneB_.content->append(*extenderPanel_);",
                                   "T_(\"connections\", \"Connections\")"}));
  // nothing of either row comes before the transport bar
  const size_t transport = pane.find("paneB_.content->append(*transportRow);");
  UR_EXPECT_TRUE(transport != std::string::npos);
  UR_EXPECT_TRUE(pane.find("ipFamilyStatusRow_") > transport);
  UR_EXPECT_TRUE(pane.find("extenderPanel_") > transport);
  // plain rows: neither is a button or opens anything; the panel's one
  // control is the always use extenders switch, which writes its setting
  UR_EXPECT_TRUE(!Mentions(pane, "ipFamilyStatusRow_->on_"));
  UR_EXPECT_TRUE(pane.find("extenderPanel_->on_") == pane.rfind("extenderPanel_->on_"));
  UR_EXPECT_TRUE(InSequence(pane, {"extenderPanel_->on_always_use_extenders_toggled = [this](bool on) {",
                                   "host_.SetAlwaysUseExtenders(on);"}));
}

// The row rides the stats push's grid, the panel the extender status: on its
// own event, and re-read on the page's clock, where a device that went away is
// noticed.
UR_TEST(ConnectActivity_TheRowsAreFedTheirFeeds) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  UR_EXPECT_TRUE(Mentions(ActivityBody(page, "void ConnectPage::ApplyStats("),
                          "ipFamilyStatusRow_->SetGrid(stats.gridPoints);"));
  const std::string events = ActivityBody(page, "void ConnectPage::OnHostEvent(");
  UR_EXPECT_TRUE(InSequence(events, {"case DrawerEvent::ExtenderStatus:",
                                     "extenderPanel_->SetStatus(host_.ToldExtenderStatus());",
                                     "break;"}));
  UR_EXPECT_TRUE(Mentions(ActivityBody(page, "void ConnectPage::RefreshFeeds("),
                          "extenderPanel_->SetStatus(host_.GetExtenderStatus());"));
}

// The host raises the event from the device's own listener and reads the
// device's status, with nothing to read without a device.
UR_TEST(ConnectActivity_TheHostRaisesTheExtenderStatus) {
  const std::string host = ReadActivitySource("SdkHost.cpp");
  UR_EXPECT_TRUE(InSequence(host, {"device_->addExtenderStatusChangeListener(",
                                   "EmitDrawerEvent(DrawerEvent::ExtenderStatus);"}));
  const std::string read =
      ActivityBody(host, "std::optional<urnet::ExtenderStatus> SdkHost::GetExtenderStatus()");
  UR_EXPECT_TRUE(InSequence(read, {"if (!device_) return std::nullopt;",
                                   "return device_->getExtenderStatus();"}));
  UR_EXPECT_TRUE(Mentions(ReadActivitySource("SdkHost.hpp"), "ExtenderStatus,"));
}

// The always use extenders switch (sdk EXTENDER-ALWAYS.md): a forced refresh
// (a device arriving or leaving, a re-show, the build) seeds it before the
// status is read. The host reads and writes the session's device, and with
// no device the account's saved setting (LocalState), under mutex_, which
// binding a device holds: a write with no device is saved before the next
// DeviceRemote, built on the same network space, queues the saved setting for
// its device (sdk device_remote_saved_settings.go).
UR_TEST(ConnectActivity_TheAlwaysUseExtendersSwitchIsSeededAndWritten) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::RefreshFeeds("),
                            {"if (force) extenderPanel_->SeedAlwaysUseExtenders(host_.GetAlwaysUseExtenders());",
                             "extenderPanel_->SetStatus(host_.GetExtenderStatus());"}));
  const std::string host = ReadActivitySource("SdkHost.cpp");
  UR_EXPECT_TRUE(InSequence(ActivityBody(host, "bool SdkHost::GetAlwaysUseExtenders()"),
                            {"if (device_) return device_->getAlwaysUseExtenders();",
                             "return localState_ && localState_->getAlwaysUseExtenders();"}));
  UR_EXPECT_TRUE(InSequence(ActivityBody(host, "void SdkHost::SetAlwaysUseExtenders(bool on)"),
                            {"std::scoped_lock lock(mutex_);", "if (device_) {",
                             "device_->setAlwaysUseExtenders(on);", "return;",
                             "if (localState_) localState_->setAlwaysUseExtenders(on);"}));
  // the saved setting is the one the next device's remote reads: the local
  // state is the network space's, the remote is built on that space, and
  // binding it holds mutex_
  UR_EXPECT_TRUE(InSequence(host, {"asyncLocalState_ = networkSpace_->getAsyncLocalState();",
                                   "localState_ = asyncLocalState_->getLocalState();"}));
  UR_EXPECT_TRUE(Mentions(host, "device_ = urnet::newDeviceRemoteWithDefaults(*networkSpace_, clientJwt,"));
  UR_EXPECT_TRUE(Mentions(ReadActivitySource("SdkHost.hpp"),
                          "TunnelStartResult BindRemoteDeviceLocked("));
}

// The panel hands every status to the switch before it drops an unchanged
// one, writes only the user's own flip, and draws the switch's model: its
// position under the echo guard, and the line only with the switch on. The
// status's two fields reach it.
UR_TEST(ConnectActivity_ThePanelDrawsTheAlwaysUseExtendersSwitch) {
  const std::string panel = ReadActivitySource("ExtenderPanel.cpp");
  const std::string status =
      ActivityBody(panel, "void ExtenderPanel::SetStatus(const std::optional<urnet::ExtenderStatus>& status)");
  UR_EXPECT_TRUE(InSequence(status, {"status && status->NoExtenderReachable",
                                     "alwaysUseExtenders_.WithStatus(status && status->AlwaysUseExtenders)",
                                     "if (rendered_ && panel == panel_)"}));
  UR_EXPECT_TRUE(InSequence(ActivityBody(panel, "void ExtenderPanel::OnAlwaysUseExtendersToggled()"),
                            {"if (applyingAlwaysUseExtenders_) return;",
                             "alwaysUseExtenders_.Tapped(on)",
                             "on_always_use_extenders_toggled(on)"}));
  const std::string apply = ActivityBody(panel, "void ExtenderPanel::ApplyAlwaysUseExtenders()");
  UR_EXPECT_TRUE(InSequence(apply, {"applyingAlwaysUseExtenders_ = true;",
                                    "alwaysSwitch_->set_active(alwaysUseExtenders_.on);",
                                    "applyingAlwaysUseExtenders_ = false;"}));
  UR_EXPECT_TRUE(Mentions(apply, "alwaysUseExtenders_.NoExtenderReachableShown(panel_.noExtenderReachable)"));
  // always available: the switch is never made insensitive
  UR_EXPECT_TRUE(!Mentions(panel, "alwaysSwitch_->set_sensitive("));
  // the three strings, by their store keys
  UR_EXPECT_TRUE(Mentions(panel, "T_(\"always_use_extenders\", \"Always use extenders\")"));
  UR_EXPECT_TRUE(Mentions(panel, "T_(\"always_use_extenders_help\""));
  UR_EXPECT_TRUE(Mentions(panel, "T_(\"no_extender_reachable\", \"No extender reachable\")"));
}

// Windows' visibility rule: the panel is always shown, and "0 of 0" is faint.
UR_TEST(ConnectActivity_ThePanelNeverHides) {
  const std::string panel = ReadActivitySource("ExtenderPanel.cpp");
  const std::string render = ActivityBody(panel, "void ExtenderPanel::Render()");
  UR_EXPECT_TRUE(!render.empty());
  UR_EXPECT_TRUE(!Mentions(render, "set_visible(panel_"));
  UR_EXPECT_TRUE(!Mentions(render, "set_visible(false)"));
  UR_EXPECT_TRUE(Mentions(render, "panel_.countFaint() ? \"ur-label-faint\" : \"dim-label\""));
  // the dot uses the connect status line's colors
  UR_EXPECT_TRUE(Mentions(panel, "case extender::StatusDot::Yellow: return kUrYellow;"));
}

// The decision rows are reconciled in place by key: only the Advanced Mode
// flip, which changes the row type, still clears the list. A push rewrites
// the rows it keeps, so an Advanced row keeps its focus and hover.
UR_TEST(ConnectActivity_TheRowsReconcileInPlace) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  const std::string list = ActivityBody(page, "void ConnectPage::ApplyConnectionsList(");
  UR_EXPECT_TRUE(InSequence(list, {"if (connectionRowsSelectable_ != advanced_) {",
                                   "RemoveAllChildren(*connectionsHost_);",
                                   "connectionRowsSelectable_ = advanced_;", "}",
                                   "reconcile::Plan(onScreen, keys)"}));
  const size_t clear = list.find("RemoveAllChildren(");
  UR_EXPECT_TRUE(clear != std::string::npos);
  UR_EXPECT_TRUE(list.find("RemoveAllChildren(", clear + 1) == std::string::npos);
  UR_EXPECT_TRUE(Mentions(list, "case reconcile::StepKind::Update:"));
  UR_EXPECT_TRUE(Mentions(list, "UpdateConnectionRow(*at, visible[step.wantedIndex]);"));
  UR_EXPECT_TRUE(Mentions(list, "connectionsHost_->remove(*at->root);"));
  UR_EXPECT_TRUE(Mentions(list, "connectionsHost_->reorder_child_after("));
  UR_EXPECT_TRUE(Mentions(list, "connectionsHost_->insert_child_after("));
  // the key: the decision's id, or its time and title when it has none
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "std::string ConnectionRowKey("),
                            {"return \"a:\" + *action.BlockActionId;",
                             "return \"t:\" + std::to_string(action.Time)"}));
}

// The meta line leads with the decision's age, which the 1s clock re-renders
// from the row's own counters without a feed push.
UR_TEST(ConnectActivity_TheClockAgesTheRows) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "std::string ConnectionRowMeta("),
                            {"if (0 < timeMs) meta += RelativeTime((nowMs - timeMs) / 1000)",
                             "FormatByteCountCompact(byteCount)",
                             "FormatCountCompact(packetCount)"}));
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::Tick()"),
                            {"if (tickCount_ % 10 == 0) {", "RefreshConnectionRowTimes();"}));
  const std::string ages = ActivityBody(page, "void ConnectPage::RefreshConnectionRowTimes()");
  UR_EXPECT_TRUE(Mentions(ages, "WriteConnectionRowMeta(row, nowMs);"));
  UR_EXPECT_TRUE(!Mentions(ages, "host_."));
}

// Under the Connections header: the verdict segments, then the search row,
// then the list; Clear rides the header's trailing slot.
UR_TEST(ConnectActivity_TheFilterRowsSitOverTheList) {
  const std::string pane =
      ActivityBody(ReadActivitySource("ConnectPage.cpp"), "void ConnectPage::BuildPaneB()");
  UR_EXPECT_TRUE(InSequence(pane, {"T_(\"connections\", \"Connections\")",
                                   "connectionsClear_ = Gtk::make_managed<Gtk::Button>(T_(\"clear\", \"Clear\"));",
                                   "connectionsHeader.trailing->append(*connectionsClear_);",
                                   "T_(\"adv_filter_all\", \"All\")",
                                   "T_(\"blocked\", \"Blocked\")",
                                   "T_(\"adv_filter_tunnelled\", \"Tunnelled\")",
                                   "T_(\"adv_filter_bypassed\", \"Bypassed\")",
                                   "kit::MakePaneSearchRow(T_(\"adv_search_connections\"",
                                   "paneB_.content->append(*connectionsScroll_);"}));
  // a segment's or the field's own handler stands down under the echo guard
  UR_EXPECT_TRUE(InSequence(pane, {"if (updatingControls_ || !button->get_active()) return;",
                                   "OnConnectionsVerdictChanged(verdict);"}));
  UR_EXPECT_TRUE(InSequence(pane, {"connectionsSearch_->signal_changed().connect(",
                                   "if (updatingControls_) return;",
                                   "connection_filter::NormalizeQuery(",
                                   "ApplyConnectionsList(/*resetScroll=*/true);"}));
}

// The Provide, connection type and verdict rows sit in narrow panes: a longer
// language's words end in "…" there, and the tooltip and the screen reader have
// them whole (kit::MakeSegment).
UR_TEST(ConnectActivity_ANarrowRowsChoicesKeepTheirWords) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  for (const char* segment :
       {"provideAuto_ = kit::MakeSegment(T_(\"auto\", \"Auto\"));",
        "provideAlways_ = kit::MakeSegment(T_(\"always\", \"Always\"));",
        "provideNetwork_ = kit::MakeSegment(T_(\"network\", \"Network\"));",
        "provideNever_ = kit::MakeSegment(T_(\"never\", \"Never\"));",
        "modeAuto_ = kit::MakeSegment(T_(\"window_type_auto\", \"Auto\"));",
        "modeWeb_ = kit::MakeSegment(T_(\"window_type_quality\", \"Web\"));",
        "modeStreaming_ = kit::MakeSegment(T_(\"window_type_speed\", \"Streaming\"));",
        "slot = kit::MakeSegment(text);"}) {
    UR_EXPECT_TRUE_MSG(segment, Mentions(page, segment));
  }
  UR_EXPECT_TRUE(InSequence(
      ActivityBody(ReadActivitySource("PaneKit.cpp"), "Gtk::ToggleButton* MakeSegment("),
      {"label->set_ellipsize(Pango::EllipsizeMode::END);", "segment->set_tooltip_text(text);",
       "SetAccessibleLabel(*segment, text);"}));
}

// The filter runs over the cached feed inside the one pass, before the cap,
// and a filter change reads its result from the top.
UR_TEST(ConnectActivity_TheFilterRunsInsideTheReconcile) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  const std::string list = ActivityBody(page, "void ConnectPage::ApplyConnectionsList(");
  UR_EXPECT_TRUE(InSequence(list, {"connection_filter::Passes(verdictFilter_, connectionsQuery_,",
                                   "++passed;",
                                   "if (visible.size() >= kMaxConnectionRows) continue;",
                                   "reconcile::Plan(onScreen, keys)",
                                   "if (resetScroll && connectionsScroll_)",
                                   "connection_filter::CountFor(",
                                   "T_(\"of_total\", \"of {}\")",
                                   "connectionsClear_->set_visible("}));
  UR_EXPECT_TRUE(!Mentions(list, "host_."));
  UR_EXPECT_TRUE(Mentions(ActivityBody(page, "void ConnectPage::ApplySessionCardsVisibility()"),
                          "connection_filter::ShowList("));
}

// Clear puts the verdict, the search and the fold back behind the echo
// guard, so the controls' own handlers stay quiet, and runs the pass once.
UR_TEST(ConnectActivity_ClearResetsEverythingInOnePass) {
  const std::string clear = ActivityBody(ReadActivitySource("ConnectPage.cpp"),
                                         "void ConnectPage::OnConnectionsClearFilters()");
  UR_EXPECT_TRUE(InSequence(clear, {"verdictFilter_ = connection_filter::Verdict::All;",
                                    "connectionsQuery_.clear();",
                                    "connectionsGrouped_ = false;",
                                    "updatingControls_ = true;",
                                    "verdictAll_->set_active(true);",
                                    "connectionsSearch_->set_text(\"\");",
                                    "connectionsGroupToggle_->set_active(false);",
                                    "updatingControls_ = wasUpdating;",
                                    "ApplyConnectionsList(/*resetScroll=*/true);"}));
  const size_t pass = clear.find("ApplyConnectionsList(");
  UR_EXPECT_TRUE(pass != std::string::npos &&
                 clear.find("ApplyConnectionsList(", pass + 1) == std::string::npos);
}

// Group by host rides the search row and folds the filtered decisions inside
// the same pass, one row per host keyed by the host; a group row's click
// searches for its host with the fold off, in one pass.
UR_TEST(ConnectActivity_GroupByHostFoldsInsideThePass) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::BuildPaneB()"),
                            {"kit::MakePaneSearchRow(T_(\"adv_search_connections\"",
                             "T_(\"adv_group_by_host\", \"Group by host\")",
                             "connectionsGroupToggle_->property_active().signal_changed()",
                             "if (updatingControls_) return;",
                             "connectionsGrouped_ = grouped;",
                             "ApplyConnectionsList(/*resetScroll=*/true);",
                             "paneB_.content->append(*search.root);"}));
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::ApplyConnectionsList("),
                            {"connection_filter::Passes(", "if (connectionsGrouped_) {",
                             "members.push_back(FoldMemberOf(*it));",
                             "connection_filter::FoldGroups(members);",
                             "keys.push_back(\"g:\" + group.host);", "reconcile::Plan(",
                             "connectionsGrouped_,", "connection_filter::ClearOffered("}));
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "ConnectPage::ConnectionRow ConnectPage::BuildConnectionRow("),
                            {"if (row.group) {", "DrillIntoConnectionGroup(host);", "} else {",
                             "SelectConnection(id);"}));
  const std::string drill =
      ActivityBody(page, "void ConnectPage::DrillIntoConnectionGroup(const std::string& host)");
  UR_EXPECT_TRUE(InSequence(drill, {"if (host.empty()) return;", "connectionsGrouped_ = false;",
                                    "connectionsQuery_ = connection_filter::NormalizeQuery(host);",
                                    "updatingControls_ = true;",
                                    "connectionsGroupToggle_->set_active(false);",
                                    "connectionsSearch_->set_text(host);",
                                    "updatingControls_ = wasUpdating;",
                                    "ApplyConnectionsList(/*resetScroll=*/true);"}));
  // a group row's figures lead with its count
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "std::string ConnectionRowMeta("),
                            {"if (0 < groupConnections) meta = ConnectionCountText(", "RelativeTime("}));
  UR_EXPECT_TRUE(Mentions(ActivityBody(page, "std::string ConnectionCountText("),
                          "TN_(\"adv_connection_count\", \"{} connection\", \"{} connections\","));
}

// The verdict ratio bar sits under the Connections header, decorative, and is
// recomputed on the block-actions and block-stats pushes, never per frame.
UR_TEST(ConnectActivity_TheRatioBarRidesTheFeedPushes) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::BuildPaneB()"),
                            {"paneB_.content->append(*connectionsHeader.root);",
                             "verdictRatioBar_ = Gtk::make_managed<Gtk::DrawingArea>();",
                             "verdictRatioBar_->set_content_height(3);",
                             "kit::MarkDecorative(*verdictRatioBar_);",
                             "paneB_.content->append(*verdictRatioBar_);",
                             "T_(\"adv_filter_all\", \"All\")"}));
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::ApplyVerdictRatioBar()"),
                            {"if (!action.Block && action.Local) ++bypassed;",
                             "connection_filter::VerdictRatio(",
                             "verdictRatioBar_->set_visible(ratio.has_value());",
                             "verdictRatioBar_->queue_draw();"}));
  UR_EXPECT_TRUE(Mentions(ActivityBody(page, "void ConnectPage::ApplyConnectionsList("),
                          "ApplyVerdictRatioBar();"));
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::RefreshFeeds("),
                            {"host_.BlockStatsSnapshot()", "ApplyVerdictRatioBar();"}));
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::OnHostEvent("),
                            {"case DrawerEvent::BlockStats:", "ApplyVerdictRatioBar();", "break;"}));
  UR_EXPECT_TRUE(!Mentions(ActivityBody(page, "void ConnectPage::Tick()"), "ApplyVerdictRatioBar"));
}

// The list keeps three rows at the minimum window height: below that the
// pane's own scroller takes over rather than squeezing the list out.
UR_TEST(ConnectActivity_TheListKeepsAFloor) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  UR_EXPECT_TRUE(Mentions(page, "constexpr int kConnectionsListFloor = 3 * kListRowHeight;"));
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::BuildPaneB()"),
                            {"connectionsScroll_->set_vexpand(true);",
                             "connectionsScroll_->set_min_content_height(kConnectionsListFloor);",
                             "paneB_.content->append(*connectionsScroll_);"}));
}

// Pane A's scroller fades its bottom edge while the peers list overflows;
// the activity pane's live list does not, since rows churning under a fade
// flicker. GTK draws the bottom undershoot only while content continues
// below, so the CSS is the whole rule.
UR_TEST(ConnectActivity_OnlyThePeersPaneFades) {
  const std::string page = ReadActivitySource("ConnectPage.cpp");
  UR_EXPECT_TRUE(InSequence(ActivityBody(page, "void ConnectPage::BuildPaneA()"),
                            {"paneA_ = kit::MakePane(", "paneA_.scroller->add_css_class(\"ur-fade-bottom\");"}));
  UR_EXPECT_TRUE(!Mentions(ActivityBody(page, "void ConnectPage::BuildPaneB()"), "ur-fade-bottom"));
  UR_EXPECT_TRUE(Mentions(ReadActivitySource("PaneKit.cpp"), "pane.scroller = scroller;"));
  // the stylesheet as the dark scheme writes it out (ThemePalette.hpp)
  UR_EXPECT_TRUE(InSequence(urnw::theme::RenderCss(ReadActivitySource("UrTheme.cpp"),
                                                   urnw::theme::Scheme::Dark),
                            {"scrolledwindow.ur-fade-bottom > undershoot.bottom {",
                             "background-image: linear-gradient(to top, #101010, alpha(#101010, 0) 28px);"}));
}
