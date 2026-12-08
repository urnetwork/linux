// The Advanced editor (owner, 2026-12-07; design1207 AdvancedEditor.dc.html),
// opened from the connect options' Advanced row: Providers (the fewest and
// the most, with steppers), Exit type (Pro: Residential exits only, Unique
// IP, and the exit filter's status under them), Speed check (test the
// connected providers, a row for each, remove the slow ones), Mobile carrier,
// Excluded locations (Settings' list), Fixed IP backup, then Reset to
// defaults and Done.
//
// Every setting and every decision is the sdk's (SdkHost's Advanced
// accessors, sdk b01066b9): a control writes, and the sheet shows what the sdk
// reads back at the next DrawerEvent::AdvancedSettings, with no rule of its
// own. The plan gates the exit type: a non-Pro tap on either switch takes the
// existing upgrade flow (on_upgrade) instead of writing. The speed check's
// controller is open while the sheet shows (SdkHost::SetSpeedCheckShown).
//
// A sheet as the others are: a modal window transient for the main window,
// hidden on close, kept for its next showing. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "SdkHost.hpp"

namespace urnw {

class ProgressRing;

class AdvancedSheet : public Gtk::Window {
 public:
  AdvancedSheet(Gtk::Window& parent, SdkHost& host);
  ~AdvancedSheet() override;

  // Reads everything again and presents; the speed check opens with it.
  void Open();
  // DrawerEvent::AdvancedSettings: the settings and the summary, read again.
  void RefreshSettings();
  // DrawerEvent::ExitFilterStatus, and a device coming or going: the line
  // under Exit type, read again.
  void RefreshStatus();
  // DrawerEvent::SpeedCheck: the speed check, read again.
  void RefreshSpeedCheck();

  // Whether the plan is Pro: the exit type's switches write only for Pro.
  std::function<bool()> is_pro;
  // A non-Pro tap on an exit type switch, and the status line's Get Pro: the
  // window's upgrade flow.
  std::function<void()> on_upgrade;
  // Excluded exit locations: Settings' sheet of them.
  std::function<void()> on_open_excluded_locations;
  // Backup exit: the location chooser picking one (LocationsSheet::OpenToPickBackup).
  std::function<void()> on_pick_backup;

 private:
  struct Stepper {
    Gtk::Label* value = nullptr;
    Gtk::Button* fewer = nullptr;
    Gtk::Button* more = nullptr;
  };
  // One provider's row of the speed check, kept while the sdk lists it and
  // updated in place, so a live change never rebuilds the list, reorders it
  // or takes the keyboard focus away (owner 2026-12-08): the place over one
  // metrics line, one indicator at the right edge in a box that is always
  // there, then the remove icon.
  struct SpeedRow {
    std::string key;       // the row's ClientId, or its place in the list without one
    std::string clientId;  // empty: the row has no remove icon
    Gtk::Box* root = nullptr;  // a group to assistive tech, named by advanced::SpeedRowName
    Gtk::Label* place = nullptr;
    Gtk::Label* metrics = nullptr;  // "42 ms · 24 Mbps", or "No answer"
    // the indicator: the spinner while a value is still to come and none is
    // measured, the ring while one is
    Gtk::Spinner* queued = nullptr;
    ProgressRing* ring = nullptr;
    Gtk::Button* remove = nullptr;
  };

  void BuildUi();
  Gtk::Box* MakeSection(Gtk::Box& form, const Glib::ustring& caption, bool proBadge = false);
  Stepper MakeStepperRow(Gtk::Box& card, const Glib::ustring& label,
                         std::function<void(int delta)> step);
  Gtk::Switch* MakeSwitchRow(Gtk::Box& card, const Glib::ustring& title,
                             const Glib::ustring& note);
  Gtk::Button* MakeOpenRow(Gtk::Box& card, const Glib::ustring& title, Gtk::Label*& value);
  // A stepper tap: the setting moved one step within the sdk's bounds.
  void StepMin(int delta);
  void StepMax(int delta);
  // An exit type switch flipped by the user: written for Pro, else put back
  // and the upgrade flow opened.
  void OnExitTypeToggled(Gtk::Switch& source, bool residential);
  // The carrier and Fixed IP backup rows grey out while Unique IP is on: the
  // sdk ignores both then. The backup row greys out with Fixed IP off too
  // (advanced::BackupRowEnabled); the section shows either way.
  void ApplyUniqueIpRows();
  // The speed check's rows: a new one, one row read again, and a row's remove
  // icon (the focus moves to the next row's icon first).
  SpeedRow MakeSpeedRow(const std::string& key, const std::string& clientId);
  void ApplySpeedRow(SpeedRow& row, const urnet::ProviderSpeedResult& result, bool running);
  void RemoveSpeedRow(const std::string& clientId);
  // The carriers at the selected location, then a list to pick one from.
  void OpenCarrierPicker();
  void ShowCarriers(const std::optional<urnet::ProviderCarrierList>& carriers);

  SdkHost& host_;
  // false once destroyed: a carrier read lands on the main loop later
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  SdkHost::AdvancedSettings settings_;
  // the connect options' Fixed IP switch reads on (the performance profile
  // keeps one exit), read with the settings
  bool fixedIp_ = false;
  bool syncing_ = false;  // guards the switches while the sheet writes them

  Stepper min_;
  Stepper max_;
  Gtk::Switch* residential_ = nullptr;
  Gtk::Switch* uniqueIp_ = nullptr;
  Gtk::Box* statusLine_ = nullptr;
  Gtk::Label* statusText_ = nullptr;
  Gtk::Button* statusGetPro_ = nullptr;
  Gtk::Button* testButton_ = nullptr;
  // the button reads Stop testing: a test runs, and a click stops it
  bool speedTestStops_ = false;
  Gtk::Label* speedEmpty_ = nullptr;
  Gtk::Box* speedRows_ = nullptr;
  // the rows in the sdk's order
  std::vector<SpeedRow> speedRowList_;
  Gtk::Button* removeSlow_ = nullptr;
  Gtk::Button* carrierRow_ = nullptr;
  Gtk::Label* carrierValue_ = nullptr;
  Gtk::Popover* carrierPopover_ = nullptr;
  Gtk::Box* carrierList_ = nullptr;
  Gtk::Label* excludedValue_ = nullptr;
  Gtk::Button* backupRow_ = nullptr;
  Gtk::Label* backupValue_ = nullptr;
  // "Not used while Unique IP is on." under the greyed carrier row.
  Gtk::Label* carrierUnused_ = nullptr;
  Gtk::Label* backupNote_ = nullptr;
};

}  // namespace urnw
