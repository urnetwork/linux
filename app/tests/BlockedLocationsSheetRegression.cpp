// The Blocked locations sheet on real GTK 4 widgets. BlockedLocationsSheetRegression.py
// extracts the actual sheet, both of its doors (the Settings row and the Network
// page's detail row) and the window's guard and auth handler from the sources into
// this file. The sheet draws the SDK's BlockedLocationsViewController (main
// 2026-12-08); its C entry points are scripted here under the SDK's own C++ wrapper,
// and its change notifications come from another thread, as the SDK sends them. No
// service is contacted.
// SPDX-License-Identifier: MPL-2.0
#include <gtk/gtk.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw {

// One BlockedLocationsViewController as the SDK keeps it: what the sheet asked of
// it, the snapshot it answers with, and its listeners.
struct FakeController {
  struct Listener {
    uint64_t sub = 0;
    urnet_blocked_locations_cb cb = nullptr;
    void* user = nullptr;
    bool closed = false;
  };
  uint64_t handle = 0;
  bool started = false;
  bool closed = false;
  std::vector<std::string> queries;
  std::vector<urnet::ConnectLocation> blocks;
  std::vector<urnet::BlockedLocation> unblocks;
  int clearErrors = 0;
  int reads = 0;
  urnet::BlockedLocationsSnapshot snapshot;
  std::vector<Listener> listeners;
};

// Every controller opened, in order; the C entry points find theirs by handle.
struct FakeSdk {
  std::vector<std::unique_ptr<FakeController>> controllers;
  uint64_t next = 1000;

  FakeController* Find(uint64_t handle) {
    for (auto& controller : controllers) {
      if (controller->handle == handle) return controller.get();
    }
    return nullptr;
  }
};

FakeSdk& Sdk() {
  static FakeSdk sdk;
  return sdk;
}

// What a new controller says before it has read anything.
urnet::BlockedLocationsSnapshot LoadingSnapshot() {
  urnet::BlockedLocationsSnapshot snapshot;
  snapshot.BlockedState = urnet::BlockedLocationsStateLoading;
  snapshot.CandidatesNotice = urnet::LocationsFeedNoticeLoading;
  return snapshot;
}

// The SDK's Api as far as the sheet reaches it.
class FakeApi {
 public:
  urnet::BlockedLocationsViewController openBlockedLocationsViewController() const {
    auto controller = std::make_unique<FakeController>();
    controller->handle = ++Sdk().next;
    controller->snapshot = LoadingSnapshot();
    const uint64_t handle = controller->handle;
    Sdk().controllers.push_back(std::move(controller));
    return urnet::BlockedLocationsViewController(handle);
  }
};

}  // namespace urnw

// The C entry points the SDK's C++ wrapper calls, scripted.
extern "C" {

bool urnet_release(uint64_t) { return true; }

void urnet_free_string(char* s) { std::free(s); }

void urnet_sub_close(uint64_t sub) {
  for (auto& controller : urnw::Sdk().controllers) {
    for (auto& listener : controller->listeners) {
      if (listener.sub == sub) listener.closed = true;
    }
  }
}

// Nothing here calls a listener that is closed, or closes one while it runs, so what
// it captured may go at once.
void urnet_sub_close_then(uint64_t sub, void (*done)(void* user_data), void* user_data) {
  urnet_sub_close(sub);
  done(user_data);
}

uint64_t urnet_blocked_locations_view_controller_add_blocked_locations_listener(
    uint64_t self, urnet_blocked_locations_cb cb, void* user) {
  urnw::FakeController* controller = urnw::Sdk().Find(self);
  if (controller == nullptr) return 0;
  const uint64_t sub = ++urnw::Sdk().next;
  controller->listeners.push_back({sub, cb, user, false});
  return sub;
}

void urnet_blocked_locations_view_controller_block(uint64_t self, const char* location_json) {
  if (urnw::FakeController* controller = urnw::Sdk().Find(self); controller && location_json) {
    controller->blocks.push_back(nlohmann::json::parse(location_json).get<urnet::ConnectLocation>());
  }
}

void urnet_blocked_locations_view_controller_unblock(uint64_t self, const char* location_json) {
  if (urnw::FakeController* controller = urnw::Sdk().Find(self); controller && location_json) {
    controller->unblocks.push_back(nlohmann::json::parse(location_json).get<urnet::BlockedLocation>());
  }
}

void urnet_blocked_locations_view_controller_clear_error(uint64_t self) {
  if (urnw::FakeController* controller = urnw::Sdk().Find(self)) {
    ++controller->clearErrors;
    controller->snapshot.Error.clear();
  }
}

void urnet_blocked_locations_view_controller_close(uint64_t self) {
  if (urnw::FakeController* controller = urnw::Sdk().Find(self)) controller->closed = true;
}

char* urnet_blocked_locations_view_controller_get_snapshot(uint64_t self) {
  urnw::FakeController* controller = urnw::Sdk().Find(self);
  if (controller == nullptr) return nullptr;
  ++controller->reads;
  return strdup(nlohmann::json(controller->snapshot).dump().c_str());
}

void urnet_blocked_locations_view_controller_set_candidate_query(uint64_t self, const char* query) {
  if (urnw::FakeController* controller = urnw::Sdk().Find(self)) {
    controller->queries.push_back(query ? query : "");
  }
}

void urnet_blocked_locations_view_controller_start(uint64_t self) {
  if (urnw::FakeController* controller = urnw::Sdk().Find(self)) controller->started = true;
}

}  // extern "C"

namespace urnw {

// SdkHost's sign-in surface. A sign-in, a sign-out and a server switch each advance
// the epoch first and tell the window after (SdkHost::Logout,
// FinishNetworkClientRegistration and ApplyNetworkServer).
class SdkHost {
 public:
  FakeApi& api() { return api_; }
  bool IsLoggedIn() { return loggedIn_; }
  bool AuthEpochCurrent(uint64_t epoch) const { return signInEpoch_.load() == epoch; }
  void SetAuthStateHandler(std::function<void(bool, uint64_t)> handler) {
    onAuth_ = std::move(handler);
  }
  void ChangeAuth(bool loggedIn) {
    loggedIn_ = loggedIn;
    const uint64_t epoch = signInEpoch_.fetch_add(1) + 1;
    if (onAuth_) onAuth_(loggedIn, epoch);
  }

 private:
  FakeApi api_;
  bool loggedIn_ = true;
  std::atomic<uint64_t> signInEpoch_{0};
  std::function<void(bool, uint64_t)> onAuth_;
};

// From SettingsPage.hpp:
// @FIELD_STATE@

namespace {
// From SettingsPage.cpp:
// @SHEET_HELPERS@
}  // namespace

// From SettingsPage.cpp:
// @SHEET@

// SettingsPage with only the members the sheet's code names.
class SettingsPage : public Gtk::Box {
 public:
  explicit SettingsPage(SdkHost& host)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), host_(host) {
    BuildBlockedLocationsRow(*this);
  }
  ~SettingsPage() override;

  void ShowBlockedLocationsSheet();
  void OpenBlockedLocationsSheet();
  void SetBlockedLocationsAuthEpoch(uint64_t epoch);
  Gtk::Window* BlockedLocationsSheet() const { return blockedSheet_.get(); }

  std::function<bool()> sheet_open;
  // none here: this window has the account's sign-in
  std::function<void(std::function<void()> then)> with_account_sign_in;
  std::function<void(bool open)> on_sheet_open_changed;

 private:
  void BuildBlockedLocationsRow(Gtk::Box& host);
  Gtk::Window* RootWindow();

  SdkHost& host_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  std::shared_ptr<uint64_t> productUpdatesEpoch_ = std::make_shared<uint64_t>(0);
  sigc::connection holdEnd_;
  std::unique_ptr<SettingsBlockedLocationsSheet> blockedSheet_;
  sigc::connection blockedSheetVisibility_;
  uint64_t blockedLocationsAuthEpoch_ = 0;
};

void SettingsPage::BuildBlockedLocationsRow(Gtk::Box& host) {
// From SettingsPage.cpp:
// @SETTINGS_ROW@
}

// From SettingsPage.cpp:
// @SETTINGS_METHODS@

// NetworkPage with only its detail pane's Blocked locations door.
class NetworkPage : public Gtk::Box {
 public:
  NetworkPage() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
    detailHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    append(*detailHost_);
    RenderBlockedLocationsDoor();
  }

  std::function<void()> on_open_blocked_locations;
  std::function<void()> on_open_manage_devices;

 private:
  void RenderBlockedLocationsDoor() {
// From NetworkPage.cpp:
// @NETWORK_DOOR@
  }

  Gtk::Box* detailHost_ = nullptr;
};

// MainWindow with only the sheet guard, the two pages and the auth handler.
class MainWindow : public Gtk::Window {
 public:
  explicit MainWindow(SdkHost& host) : host_(host) {
    set_default_size(960, 640);
    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
    set_child(*content);
    shell_->content = content;
    networkPage_ = Gtk::make_managed<NetworkPage>();
    content->append(*networkPage_);
    settingsPage_ = Gtk::make_managed<SettingsPage>(host_);
    WireBlockedLocations();
    InstallAuthHandler();
  }

  NetworkPage* networkPage_ = nullptr;
  SettingsPage* settingsPage_ = nullptr;
  bool sheetOpen_ = false;
  std::vector<bool> shown;

 private:
  struct Shell {
    Gtk::Box* content = nullptr;
    void SetPage(const std::string&, Gtk::Widget& page) { content->append(page); }
  };

  // The sidecar's host, which the auth handler tells whose session it is
  struct Sidecar {
    void SetSignIn(std::optional<uint64_t>) {}
  };
  // ...and the compute bar's feed, which follows it
  struct ComputeFeed {
    void Follow() {}
  };

  void TellSidecarSignIn(std::optional<uint64_t> signIn);
  void ApplyAuthState(bool loggedIn) { shown.push_back(loggedIn); }
  // the Network page's other sheet, wired beside this one's door
  void ShowManageDevicesSheet(bool, const Glib::ustring&) {}

  void WireBlockedLocations() {
// From MainWindow.cpp:
// @WINDOW_WIRING@
  }

  void InstallAuthHandler() {
// From MainWindow.cpp:
// @WINDOW_AUTH@
  }

  SdkHost& host_;
  Shell shellState_;
  Shell* shell_ = &shellState_;

  std::unique_ptr<Sidecar> sidecar_ = std::make_unique<Sidecar>();
  std::unique_ptr<ComputeFeed> computeFeed_ = std::make_unique<ComputeFeed>();
};

// From MainWindow.cpp:
// @WINDOW_TELL@

// ---- the cases' hands -------------------------------------------------------

int checks = 0;
int failures = 0;

void Check(bool ok, const std::string& what) {
  ++checks;
  if (ok) return;
  ++failures;
  std::fprintf(stderr, "FAIL: %s\n", what.c_str());
}

// Run what waits on the GTK loop: the replies PostToMain carried and GTK's own work.
// Bounded by a count, never by time.
void Settle() {
  for (int i = 0; i < 100000 && g_main_context_iteration(nullptr, FALSE); ++i) {
  }
}

// The controller's snapshot changes and the SDK says so from another thread; then the
// GTK loop runs.
void Notify(FakeController& controller) {
  std::thread worker([&] {
    for (const auto& listener : controller.listeners) {
      if (!listener.closed && listener.cb) listener.cb(listener.user);
    }
  });
  worker.join();
}

void Push(FakeController& controller, const urnet::BlockedLocationsSnapshot& snapshot) {
  controller.snapshot = snapshot;
  Notify(controller);
  Settle();
}

template <typename T>
void Collect(Gtk::Widget& root, std::vector<T*>& out) {
  for (Gtk::Widget* child = root.get_first_child(); child != nullptr;
       child = child->get_next_sibling()) {
    if (auto* typed = dynamic_cast<T*>(child)) out.push_back(typed);
    Collect(*child, out);
  }
}

// Shown: it and every parent up to root are visible.
bool ShownWithin(Gtk::Widget& widget, Gtk::Widget& root) {
  for (Gtk::Widget* at = &widget; at != nullptr; at = at->get_parent()) {
    if (!at->get_visible()) return false;
    if (at == &root) return true;
  }
  return false;
}

std::string ButtonText(Gtk::Button& button) {
  if (!button.get_label().empty()) return button.get_label().raw();
  std::vector<Gtk::Label*> labels;
  Collect(button, labels);
  return labels.empty() ? std::string() : labels.front()->get_text().raw();
}

// A pointer click ends in the button's clicked signal. A hidden or insensitive
// button takes none. Press leaves the GTK loop as it is; Click runs it after.
bool Press(Gtk::Button* button) {
  if (button == nullptr || !button->is_visible() || !button->is_sensitive()) return false;
  g_signal_emit_by_name(button->gobj(), "clicked");
  return true;
}

bool Click(Gtk::Button* button) {
  const bool taken = Press(button);
  Settle();
  return taken;
}

// Escape as the window's key controllers hear it.
void PressEscape(Gtk::Window& window) {
  GListModel* controllers = gtk_widget_observe_controllers(GTK_WIDGET(window.gobj()));
  const guint count = g_list_model_get_n_items(controllers);
  gboolean handled = FALSE;
  for (guint i = 0; i < count && !handled; ++i) {
    GObject* controller = static_cast<GObject*>(g_list_model_get_item(controllers, i));
    if (GTK_IS_EVENT_CONTROLLER_KEY(controller)) {
      g_signal_emit_by_name(controller, "key-pressed", static_cast<guint>(GDK_KEY_Escape), 0u,
                            static_cast<GdkModifierType>(0), &handled);
    }
    g_object_unref(controller);
  }
  g_object_unref(controllers);
  Settle();
}

// The focus the Tab key walks through, once around.
std::vector<Gtk::Widget*> TabCycle(Gtk::Window& window) {
  std::vector<Gtk::Widget*> cycle;
  for (int step = 0; step < 64; ++step) {
    if (!window.child_focus(Gtk::DirectionType::TAB_FORWARD)) {
      window.unset_focus();
      window.child_focus(Gtk::DirectionType::TAB_FORWARD);
    }
    Gtk::Widget* focus = window.get_focus();
    if (focus == nullptr) break;
    if (!cycle.empty() && focus == cycle.front()) break;
    cycle.push_back(focus);
  }
  return cycle;
}

// The sheet's column, found from its one search entry.
struct SheetParts {
  Gtk::Box* blockedPanel = nullptr;
  Gtk::Label* blockedLine = nullptr;
  Gtk::SearchEntry* search = nullptr;
  Gtk::Box* countryPanel = nullptr;
  Gtk::Label* error = nullptr;
};

SheetParts Parts(Gtk::Window& sheet) {
  SheetParts parts;
  std::vector<Gtk::SearchEntry*> searches;
  Collect(sheet, searches);
  Check(searches.size() == 1, "the sheet has one search");
  if (searches.size() != 1) return parts;
  parts.search = searches.front();
  // Search results arrive when the entry says so; without a delay they arrive on the
  // loop's next turn, which Settle runs.
  gtk_search_entry_set_search_delay(parts.search->gobj(), 0);
  Gtk::Widget* column = parts.search->get_parent();
  for (Gtk::Widget* child = column->get_first_child(); child != nullptr;
       child = child->get_next_sibling()) {
    if (parts.blockedPanel == nullptr) {
      if (auto* box = dynamic_cast<Gtk::Box*>(child)) {
        parts.blockedPanel = box;
        parts.blockedLine = dynamic_cast<Gtk::Label*>(child->get_next_sibling());
        continue;
      }
    }
    if (auto* scroll = dynamic_cast<Gtk::ScrolledWindow*>(child)) {
      Gtk::Widget* inner = scroll->get_child();
      if (auto* viewport = dynamic_cast<Gtk::Viewport*>(inner)) inner = viewport->get_child();
      parts.countryPanel = dynamic_cast<Gtk::Box*>(inner);
    }
  }
  parts.error = dynamic_cast<Gtk::Label*>(column->get_last_child());
  Check(parts.blockedPanel != nullptr && parts.blockedLine != nullptr &&
            parts.countryPanel != nullptr && parts.error != nullptr,
        "the sheet's column holds its blocked list, its search, its picker and its error line");
  return parts;
}

std::vector<std::string> BlockedNames(const SheetParts& parts) {
  std::vector<std::string> names;
  for (Gtk::Widget* row = parts.blockedPanel->get_first_child(); row != nullptr;
       row = row->get_next_sibling()) {
    if (auto* name = dynamic_cast<Gtk::Label*>(row->get_first_child())) {
      if (ShownWithin(*name, *parts.blockedPanel)) names.push_back(name->get_text().raw());
    }
  }
  return names;
}

Gtk::Button* RemoveButtonFor(const SheetParts& parts, const std::string& name) {
  for (Gtk::Widget* row = parts.blockedPanel->get_first_child(); row != nullptr;
       row = row->get_next_sibling()) {
    auto* label = dynamic_cast<Gtk::Label*>(row->get_first_child());
    if (label == nullptr || label->get_text().raw() != name) continue;
    return dynamic_cast<Gtk::Button*>(label->get_next_sibling());
  }
  return nullptr;
}

// The blocked list's own line (loading, empty, failed or signed out), or empty.
std::string BlockedLine(const SheetParts& parts) {
  return parts.blockedLine->get_visible() ? parts.blockedLine->get_text().raw() : std::string();
}

std::vector<std::string> PickerNames(const SheetParts& parts) {
  std::vector<std::string> names;
  for (Gtk::Widget* child = parts.countryPanel->get_first_child(); child != nullptr;
       child = child->get_next_sibling()) {
    if (auto* button = dynamic_cast<Gtk::Button*>(child)) names.push_back(ButtonText(*button));
  }
  return names;
}

Gtk::Button* PickerButton(const SheetParts& parts, const std::string& name) {
  for (Gtk::Widget* child = parts.countryPanel->get_first_child(); child != nullptr;
       child = child->get_next_sibling()) {
    auto* button = dynamic_cast<Gtk::Button*>(child);
    if (button != nullptr && ButtonText(*button) == name) return button;
  }
  return nullptr;
}

// The picker's line when it shows no country, or empty.
std::string PickerLine(const SheetParts& parts) {
  for (Gtk::Widget* child = parts.countryPanel->get_first_child(); child != nullptr;
       child = child->get_next_sibling()) {
    if (auto* line = dynamic_cast<Gtk::Label*>(child)) return line->get_text().raw();
  }
  return std::string();
}

std::string ErrorLine(const SheetParts& parts) {
  return parts.error->get_visible() ? parts.error->get_text().raw() : std::string();
}

void Type(const SheetParts& parts, const std::string& text) {
  parts.search->set_text(text);
  Settle();
}

urnet::BlockedLocation Blocked(const std::string& id, const std::string& name) {
  urnet::BlockedLocation location;
  if (!id.empty()) location.location_id = id;
  location.location_name = name;
  location.location_type = urnet::LocationTypeCountry;
  return location;
}

urnet::ConnectLocation Country(const std::string& id, const std::string& name) {
  urnet::ConnectLocation location;
  location.name = name;
  location.location_type = urnet::LocationTypeCountry;
  location.country_location_id = id;
  return location;
}

// A snapshot with the blocked list loaded and the candidates as given.
urnet::BlockedLocationsSnapshot Lists(const std::vector<urnet::BlockedLocation>& blocked,
                                      const std::vector<urnet::ConnectLocation>& candidates,
                                      const std::string& notice = "") {
  urnet::BlockedLocationsSnapshot snapshot;
  snapshot.BlockedState = urnet::BlockedLocationsStateLoaded;
  snapshot.BlockedLocations = urnet::BlockedLocationsList(blocked.begin(), blocked.end());
  snapshot.Candidates = urnet::ConnectLocationList(candidates.begin(), candidates.end());
  snapshot.CandidatesNotice = notice;
  return snapshot;
}

using Names = std::vector<std::string>;

// A signed-in window with both pages, shown.
struct Scene {
  Scene() : window(std::make_unique<MainWindow>(host)) {
    window->present();
    Settle();
  }
  ~Scene() {
    window.reset();
    Settle();
  }

  // the controllers opened since the scene began
  size_t Opened() const { return Sdk().controllers.size() - before; }
  FakeController& Controller(size_t index) { return *Sdk().controllers[before + index]; }
  Gtk::Button* SettingsDoor() { return FirstButton(*window->settingsPage_); }
  Gtk::Button* NetworkDoor() { return FirstButton(*window->networkPage_); }
  Gtk::Window* Sheet() { return window->settingsPage_->BlockedLocationsSheet(); }
  bool SheetShown() { return Sheet() != nullptr && Sheet()->get_visible(); }

  static Gtk::Button* FirstButton(Gtk::Widget& root) {
    std::vector<Gtk::Button*> buttons;
    Collect(root, buttons);
    return buttons.empty() ? nullptr : buttons.front();
  }

  const size_t before = Sdk().controllers.size();
  SdkHost host;
  std::unique_ptr<MainWindow> window;
};

// ---- the cases -------------------------------------------------------------

// Both doors lead to one sheet, which opens one controller of the session's Api,
// listens to it and starts it. A door opens it only while no sheet is open.
void BothDoorsOpenOneGuardedSheet() {
  Scene scene;
  Check(scene.Sheet() == nullptr && scene.Opened() == 0,
        "no sheet and no controller exist before a door is used");
  Check(Click(scene.SettingsDoor()), "the Settings row takes a click");
  Gtk::Window* sheet = scene.Sheet();
  Check(scene.SheetShown(), "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  Check(sheet->get_modal() && sheet->get_transient_for() == scene.window.get(),
        "the sheet is modal over the window");
  Check(sheet->get_title() == "Blocked Locations", "the sheet is titled Blocked Locations");
  Check(scene.window->sheetOpen_, "the window's guard knows the sheet is open");
  Check(scene.Opened() == 1 && scene.Controller(0).started &&
            scene.Controller(0).listeners.size() == 1 &&
            scene.Controller(0).queries == std::vector<std::string>{""},
        "opening opens one controller, listens to it, hands it the search and starts it");
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  Check(BlockedLine(parts) == "Loading..." && PickerLine(parts) == "Loading...",
        "both lists say they are loading");

  Click(scene.SettingsDoor());
  Click(scene.NetworkDoor());
  Check(scene.Sheet() == sheet && scene.Opened() == 1,
        "neither door opens the sheet again while it is open");

  PressEscape(*sheet);
  Check(!sheet->get_visible() && !scene.window->sheetOpen_,
        "Escape closes the sheet and frees the window's guard");

  Check(Click(scene.NetworkDoor()), "the Network row takes a click");
  Check(scene.Sheet() == sheet && sheet->get_visible(), "the Network row opens the same sheet");
  Check(scene.window->sheetOpen_, "the guard knows the Network row opened it");
  Check(scene.Opened() == 2 && scene.Controller(0).closed && scene.Controller(0).listeners[0].closed &&
            scene.Controller(1).started,
        "reopening closes the last controller and its listener, and starts a new one");
  sheet->close();
  Settle();
  Check(!sheet->get_visible() && !scene.window->sheetOpen_,
        "closing the sheet hides it for the next door and frees the guard");

  // Another of the window's sheets is open.
  scene.window->sheetOpen_ = true;
  Click(scene.SettingsDoor());
  Click(scene.NetworkDoor());
  Check(!sheet->get_visible() && scene.Opened() == 2,
        "neither door opens the sheet over another sheet");
  scene.window->sheetOpen_ = false;
}

// Each list says what the controller says it holds, on its own: loading, rows,
// empty, no match or failed.
void EachListShowsItsOwnState() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeController& controller = scene.Controller(0);

  auto blockedOnly = Lists({Blocked("ca", "Canada"), Blocked("al", "Albania"), Blocked("", "Atlantis")}, {},
                           urnet::LocationsFeedNoticeLoading);
  blockedOnly.Candidates.reset();
  Push(controller, blockedOnly);
  Check(BlockedNames(parts) == Names{"Canada", "Albania", "Atlantis"},
        "the blocked rows show in the sdk's order");
  Check(BlockedLine(parts).empty(), "the blocked list's state line hides under rows");
  Gtk::Button* atlantis = RemoveButtonFor(parts, "Atlantis");
  Check(atlantis != nullptr && !atlantis->is_sensitive() && !Click(atlantis),
        "a row the server gave no id for cannot be removed");
  Gtk::Button* canada = RemoveButtonFor(parts, "Canada");
  Check(canada != nullptr && canada->is_sensitive() && ButtonText(*canada) == "Remove",
        "a row with an id has a Remove button");
  Check(PickerLine(parts) == "Loading...",
        "the picker keeps loading while the blocked list has answered");

  Push(controller, Lists({Blocked("ca", "Canada")},
                         {Country("fr", "France"), Country("de", "Germany"), Country("it", "Italy")}));
  Check(PickerNames(parts) == Names{"France", "Germany", "Italy"},
        "the picker lists the sdk's candidates, in its order");
  Check(PickerLine(parts).empty(), "the picker's line hides under countries");

  Push(controller, Lists({}, {}, urnet::LocationsFeedNoticeNoResults));
  Check(BlockedNames(parts).empty() && BlockedLine(parts) == "No blocked locations",
        "an empty blocked list says nothing is blocked");
  Check(PickerNames(parts).empty() && PickerLine(parts) == "No locations found",
        "no candidate for the search says so");

  auto failedBlocked = Lists({}, {Country("fr", "France")});
  failedBlocked.BlockedState = urnet::BlockedLocationsStateFailed;
  failedBlocked.BlockedLocations.reset();
  Push(controller, failedBlocked);
  Check(BlockedLine(parts) == "Something went wrong.",
        "a failed blocked list says so, not that nothing is blocked");
  Check(PickerNames(parts) == Names{"France"}, "the picker answers on its own");

  auto failedPicker = Lists({Blocked("al", "Albania")}, {}, urnet::LocationsFeedNoticeFailed);
  failedPicker.Candidates.reset();
  Push(controller, failedPicker);
  Check(BlockedNames(parts) == Names{"Albania"} && PickerLine(parts) == "Something went wrong.",
        "a failed picker says so while the blocked list shows its rows");

  auto processing = Lists({Blocked("al", "Albania")}, {Country("fr", "France")});
  processing.Processing = true;
  Push(controller, processing);
  Check(!Click(RemoveButtonFor(parts, "Albania")) && !Click(PickerButton(parts, "France")) &&
            controller.blocks.empty() && controller.unblocks.empty(),
        "while the sdk writes, no row takes a click");
}

// The search is the sdk's: the sheet hands it every change as typed, and shows the
// candidates the sdk answers with.
void SearchGoesToTheSdk() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeController& controller = scene.Controller(0);
  Push(controller, Lists({Blocked("de", "Germany")},
                         {Country("fr", "France"), Country("fi", "Finland"), Country("es", "Spain")}));
  Type(parts, "f");
  Check(!controller.queries.empty() && controller.queries.back() == "f",
        "a letter goes to the sdk's search");
  Push(controller, Lists({Blocked("de", "Germany")}, {Country("fr", "France"), Country("fi", "Finland")}));
  Check(PickerNames(parts) == Names{"France", "Finland"}, "the picker shows the sdk's answer");
  Type(parts, "  SPA ");
  Check(controller.queries.back() == "  SPA ", "the search goes to the sdk as typed");
  Check(scene.Opened() == 1, "searching opens no other controller");

  PressEscape(*sheet);
  Click(scene.NetworkDoor());
  Check(scene.Opened() == 2 && scene.Controller(1).queries == std::vector<std::string>{"  SPA "},
        "a reopened sheet's controller starts with the search the sheet shows");
}

// A block or an unblock goes to the controller with the row's location; its refusal
// shows once and the next write clears it.
void WritesGoThroughTheController() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeController& controller = scene.Controller(0);
  Push(controller, Lists({Blocked("al", "Albania")}, {Country("fr", "France"), Country("de", "Germany")}));

  Check(Click(PickerButton(parts, "France")), "France takes a click");
  Check(controller.blocks.size() == 1 && controller.blocks[0].name == std::optional<std::string>("France") &&
            controller.blocks[0].country_location_id == std::optional<std::string>("fr"),
        "a country's click blocks that country");
  Push(controller, Lists({Blocked("al", "Albania"), Blocked("fr", "France")}, {Country("de", "Germany")}));
  Check(BlockedNames(parts) == Names{"Albania", "France"} && PickerNames(parts) == Names{"Germany"},
        "the sdk's lists show after the write");

  Check(Click(RemoveButtonFor(parts, "Albania")), "Albania's Remove takes a click");
  Check(controller.unblocks.size() == 1 &&
            controller.unblocks[0].location_id == std::optional<std::string>("al"),
        "Remove unblocks that row's location");
  Check(ErrorLine(parts).empty(), "no error shows after writes that succeeded");

  Check(Click(PickerButton(parts, "Germany")), "Germany takes a click");
  auto refused = Lists({Blocked("fr", "France")}, {Country("de", "Germany")});
  refused.Error = urnet::BlockedLocationsErrorBlockFailed;
  Push(controller, refused);
  Check(ErrorLine(parts) == "Blocked location could not be added. Please try again later.",
        "a refused block says so");
  Check(controller.clearErrors == 1, "the sheet takes the error once");

  Check(Click(RemoveButtonFor(parts, "France")), "France's Remove takes a click");
  Check(ErrorLine(parts).empty(), "a new write clears the last write's error");
  auto failed = Lists({Blocked("fr", "France")}, {Country("de", "Germany")});
  failed.Error = urnet::BlockedLocationsErrorUnblockFailed;
  Push(controller, failed);
  Check(ErrorLine(parts) == "Blocked location could not be removed. Please try again later.",
        "a failed unblock says so");
  Check(controller.clearErrors == 2, "the sheet takes that error once too");
}

// A notification already on its way from a closed presentation's controller reads
// nothing, before or after the sheet opens again.
void NotificationsFromAClosedPresentationReadNothing() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeController& first = scene.Controller(0);
  Push(first, Lists({Blocked("al", "Albania")}, {Country("fr", "France")}));

  PressEscape(*sheet);
  const int firstReads = first.reads;
  Notify(first);
  Settle();
  Check(first.reads == firstReads, "a notification after the sheet closed reads nothing");

  // one more on its way when the sheet opens again
  Notify(first);
  Check(Press(scene.NetworkDoor()) && sheet->get_visible() && scene.Opened() == 2,
        "the Network row opens the sheet again");
  FakeController& second = scene.Controller(1);
  const int secondReads = second.reads;
  Settle();
  Check(second.reads == secondReads,
        "a notification from the closed presentation reads nothing from the new controller");
  Push(second, Lists({Blocked("ca", "Canada")}, {Country("de", "Germany")}));
  Check(BlockedNames(parts) == Names{"Canada"} && PickerNames(parts) == Names{"Germany"},
        "the reopened sheet shows its own controller's lists");
}

// A sign-out or sign-in closes the sheet and its controller, clears it and retires
// its notifications; no door opens it until the window has heard of the change.
void SignInChangesCloseTheSheetAndRetireItsReplies() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeController& first = scene.Controller(0);
  Push(first, Lists({Blocked("al", "Albania")}, {Country("fr", "France"), Country("de", "Germany")}));
  Type(parts, "fr");

  // a notification on its way as the account leaves
  Notify(first);
  const int firstReads = first.reads;
  scene.host.ChangeAuth(false);
  Settle();
  Check(first.reads == firstReads, "a notification from before the sign-out reads nothing");
  Check(!sheet->get_visible() && !scene.window->sheetOpen_,
        "a sign-out closes the sheet and frees the window's guard");
  Check(first.closed && first.listeners[0].closed, "a sign-out closes the sheet's controller");
  Check(scene.window->shown == std::vector<bool>{false}, "the window shows the signed-out state");
  Check(parts.search->get_text().empty(), "a sign-out clears the search");
  Check(PickerNames(parts).empty() && BlockedNames(parts).empty(),
        "a sign-out leaves no row of the old account");
  Check(PickerLine(parts) == "Please login to URnetwork" &&
            BlockedLine(parts) == "Please login to URnetwork",
        "after a sign-out both lists ask for a sign-in");

  Check(Click(scene.NetworkDoor()) && sheet->get_visible(),
        "signed out, the Network row still opens the sheet");
  Check(scene.Opened() == 1, "signed out, the sheet opens no controller");
  Check(PickerLine(parts) == "Please login to URnetwork" &&
            BlockedLine(parts) == "Please login to URnetwork",
        "signed out, both lists ask for a sign-in");
  PressEscape(*sheet);

  // The sign-in's epoch is current before the window's loop hears of it.
  scene.host.ChangeAuth(true);
  Check(Press(scene.SettingsDoor()) && Press(scene.NetworkDoor()), "both doors take a click");
  Check(!sheet->get_visible() && scene.Opened() == 1,
        "no door opens the sheet before the window hears of a sign-in");
  Settle();
  Check(scene.window->shown == std::vector<bool>{false, true},
        "the window shows the signed-in state");
  Check(Click(scene.NetworkDoor()) && sheet->get_visible(),
        "after the window hears of the sign-in the Network row opens the sheet");
  Check(scene.Opened() == 2 && scene.Controller(1).started,
        "the new sign-in's sheet opens its own controller");
  Check(BlockedNames(parts).empty() && BlockedLine(parts) == "Loading...",
        "nothing of the old account shows for the new sign-in");
  Push(scene.Controller(1), Lists({Blocked("ca", "Canada")}, {Country("de", "Germany")}));
  Check(BlockedNames(parts) == Names{"Canada"} && PickerNames(parts) == Names{"Germany"},
        "the new sign-in's lists show");
}

// Notifications that arrive after the window is gone touch nothing of it. Without
// the presentation guard they reach the destroyed sheet: the stale-reply control
// crashes here in CanUseSession, after its checks have failed.
void RepliesAfterTheWindowClosesTouchNothing() {
  auto scene = std::make_unique<Scene>();
  Click(scene->SettingsDoor());
  Gtk::Window* sheet = scene->Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeController& controller = scene->Controller(0);
  Push(controller, Lists({}, {Country("fr", "France")}));
  const int reads = controller.reads;
  Notify(controller);
  scene->window.reset();
  Settle();
  Check(controller.closed, "the window's end closes the sheet's controller");
  Check(controller.reads == reads, "a notification after the window closed reads nothing");
}

// The Tab key reaches every control in the sheet.
void TheKeyboardReachesEveryControl() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  Push(scene.Controller(0), Lists({Blocked("al", "Albania")},
                                 {Country("fr", "France"), Country("de", "Germany")}));
  const std::vector<Gtk::Widget*> cycle = TabCycle(*sheet);
  auto reached = [&cycle](Gtk::Widget* target) {
    if (target == nullptr) return false;
    for (Gtk::Widget* focus : cycle) {
      if (focus == target || focus->is_ancestor(*target)) return true;
    }
    return false;
  };
  Check(reached(RemoveButtonFor(parts, "Albania")), "Tab reaches the Remove button");
  Check(reached(parts.search), "Tab reaches the search");
  Check(reached(PickerButton(parts, "France")) && reached(PickerButton(parts, "Germany")),
        "Tab reaches every country");
  PressEscape(*sheet);
  Check(!sheet->get_visible(), "Escape closes the sheet from the keyboard");
}

// A long name is cut short with an ellipsis, and never makes the sheet wider than
// it opens.
void LongNamesKeepTheSheetsWidth() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  const std::string longName(300, 'W');
  Push(scene.Controller(0), Lists({Blocked("x", longName)}, {Country("y", longName + "Y")}));
  int width = 0;
  int height = 0;
  sheet->get_default_size(width, height);
  Check(width == kSheetBlocked, "the sheet opens at its own width");
  int minimum = 0;
  int natural = 0;
  int minimumBaseline = 0;
  int naturalBaseline = 0;
  sheet->get_child()->measure(Gtk::Orientation::HORIZONTAL, -1, minimum, natural,
                              minimumBaseline, naturalBaseline);
  Check(0 < minimum && minimum <= width,
        "long names never make the sheet wider than it opens (minimum " +
            std::to_string(minimum) + ", width " + std::to_string(width) + ")");
}

}  // namespace urnw

int main() {
  if (!gtk_init_check()) {
    std::printf("SKIP: GTK could not open a display\n");
    return 77;
  }
  Gtk::init_gtkmm_internals();
  urnw::BothDoorsOpenOneGuardedSheet();
  urnw::EachListShowsItsOwnState();
  urnw::SearchGoesToTheSdk();
  urnw::WritesGoThroughTheController();
  urnw::NotificationsFromAClosedPresentationReadNothing();
  urnw::SignInChangesCloseTheSheetAndRetireItsReplies();
  urnw::RepliesAfterTheWindowClosesTouchNothing();
  urnw::TheKeyboardReachesEveryControl();
  urnw::LongNamesKeepTheSheetsWidth();
  if (urnw::failures != 0) {
    std::fprintf(stderr, "FAIL after %d checks: %d failed\n", urnw::checks, urnw::failures);
    return 1;
  }
  std::printf("%d checks of the Blocked locations sheet on GTK %u.%u.%u passed\n", urnw::checks,
              gtk_get_major_version(), gtk_get_minor_version(), gtk_get_micro_version());
  return 0;
}
