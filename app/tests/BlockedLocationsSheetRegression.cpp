// The Blocked locations sheet on real GTK 4 widgets. BlockedLocationsSheetRegression.py
// extracts the actual sheet, both of its doors (the Settings row and the Network
// page's detail row) and the window's guard and auth handler from the sources into
// this file. The SDK's four calls are scripted and answered from another thread, as
// the SDK answers. No service is contacted.
// SPDX-License-Identifier: MPL-2.0
#include <gtk/gtk.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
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

// The SDK's Api as far as the sheet reaches it. Each call parks its callback for the
// case to answer later, in any order.
class FakeApi {
 public:
  void getNetworkBlockedLocations(urnet::GetNetworkBlockedLocationsCallback callback) {
    blockedReads.push_back(std::move(callback));
  }
  void getProviderLocations(urnet::FindLocationsCallback callback) {
    countryReads.push_back(std::move(callback));
  }
  void networkBlockLocation(const std::optional<urnet::NetworkBlockLocationArgs>& args,
                            urnet::NetworkBlockLocationCallback callback) {
    blocks.emplace_back(args ? args->location_id.value_or("") : "", std::move(callback));
  }
  void networkUnblockLocation(const std::optional<urnet::NetworkUnblockLocationArgs>& args,
                              urnet::NetworkUnblockLocationCallback callback) {
    unblocks.emplace_back(args ? args->location_id.value_or("") : "", std::move(callback));
  }
  size_t Calls() const {
    return blockedReads.size() + countryReads.size() + blocks.size() + unblocks.size();
  }

  std::vector<urnet::GetNetworkBlockedLocationsCallback> blockedReads;
  std::vector<urnet::FindLocationsCallback> countryReads;
  std::vector<std::pair<std::string, urnet::NetworkBlockLocationCallback>> blocks;
  std::vector<std::pair<std::string, urnet::NetworkUnblockLocationCallback>> unblocks;
};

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
  void SetBlockedLocationsAuthEpoch(uint64_t epoch);
  Gtk::Window* BlockedLocationsSheet() const { return blockedSheet_.get(); }

  std::function<bool()> sheet_open;
  std::function<void(bool open)> on_sheet_open_changed;

 private:
  void BuildBlockedLocationsRow(Gtk::Box& host);
  Gtk::Window* RootWindow();

  SdkHost& host_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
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

  void ApplyAuthState(bool loggedIn) { shown.push_back(loggedIn); }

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
};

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

// Answer on another thread, as the SDK does, then run the GTK loop.
template <typename Result>
void Answer(const std::function<void(std::optional<Result>, std::optional<std::string>)>& callback,
            std::optional<Result> result, std::optional<std::string> err = std::nullopt) {
  std::thread worker([&] { callback(result, err); });
  worker.join();
  Settle();
}

// A transport failure: no result, an error.
template <typename Result>
void Fail(const std::function<void(std::optional<Result>, std::optional<std::string>)>& callback) {
  Answer(callback, std::optional<Result>(), std::optional<std::string>("dial tcp: refused"));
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

std::optional<urnet::GetNetworkBlockedLocationsResult> BlockedList(
    const std::vector<urnet::BlockedLocation>& rows) {
  urnet::GetNetworkBlockedLocationsResult result;
  result.blocked_locations = urnet::BlockedLocationsList(rows.begin(), rows.end());
  return result;
}

urnet::LocationResult Country(const std::string& id, const std::string& name,
                              const std::string& type = urnet::LocationTypeCountry) {
  urnet::LocationResult location;
  if (!id.empty()) location.location_id = id;
  location.name = name;
  location.location_type = type;
  return location;
}

std::optional<urnet::FindLocationsResult> Countries(const std::vector<urnet::LocationResult>& rows) {
  urnet::FindLocationsResult result;
  result.locations = urnet::LocationResultList(rows.begin(), rows.end());
  return result;
}

std::optional<urnet::NetworkBlockLocationResult> BlockAnswer(const std::string& refusal = {}) {
  urnet::NetworkBlockLocationResult result;
  if (!refusal.empty()) result.error = urnet::NetworkBlockLocationError{refusal};
  return result;
}

std::optional<urnet::NetworkUnblockLocationResult> UnblockAnswer() {
  return urnet::NetworkUnblockLocationResult{};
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

  FakeApi& api() { return host.api(); }
  Gtk::Button* SettingsDoor() { return FirstButton(*window->settingsPage_); }
  Gtk::Button* NetworkDoor() { return FirstButton(*window->networkPage_); }
  Gtk::Window* Sheet() { return window->settingsPage_->BlockedLocationsSheet(); }
  bool SheetShown() { return Sheet() != nullptr && Sheet()->get_visible(); }

  static Gtk::Button* FirstButton(Gtk::Widget& root) {
    std::vector<Gtk::Button*> buttons;
    Collect(root, buttons);
    return buttons.empty() ? nullptr : buttons.front();
  }

  SdkHost host;
  std::unique_ptr<MainWindow> window;
};

// ---- the cases -------------------------------------------------------------

// Both doors lead to one sheet, which reads both lists. A door opens it only while
// no sheet is open.
void BothDoorsOpenOneGuardedSheet() {
  Scene scene;
  Check(scene.Sheet() == nullptr, "no sheet exists before a door is used");
  Check(Click(scene.SettingsDoor()), "the Settings row takes a click");
  Gtk::Window* sheet = scene.Sheet();
  Check(scene.SheetShown(), "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  Check(sheet->get_modal() && sheet->get_transient_for() == scene.window.get(),
        "the sheet is modal over the window");
  Check(sheet->get_title() == "Blocked Locations", "the sheet is titled Blocked Locations");
  Check(scene.window->sheetOpen_, "the window's guard knows the sheet is open");
  Check(scene.api().blockedReads.size() == 1 && scene.api().countryReads.size() == 1 &&
            scene.api().Calls() == 2,
        "opening reads the blocked list and the countries once each");
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  Check(BlockedLine(parts) == "Loading..." && PickerLine(parts) == "Loading...",
        "both lists say they are loading");

  Click(scene.SettingsDoor());
  Click(scene.NetworkDoor());
  Check(scene.Sheet() == sheet && scene.api().Calls() == 2,
        "neither door opens the sheet again while it is open");

  PressEscape(*sheet);
  Check(!sheet->get_visible() && !scene.window->sheetOpen_,
        "Escape closes the sheet and frees the window's guard");

  Check(Click(scene.NetworkDoor()), "the Network row takes a click");
  Check(scene.Sheet() == sheet && sheet->get_visible(), "the Network row opens the same sheet");
  Check(scene.window->sheetOpen_, "the guard knows the Network row opened it");
  Check(scene.api().blockedReads.size() == 2 && scene.api().countryReads.size() == 2,
        "reopening reads both lists again");
  sheet->close();
  Settle();
  Check(!sheet->get_visible() && !scene.window->sheetOpen_,
        "closing the sheet hides it for the next door and frees the guard");

  // Another of the window's sheets is open.
  scene.window->sheetOpen_ = true;
  Click(scene.SettingsDoor());
  Click(scene.NetworkDoor());
  Check(!sheet->get_visible() && scene.api().Calls() == 4,
        "neither door opens the sheet over another sheet");
  scene.window->sheetOpen_ = false;
}

// Each list says what it holds, on its own: loading, rows, empty or failed.
void EachListShowsItsOwnState() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeApi& api = scene.api();

  Answer(api.blockedReads[0], BlockedList({Blocked("ca", "Canada"), Blocked("al", "Albania"),
                                           Blocked("", "Atlantis")}));
  Check(BlockedNames(parts) == Names{"Albania", "Atlantis", "Canada"},
        "the blocked rows show sorted by name");
  Check(BlockedLine(parts).empty(), "the blocked list's state line hides under rows");
  Gtk::Button* atlantis = RemoveButtonFor(parts, "Atlantis");
  Check(atlantis != nullptr && !atlantis->is_sensitive() && !Click(atlantis),
        "a row the server gave no id for cannot be removed");
  Gtk::Button* canada = RemoveButtonFor(parts, "Canada");
  Check(canada != nullptr && canada->is_sensitive() && ButtonText(*canada) == "Remove",
        "a row with an id has a Remove button");
  Check(PickerLine(parts) == "Loading...",
        "the picker keeps loading while the blocked list has answered");

  urnet::LocationResult italy = Country("", "Italy");
  italy.country_location_id = "it";
  Answer(api.countryReads[0],
         Countries({Country("fr", "France"), Country("ca", "Canada"), Country("de", "Germany"),
                    Country("idf", "Ile-de-France", "region"), Country("", "Nowhere"),
                    Country("xx", ""), italy}));
  Check(PickerNames(parts) == Names{"France", "Germany", "Italy"},
        "the picker lists named countries not already blocked, by name");

  PressEscape(*sheet);
  Click(scene.SettingsDoor());
  Answer(api.blockedReads[1], BlockedList({}));
  Answer(api.countryReads[1], Countries({}));
  Check(BlockedNames(parts).empty() && BlockedLine(parts) == "No blocked locations",
        "an empty blocked list says nothing is blocked");
  Check(PickerNames(parts).empty() && PickerLine(parts) == "None",
        "an empty country list says None");

  PressEscape(*sheet);
  Click(scene.SettingsDoor());
  Fail(api.blockedReads[2]);
  Answer(api.countryReads[2], Countries({Country("fr", "France")}));
  Check(BlockedLine(parts) == "Something went wrong.",
        "a failed blocked list says so, not that nothing is blocked");
  Check(PickerNames(parts) == Names{"France"}, "the picker answers on its own");

  PressEscape(*sheet);
  Click(scene.SettingsDoor());
  Answer(api.blockedReads[3], BlockedList({Blocked("al", "Albania")}));
  Fail(api.countryReads[3]);
  Check(BlockedNames(parts) == Names{"Albania"} && PickerLine(parts) == "Something went wrong.",
        "a failed picker says so while the blocked list shows its rows");
}

// The search narrows the picker by name, ignoring case and outer spaces.
void SearchNarrowsThePicker() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeApi& api = scene.api();
  Answer(api.blockedReads[0], BlockedList({Blocked("de", "Germany")}));
  Answer(api.countryReads[0], Countries({Country("fr", "France"), Country("fi", "Finland"),
                                         Country("de", "Germany"), Country("es", "Spain")}));
  Check(PickerNames(parts) == Names{"Finland", "France", "Spain"},
        "the picker leaves out the blocked country");
  Type(parts, "f");
  Check(PickerNames(parts) == Names{"Finland", "France"}, "a letter narrows the picker");
  Type(parts, "  SPA ");
  Check(PickerNames(parts) == Names{"Spain"}, "the search ignores case and outer spaces");
  Type(parts, "germ");
  Check(PickerNames(parts).empty() && PickerLine(parts) == "No locations found",
        "a search that matches nothing says so");
  Type(parts, "");
  Check(PickerNames(parts) == Names{"Finland", "France", "Spain"},
        "clearing the search shows every country again");
  Check(api.Calls() == 2, "searching asks the server nothing");
}

// A block or an unblock reads the server's list again, refused or not.
void WritesReadTheServersListAgain() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeApi& api = scene.api();
  Answer(api.blockedReads[0], BlockedList({Blocked("al", "Albania")}));
  Answer(api.countryReads[0], Countries({Country("al", "Albania"), Country("fr", "France"),
                                         Country("de", "Germany")}));

  Check(Click(PickerButton(parts, "France")), "France takes a click");
  Check(api.blocks.size() == 1 && api.blocks[0].first == "fr",
        "a country's click blocks that country");
  Answer(api.blocks[0].second, BlockAnswer());
  Check(api.blockedReads.size() == 2 && BlockedLine(parts) == "Loading...",
        "a block reads the blocked list again");
  Answer(api.blockedReads[1], BlockedList({Blocked("al", "Albania"), Blocked("fr", "France")}));
  Check(BlockedNames(parts) == Names{"Albania", "France"} && PickerNames(parts) == Names{"Germany"},
        "the server's list shows, and France leaves the picker");

  Check(Click(RemoveButtonFor(parts, "Albania")), "Albania's Remove takes a click");
  Check(api.unblocks.size() == 1 && api.unblocks[0].first == "al",
        "Remove unblocks that row's location");
  Answer(api.unblocks[0].second, UnblockAnswer());
  Check(api.blockedReads.size() == 3, "an unblock reads the blocked list again");
  Answer(api.blockedReads[2], BlockedList({Blocked("fr", "France")}));
  Check(BlockedNames(parts) == Names{"France"} && PickerNames(parts) == Names{"Albania", "Germany"},
        "Albania returns to the picker");
  Check(ErrorLine(parts).empty(), "no error shows after writes that succeeded");

  Check(Click(PickerButton(parts, "Germany")), "Germany takes a click");
  Answer(api.blocks[1].second, BlockAnswer("too many blocked locations"));
  Check(ErrorLine(parts) == "Blocked location could not be added. Please try again later.",
        "a refused block says so");
  Check(api.blockedReads.size() == 4, "a refused block still reads the list again");
  Answer(api.blockedReads[3], BlockedList({Blocked("fr", "France")}));

  Check(Click(RemoveButtonFor(parts, "France")), "France's Remove takes a click");
  Check(ErrorLine(parts).empty(), "a new write clears the last write's error");
  Fail(api.unblocks[1].second);
  Check(ErrorLine(parts) == "Blocked location could not be removed. Please try again later.",
        "a failed unblock says so");
  Check(api.blockedReads.size() == 5, "a failed unblock still reads the list again");
}

// A reply that belongs to a closed presentation changes nothing, before or after the
// sheet opens again.
void RepliesFromAClosedPresentationChangeNothing() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeApi& api = scene.api();
  auto oldBlocked = api.blockedReads[0];
  auto oldCountries = api.countryReads[0];

  PressEscape(*sheet);
  Answer(oldBlocked, BlockedList({Blocked("al", "Albania")}));
  Click(scene.NetworkDoor());
  Check(BlockedNames(parts).empty() && BlockedLine(parts) == "Loading...",
        "a reply that came while the sheet was closed does not show");
  Answer(oldCountries, Countries({Country("fr", "France")}));
  Check(PickerNames(parts).empty() && PickerLine(parts) == "Loading...",
        "a reply from before the sheet closed does not show after it reopens");

  Answer(api.blockedReads[1], BlockedList({Blocked("ca", "Canada")}));
  Answer(api.countryReads[1], Countries({Country("de", "Germany")}));
  Check(BlockedNames(parts) == Names{"Canada"} && PickerNames(parts) == Names{"Germany"},
        "the reopened sheet shows its own replies");

  Check(Click(PickerButton(parts, "Germany")), "Germany takes a click");
  PressEscape(*sheet);
  Click(scene.SettingsDoor());
  const size_t reads = api.blockedReads.size();
  Answer(api.blocks[0].second, BlockAnswer("refused"));
  Check(api.blockedReads.size() == reads && ErrorLine(parts).empty(),
        "a write's reply from a closed presentation reads nothing and shows no error");
}

// A sign-out or sign-in closes the sheet, clears it and retires its replies; no door
// opens it until the window has heard of the change.
void SignInChangesCloseTheSheetAndRetireItsReplies() {
  Scene scene;
  Click(scene.SettingsDoor());
  Gtk::Window* sheet = scene.Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeApi& api = scene.api();
  auto oldBlocked = api.blockedReads[0];
  Answer(api.countryReads[0], Countries({Country("fr", "France"), Country("de", "Germany")}));
  Type(parts, "fr");
  Check(PickerNames(parts) == Names{"France"}, "the search narrows the picker");

  scene.host.ChangeAuth(false);
  Settle();
  Check(!sheet->get_visible() && !scene.window->sheetOpen_,
        "a sign-out closes the sheet and frees the window's guard");
  Check(scene.window->shown == std::vector<bool>{false}, "the window shows the signed-out state");
  Check(parts.search->get_text().empty(), "a sign-out clears the search");
  Check(PickerNames(parts).empty() && BlockedNames(parts).empty(),
        "a sign-out leaves no row of the old account");
  Check(PickerLine(parts) == "Please login to URnetwork" &&
            BlockedLine(parts) == "Please login to URnetwork",
        "after a sign-out both lists ask for a sign-in");

  const size_t calls = api.Calls();
  Check(Click(scene.NetworkDoor()) && sheet->get_visible(),
        "signed out, the Network row still opens the sheet");
  Check(api.Calls() == calls, "signed out, the sheet asks the server nothing");
  Check(PickerLine(parts) == "Please login to URnetwork" &&
            BlockedLine(parts) == "Please login to URnetwork",
        "signed out, both lists ask for a sign-in");
  PressEscape(*sheet);

  // The sign-in's epoch is current before the window's loop hears of it.
  scene.host.ChangeAuth(true);
  Check(Press(scene.SettingsDoor()) && Press(scene.NetworkDoor()), "both doors take a click");
  Check(!sheet->get_visible() && api.Calls() == calls,
        "no door opens the sheet before the window hears of a sign-in");
  Settle();
  Check(scene.window->shown == std::vector<bool>{false, true},
        "the window shows the signed-in state");
  Check(Click(scene.NetworkDoor()) && sheet->get_visible(),
        "after the window hears of the sign-in the Network row opens the sheet");
  Check(api.blockedReads.size() == 2 && api.countryReads.size() == 2,
        "the new sign-in's sheet reads both lists");

  Answer(oldBlocked, BlockedList({Blocked("al", "Albania")}));
  Check(BlockedNames(parts).empty() && BlockedLine(parts) == "Loading...",
        "a reply from before the sign-out does not show for the new sign-in");
  Answer(api.blockedReads[1], BlockedList({Blocked("ca", "Canada")}));
  Answer(api.countryReads[1], Countries({Country("de", "Germany")}));
  Check(BlockedNames(parts) == Names{"Canada"} && PickerNames(parts) == Names{"Germany"},
        "the new sign-in's replies show");
}

// Replies that arrive after the window is gone touch nothing of it. Without the
// presentation guard they reach the destroyed sheet: the stale-reply control
// crashes here in CanUseSession, after its checks have failed.
void RepliesAfterTheWindowClosesTouchNothing() {
  auto scene = std::make_unique<Scene>();
  Click(scene->SettingsDoor());
  Gtk::Window* sheet = scene->Sheet();
  Check(sheet != nullptr, "the Settings row opens the sheet");
  if (sheet == nullptr) return;
  const SheetParts parts = Parts(*sheet);
  if (parts.error == nullptr) return;
  FakeApi& api = scene->api();
  Answer(api.countryReads[0], Countries({Country("fr", "France")}));
  Check(Click(PickerButton(parts, "France")), "France takes a click");
  Check(api.blocks.size() == 1, "the block is on its way");
  scene->window.reset();
  Settle();
  Answer(api.blocks[0].second, BlockAnswer());
  Check(api.blockedReads.size() == 1, "a write's reply after the window closed reads nothing");
  Answer(api.blockedReads[0], BlockedList({Blocked("al", "Albania")}));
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
  FakeApi& api = scene.api();
  Answer(api.blockedReads[0], BlockedList({Blocked("al", "Albania")}));
  Answer(api.countryReads[0], Countries({Country("fr", "France"), Country("de", "Germany")}));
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
  FakeApi& api = scene.api();
  const std::string longName(300, 'W');
  Answer(api.blockedReads[0], BlockedList({Blocked("x", longName)}));
  Answer(api.countryReads[0], Countries({Country("y", longName + "Y")}));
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
  urnw::SearchNarrowsThePicker();
  urnw::WritesReadTheServersListAgain();
  urnw::RepliesFromAClosedPresentationChangeNothing();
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
