// The tray menu's rows (TrayNetworkMenu.hpp) over the presentation's rows
// (NetworkMenuPresentation.hpp): the sdk's order and the presentation's
// labels, other devices' words filtered for display, stable ids while a row
// stays the same, copies only of shown rows, the Listeners submenu and its
// "Review in app", and the menu's settings. TrayMenuSniSmoke.py runs the same
// rows through Tray.cpp's dbusmenu over D-Bus.
//
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "TrayNetworkMenu.hpp"

namespace {

using namespace urnw::tray_network_menu;
namespace nm = urnw::networkmenu;

nm::Words English() {
  nm::Words words;
  words.lookup = [](const nm::Text& text) { return std::string(text.english); };
  words.more = [](int64_t count) { return std::to_string(count) + " more"; };
  words.questions = [](int64_t n) { return std::to_string(n) + (n == 1 ? " question" : " questions"); };
  words.unmerged = [](int64_t n) { return std::to_string(n) + " unmerged"; };
  words.problems = [](int64_t n) { return std::to_string(n) + (n == 1 ? " problem" : " problems"); };
  words.progress = [](const nm::Program& program) {
    return program.needsYouCount ? "Needs you" : program.busy;
  };
  words.pairedTitle = [](size_t n) { return "Paired devices (" + std::to_string(n) + ")"; };
  words.store = [](const std::string& name) { return "On " + name; };
  words.sync = [](const nm::Snapshot& snapshot) {
    auto count = std::to_string(snapshot.syncWaitingCount);
    return snapshot.syncOffline ? snapshot.syncHolder + " is offline · " + count + " changes waiting"
                                : count + " changes waiting for " + snapshot.syncHolder;
  };
  return words;
}

nm::Snapshot Devices() {
  nm::Snapshot snapshot;
  snapshot.active = true;
  snapshot.loaded = true;
  snapshot.hasThisDevice = true;
  snapshot.thisDevice = nm::Device{"this_device", "Linux", true, "self-address"};
  snapshot.peers = {
      {"Z", "Windows", true, "peer-1-address"},
      {"A", "", true, "peer-2-address"},
      {"Offline_device", "macOS", false, "peer_3-address"},
  };
  snapshot.peerOverflowCount = 20;
  return snapshot;
}

nm::Menu MenuOf(const nm::Snapshot& snapshot) { return nm::MenuOf(snapshot, English()); }

// The first row of `rows` whose label is `label`, or null.
const Row* Labeled(const std::vector<Row>& rows, const std::string& label) {
  for (const Row& row : rows) {
    if (row.label == label) return &row;
  }
  return nullptr;
}

bool Any(const LayoutChanges& changes) { return changes.root || changes.devices || changes.listeners || changes.programs; }

}  // namespace

UR_TEST(TrayNetworkMenu_PreservesSdkOrderAndCopiesPresentedAddresses) {
  Rows rows;
  UR_EXPECT_TRUE(Any(rows.Set(MenuOf(Devices()))));
  UR_EXPECT_TRUE(rows.active());
  UR_EXPECT_EQ(2u, rows.top().size());
  UR_EXPECT_TRUE(rows.top()[0].label == "This device");
  UR_EXPECT_TRUE(rows.top()[1].label == "this_device — Linux");
  UR_EXPECT_TRUE(rows.devicesTitle() == "Devices");
  // Z, A, a separator, the Offline header, the offline device, a separator,
  // the overflow line
  UR_EXPECT_EQ(7u, rows.devices().size());
  UR_EXPECT_TRUE(rows.devices()[0].label == "Z — Windows");
  UR_EXPECT_TRUE(rows.devices()[1].label == "A");
  UR_EXPECT_TRUE(rows.devices()[3].label == "Offline");
  const Row& offline = rows.devices()[4];
  const int offlineId = offline.id;
  UR_EXPECT_TRUE(EscapeMnemonics(offline.label) == "Offline__device — macOS");
  UR_EXPECT_TRUE(rows.devices()[6].label == "20 more");
  UR_EXPECT_FALSE(rows.showsListeners());
  // a row copies only once its host has been shown it
  UR_EXPECT_FALSE(rows.CopyText(offlineId).has_value());
  const int ownId = rows.top()[1].id;
  rows.NoteDisplayed(ownId);
  rows.NoteDisplayed(offlineId);
  UR_EXPECT_TRUE(rows.CopyText(ownId) == "self-address");
  UR_EXPECT_TRUE(rows.CopyText(offlineId) == "peer_3-address");
  // a header copies nothing, shown or not
  const int headerId = rows.devices()[3].id;
  rows.NoteDisplayed(headerId);
  UR_EXPECT_FALSE(rows.CopyText(headerId).has_value());
  UR_EXPECT_FALSE(Any(rows.Set(MenuOf(Devices()))));
  UR_EXPECT_TRUE(rows.CopyText(offlineId) == "peer_3-address");
}

UR_TEST(TrayNetworkMenu_FlattensDisplayedFieldsAndPreservesExactCopyText) {
  Rows rows;
  auto snapshot = Devices();
  const std::string originalAddress = u8"raw_\r\n\taddress\u2028\u2029";
  snapshot.thisDevice.name = u8"Desk_\tNorth\r\nFloor\u2028Two\u2029HQ\x01";
  snapshot.thisDevice.platform = "Linux\rWorkstation";
  snapshot.thisDevice.copyText = originalAddress;
  snapshot.peers[0].name = u8"訪問_\nRoom\u202E";
  snapshot.peers[0].platform = "macOS\xC2\x85" "Next\vLine\fHere";
  UR_EXPECT_TRUE(Any(rows.Set(MenuOf(snapshot))));
  const Row& own = rows.top()[1];
  UR_EXPECT_TRUE(own.label == "Desk_ North Floor Two HQ — Linux Workstation");
  UR_EXPECT_TRUE(EscapeMnemonics(own.label) == "Desk__ North Floor Two HQ — Linux Workstation");
  // the bidi override is dropped (DisplayText.hpp), the line breaks read as spaces
  UR_EXPECT_TRUE(rows.devices()[0].label == u8"訪問_ Room — macOS Next Line Here");
  const int id = own.id;
  rows.NoteDisplayed(id);
  UR_EXPECT_TRUE(rows.CopyText(id) == originalAddress);

  // words that read the same once filtered keep the row and its id
  snapshot.thisDevice.name = "Desk_ North Floor Two HQ";
  snapshot.thisDevice.platform = "Linux Workstation";
  snapshot.peers[0].name = u8"訪問_ Room";
  UR_EXPECT_FALSE(Any(rows.Set(MenuOf(snapshot))));
  UR_EXPECT_EQ(id, rows.top()[1].id);
  UR_EXPECT_TRUE(rows.CopyText(id) == originalAddress);
}

UR_TEST(TrayNetworkMenu_PeerUpdatesDoNotChangeTheRootLayout) {
  Rows rows;
  auto snapshot = Devices();
  const auto first = rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(first.root && first.devices);
  UR_EXPECT_FALSE(first.listeners);

  const int ownId = rows.top()[1].id;
  rows.NoteDisplayed(ownId);
  snapshot.peers[0].name = "Another name";
  ++snapshot.peerOverflowCount;
  const auto changedPeers = rows.Set(MenuOf(snapshot));
  UR_EXPECT_FALSE(changedPeers.root);
  UR_EXPECT_TRUE(changedPeers.devices);
  UR_EXPECT_TRUE(rows.CopyText(ownId) == "self-address");

  snapshot.hasThisDevice = false;
  const auto noThisDevice = rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(noThisDevice.root);
  UR_EXPECT_FALSE(noThisDevice.devices);
  UR_EXPECT_TRUE(rows.top().empty());
  UR_EXPECT_FALSE(rows.CopyText(ownId).has_value());
}

UR_TEST(TrayNetworkMenu_StableRowsKeepFocusAndChangedAddressesNeedNewIds) {
  Rows rows;
  auto snapshot = Devices();
  rows.Set(MenuOf(snapshot));
  const int surviving = rows.devices()[0].id;
  const int changed = rows.devices()[1].id;
  rows.NoteDisplayed(surviving);
  rows.NoteDisplayed(changed);
  std::swap(snapshot.peers[0], snapshot.peers[1]);
  snapshot.peers[0].copyText = "updated-address";
  UR_EXPECT_TRUE(Any(rows.Set(MenuOf(snapshot))));
  UR_EXPECT_EQ(surviving, rows.devices()[1].id);
  UR_EXPECT_TRUE(rows.CopyText(surviving) == "peer-1-address");
  UR_EXPECT_FALSE(rows.CopyText(changed).has_value());
  const int updated = rows.devices()[0].id;
  UR_EXPECT_TRUE(updated != changed);
  UR_EXPECT_FALSE(rows.CopyText(updated).has_value());
  rows.NoteDisplayed(updated);
  UR_EXPECT_TRUE(rows.CopyText(updated) == "updated-address");

  snapshot.peers[0].name = "Renamed";
  UR_EXPECT_TRUE(Any(rows.Set(MenuOf(snapshot))));
  UR_EXPECT_FALSE(rows.CopyText(updated).has_value());
}

UR_TEST(TrayNetworkMenu_ErrorsAndClosingRetireExposedRows) {
  auto snapshot = Devices();
  Rows rows;
  rows.Set(MenuOf(snapshot));
  const int old = rows.top()[1].id;
  rows.NoteDisplayed(old);
  snapshot.loaded = false;
  snapshot.hasThisDevice = false;
  snapshot.peers.clear();
  snapshot.errorId = nm::kErrorSignInRequired;
  const auto rejected = rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rejected.root && rejected.devices);
  UR_EXPECT_TRUE(rows.top().empty());
  UR_EXPECT_EQ(1u, rows.devices().size());
  UR_EXPECT_TRUE(rows.devices()[0].label == "Sign in again to manage devices.");
  UR_EXPECT_FALSE(rows.CopyText(old).has_value());
  // a readout that does not read says so, never Loading
  snapshot.errorId = "load_failed";
  const auto failed = rows.Set(MenuOf(snapshot));
  UR_EXPECT_FALSE(failed.root);
  UR_EXPECT_TRUE(failed.devices);
  UR_EXPECT_TRUE(rows.devices()[0].label == "Couldn't load your devices.");

  rows.Set(MenuOf(Devices()));
  const int next = rows.top()[1].id;
  UR_EXPECT_TRUE(next != old);
  rows.NoteDisplayed(next);
  rows.Clear();
  UR_EXPECT_FALSE(rows.active());
  rows.Set(MenuOf(Devices()));
  UR_EXPECT_FALSE(rows.CopyText(next).has_value());
  UR_EXPECT_TRUE(rows.top()[1].id != next);
}

// The Listeners submenu (D3): its rows copy as the devices' do, "Review in
// app" opens the app, and a listeners change touches only that submenu.
UR_TEST(TrayNetworkMenu_ListenersCopyShownEntriesAndReviewOpensTheApp) {
  auto snapshot = Devices();
  snapshot.listenersState = nm::kListenersShown;
  nm::ListenerGroup own;
  own.deviceName = "this_device";
  own.thisDevice = true;
  own.entries = {{"100.88.1.20:5432", "postgres", "reachable", "", "100.88.1.20:5432"}};
  nm::ListenerGroup peer;
  peer.deviceName = "build_1";
  peer.reviewInApp = true;
  snapshot.listenerGroups = {own, peer};
  Rows rows;
  const auto first = rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(first.root && first.devices && first.listeners);
  UR_EXPECT_TRUE(rows.showsListeners());
  UR_EXPECT_TRUE(rows.listenersTitle() == "Listeners");
  const Row* entry = Labeled(rows.listeners(), "100.88.1.20:5432 (postgres)");
  UR_EXPECT_TRUE(entry != nullptr);
  const int entryId = entry->id;
  UR_EXPECT_FALSE(rows.CopyText(entryId).has_value());
  rows.NoteDisplayed(entryId);
  UR_EXPECT_TRUE(rows.CopyText(entryId) == "100.88.1.20:5432");
  const Row* review = Labeled(rows.listeners(), "Review in app");
  UR_EXPECT_TRUE(review != nullptr);
  UR_EXPECT_TRUE(rows.OpensApp(review->id));
  rows.NoteDisplayed(review->id);
  UR_EXPECT_FALSE(rows.CopyText(review->id).has_value());
  UR_EXPECT_FALSE(rows.OpensApp(entryId));

  snapshot.listenerGroups[0].entries[0].description = "db";
  const auto changed = rows.Set(MenuOf(snapshot));
  UR_EXPECT_FALSE(changed.root || changed.devices);
  UR_EXPECT_TRUE(changed.listeners);
  UR_EXPECT_FALSE(rows.CopyText(entryId).has_value());

  // until the person acknowledges the listing: one row, which opens the app
  snapshot.listenersState = nm::kListenersReviewInApp;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_EQ(1u, rows.listeners().size());
  UR_EXPECT_TRUE(rows.OpensApp(rows.listeners()[0].id));
  // no listeners where sidecar has none: the submenu goes, which the root says
  snapshot.listenersState = nm::kListenersUnavailable;
  const auto gone = rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(gone.root);
  UR_EXPECT_FALSE(rows.showsListeners());
}

// An opening lasts as long as the sdk's own (OpenMaxDuration, 10 minutes), a
// closed menu takes a click for a moment only, and the controller is tried
// again soon while a command holds the Api; each instance is its own.
UR_TEST(TrayNetworkMenu_DefaultSettingsMatchTheSdkOpening) {
  const Settings settings = DefaultSettings();
  UR_EXPECT_EQ(10 * 60 * 1000, settings.openMs);
  UR_EXPECT_TRUE(0 < settings.closedClickMs && settings.closedClickMs < 1000);
  UR_EXPECT_TRUE(0 < settings.controllerRetryMs && settings.controllerRetryMs < 1000);
  Settings changed = DefaultSettings();
  changed.openMs = 1;
  UR_EXPECT_EQ(1, changed.openMs);
  UR_EXPECT_EQ(10 * 60 * 1000, DefaultSettings().openMs);
}

// The sdk supplies the mark and route. An island's row remains last even
// with an overflow line. No mark ever changes what a click copies.
UR_TEST(TrayNetworkMenu_IslandAndIndexer) {
  auto snapshot = Devices();
  snapshot.showPairDevice = true;
  snapshot.peers[0].paired = true;
  Rows rows;
  rows.Set(MenuOf(snapshot));
  const auto& marked = rows.devices().front();
  UR_EXPECT_TRUE(marked.label == "Z — Windows · paired");
  rows.NoteDisplayed(marked.id);
  UR_EXPECT_TRUE(rows.CopyText(marked.id) == "peer-1-address");
  const auto& pair = rows.devices().back();
  UR_EXPECT_TRUE(pair.label == "Pair a device…");
  const int id = pair.id;
  UR_EXPECT_FALSE(rows.Destination(id).has_value());
  rows.NoteDisplayed(id);
  UR_EXPECT_TRUE(rows.Destination(id)->screen == nm::Screen::PairedDevices);
  UR_EXPECT_FALSE(rows.CopyText(id).has_value());
  rows.Set(MenuOf(Devices()));
  UR_EXPECT_FALSE(rows.Destination(id).has_value());
  UR_EXPECT_TRUE(Labeled(rows.devices(), "Pair a device…") == nullptr);
  UR_EXPECT_TRUE(rows.devices().front().label == "Z — Windows");
}

// D1 shows ST2 ahead of This device and takes the user to Storage.
UR_TEST(TrayNetworkMenu_CommunitySyncStates) {
  auto snapshot = Devices();
  snapshot.showSyncStatus = true;
  snapshot.syncHolder = "test store";
  snapshot.syncWaitingCount = 12;
  Rows rows;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.top()[0].label == "12 changes waiting for test store");
  UR_EXPECT_TRUE(rows.top()[1].label == "This device");
  const int id = rows.top()[0].id;
  rows.NoteDisplayed(id);
  UR_EXPECT_TRUE(rows.Destination(id)->screen == nm::Screen::Storage);
  snapshot.syncOffline = true;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.top()[0].label == "test store is offline · 12 changes waiting");
  UR_EXPECT_FALSE(rows.Destination(id).has_value());
  snapshot.showSyncStatus = false;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.top()[0].label == "This device");
  snapshot.active = false;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.top().empty());
}

// D3 keeps the island's own badges in BR1 order. A named endpoint is
// already complete without a listener description.
UR_TEST(TrayNetworkMenu_NamedAndBlockedListenersKeepTheirPolicyBadges) {
  auto snapshot = Devices();
  snapshot.listenersState = nm::kListenersShown;
  snapshot.listenerGroups = {
      {"Local", true, "", false, {{"192.0.2.1:80", "web", "reachable", "", "192.0.2.1:80", "socket"}}},
      {"Mine", false, "", false, {{"db.example:443", "description", nm::kBadgeBlocked, "db-rule", "db.example:443", "tls"},
                                  {"build", "description", nm::kBadgeSharedPort, "", "build", "sock"}}},
      {"Member", false, nm::kBadgeOffline, false, {{"192.0.2.3:25", "", nm::kBadgeNotFromHere, "", "192.0.2.3:25"},
                                                  {"192.0.2.3:80", "", nm::kBadgeNoAddress, "", "192.0.2.3:80"}}},
      {"Tagged", false, nm::kBadgeWaiting, false, {}}};
  Rows rows;
  rows.Set(MenuOf(snapshot));
  std::vector<std::string> labels;
  for (const auto& row : rows.listeners()) labels.push_back(row.label);
  UR_EXPECT_TRUE(labels == std::vector<std::string>({"This device", "192.0.2.1:80 (web)", "", "Mine",
      "db.example:443 · Blocked · db-rule", "build · Shared port", "", "Member · Offline",
      "192.0.2.3:25 · Not from here", "192.0.2.3:80 · No address", "", "Tagged · Waiting"}));
  const int tls = rows.listeners()[4].id;
  UR_EXPECT_FALSE(rows.CopyText(tls).has_value());
  rows.NoteDisplayed(tls);
  UR_EXPECT_TRUE(rows.CopyText(tls) == "db.example:443");
  UR_EXPECT_FALSE(rows.Destination(tls).has_value());
  snapshot.listenersState = nm::kListenersFailed;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_FALSE(rows.CopyText(tls).has_value());
  UR_EXPECT_EQ(1u, rows.listeners().size());
  const int review = rows.listeners()[0].id;
  rows.NoteDisplayed(review);
  const auto link = rows.Destination(review);
  UR_EXPECT_TRUE(link && link->screen == nm::Screen::Bridge);
}

UR_TEST(TrayNetworkMenu_ProgramStatesIndependentOfListeners) {
  auto snapshot = Devices();
  Rows rows;
  for (const auto state : {nm::kProgramsUnavailable, nm::kProgramsSignedOut}) {
    snapshot.programsState = state;
    rows.Set(MenuOf(snapshot));
    UR_EXPECT_FALSE(rows.showsPrograms());
  }
  const auto check = [&](const char* state, const char* label) {
    snapshot.programsState = state;
    rows.Set(MenuOf(snapshot));
    UR_EXPECT_TRUE(rows.showsPrograms() && !rows.showsListeners());
    UR_EXPECT_TRUE(rows.programsTitle() == "Programs");
    UR_EXPECT_EQ(1u, rows.programs().size());
    const auto& row = rows.programs().front();
    rows.NoteDisplayed(row.id);
    UR_EXPECT_TRUE(row.label == label && !rows.CopyText(row.id) && !rows.Destination(row.id));
  };
  check(nm::kProgramsLoading, "Loading...");
  check(nm::kProgramsEmpty, "No programs running");
  check(nm::kProgramsFailed, "Couldn't load your programs.");
}

// A capped sdk readout. No name sorting here: a need first, then working,
// waiting and idle. The overflow target and a program target are separate.
UR_TEST(TrayNetworkMenu_ProgramsKeepTheirOrderAndExactAppDestination) {
  auto snapshot = Devices();
  snapshot.programsState = nm::kProgramsShown;
  for (int n = 0; n < 20; ++n) {
    nm::Program program;
    program.id = "program-" + std::to_string(n);
    program.name = n == 0 ? "Z" : "A" + std::to_string(n);
    program.needsYouCount = n == 0 ? 1 : 0;
    program.busy = n == 1 ? "working" : n == 2 ? "waiting" : "idle";
    snapshot.programs.push_back(program);
  }
  snapshot.programOverflowCount = 7;
  Rows rows;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_EQ(22u, rows.programs().size());
  UR_EXPECT_TRUE(rows.programs()[0].label == "○ Z — Needs you");
  UR_EXPECT_TRUE(rows.programs()[1].label == "● A1 — working");
  UR_EXPECT_TRUE(rows.programs()[2].label == "◐ A2 — waiting");
  UR_EXPECT_TRUE(rows.programs()[3].label == "○ A3 — idle");
  UR_EXPECT_TRUE(rows.programs().back().label == "7 more");
  const int program = rows.programs()[0].id;
  const int more = rows.programs().back().id;
  UR_EXPECT_FALSE(rows.Destination(program).has_value());
  rows.NoteDisplayed(program);
  rows.NoteDisplayed(more);
  const auto target = rows.Destination(program);
  const auto list = rows.Destination(more);
  UR_EXPECT_TRUE(target && target->screen == nm::Screen::Program && target->programId == "program-0");
  UR_EXPECT_TRUE(list && list->screen == nm::Screen::Programs);
  UR_EXPECT_FALSE(rows.CopyText(more).has_value());
  snapshot.programs[0].id = "other";
  const auto changes = rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(changes.programs && !changes.root && !changes.devices && !changes.listeners);
  UR_EXPECT_FALSE(rows.Destination(program).has_value());
  rows.Clear();
  UR_EXPECT_FALSE(rows.Destination(more).has_value());
}

// THR-8. Even a matching count needs a fresh displayed id after the
// underlying review changes. A click opens a page and copies nothing.
UR_TEST(TrayNetworkMenu_LeftOpenIsAReadOnlyVersionedDestination) {
  auto snapshot = Devices();
  Rows rows;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.leftOpen().empty());
  snapshot.threadsState = "loading";
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.leftOpen().size() == 1 && !rows.leftOpen()[0].OpensApp());
  snapshot.threadsState = "ready";
  snapshot.threadVersion = 1;
  snapshot.threadQuestions = 2;
  snapshot.threadWork = 3;
  snapshot.threadAmber = true;
  const auto first = rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(first.root && !first.devices && !first.programs && !first.listeners);
  UR_EXPECT_TRUE(rows.leftOpen().size() == 1);
  const auto item = rows.leftOpen()[0];
  UR_EXPECT_TRUE(item.label == "🟠 2 questions · 3 unmerged");
  UR_EXPECT_FALSE(rows.Destination(item.id).has_value());
  rows.NoteDisplayed(item.id);
  const auto shown = rows.Destination(item.id);
  UR_EXPECT_TRUE(shown && shown->screen == nm::Screen::Threads &&
                 shown->threadVersion == 1 && shown->title == "Left open" &&
                 shown->lines.empty() && shown->programId.empty());
  UR_EXPECT_FALSE(rows.CopyText(item.id).has_value());
  ++snapshot.threadVersion;
  UR_EXPECT_TRUE(rows.Set(MenuOf(snapshot)).root);
  UR_EXPECT_FALSE(rows.Destination(item.id).has_value());
  snapshot.threadAmber = false;
  ++snapshot.threadVersion;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.leftOpen()[0].label == "2 questions · 3 unmerged");
  snapshot.threadQuestions = snapshot.threadWork = 0;
  snapshot.threadProblems = 1;
  ++snapshot.threadVersion;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.leftOpen()[0].label == "1 problem");
  snapshot.threadProblems = 0;
  ++snapshot.threadVersion;
  rows.Set(MenuOf(snapshot));
  // three zeros don't say that nothing is left: only the sdk does
  UR_EXPECT_TRUE(rows.leftOpen()[0].label == "Left open");
  const auto says = [&](const char* kept, bool nothing) {
    snapshot.threadKept = kept;
    snapshot.threadNothingLeft = nothing;
    ++snapshot.threadVersion;
    rows.Set(MenuOf(snapshot));
    return rows.leftOpen()[0].label;
  };
  UR_EXPECT_TRUE(says("kept", false) == "Unsaved work");
  UR_EXPECT_TRUE(says("unread", false) == "Couldn’t check for unsaved work");
  UR_EXPECT_TRUE(says("one of a later sdk", false) == "Left open");
  UR_EXPECT_TRUE(says("none", false) == "Left open");
  UR_EXPECT_TRUE(says("none", true) == "Nothing left behind");
  const auto quiet = rows.leftOpen()[0].id;
  rows.NoteDisplayed(quiet);
  UR_EXPECT_TRUE(rows.Destination(quiet).has_value());
  snapshot.threadsState = "unavailable";
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_FALSE(rows.Destination(quiet).has_value());
  UR_EXPECT_TRUE(rows.leftOpen()[0].label == "Left open · Unavailable");
  UR_EXPECT_FALSE(rows.leftOpen()[0].OpensApp());
  snapshot.active = false;
  rows.Set(MenuOf(snapshot));
  UR_EXPECT_TRUE(rows.leftOpen().empty());
}
