// The Advanced editor (owner, 2026-12-07; design1207 AdvancedEditor.dc.html),
// opened from the connect options' Advanced row: Providers (the fewest and
// the most, with steppers), Exit type (Pro: Residential exits only, Unique
// IP with its New address button, and the exit filter's status under them),
// Speed check (test the
// connected providers, a row for each, remove the slow ones), Mobile carrier,
// Excluded locations (Settings' list), Fixed IP backup, Use nearby locations,
// Post Quantum Encryption, then Reset to defaults and Done.
//
// The sheet draws one controller of the sdk's, AdvancedSettingsViewController
// (sdk 654649d9; connect CODESTYLE, SDK), and calls its actions: its snapshot
// (SdkHost::AdvancedPanel) holds the settings with the steppers' bounds, the
// chips, the carriers, Fixed IP's backup, which rows pick and why one is
// greyed, the exit filter's status and the speed check, each row with what it
// draws. A control calls an action (SdkHost::AdvancedPanelAction), and the
// sheet shows the snapshot the controller reads back at the next
// DrawerEvent::AdvancedPanel. The controller is open with the presentation, or
// with no device over the space's saved settings (the connect options' row
// draws its chips); the carriers are asked for only
// while the carrier picker shows (SetCarriersWanted). The sheet keeps its
// drawing, its words and the plan's gate: a non-Pro tap on an exit type switch
// takes the existing upgrade flow (on_upgrade).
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

  // Opens the controller, draws its snapshot and presents.
  void Open();
  // DrawerEvent::AdvancedPanel, a device coming or going, and the commands
  // settling: the snapshot, read and drawn again.
  void Refresh();
  // Fixed IP's backup as the snapshot holds it (the chooser marks it), and the
  // chooser's pick, the controller's SetFixedIpBackup.
  std::optional<urnet::ConnectLocation> FixedIpBackup() const;
  void SetFixedIpBackup(const std::optional<urnet::ConnectLocation>& location);

  // Whether the plan is Pro: the exit type's switches write only for Pro.
  std::function<bool()> is_pro;
  // A non-Pro tap on an exit type switch, and the status line's Get Pro: the
  // window's upgrade flow. `uniqueExit`: Unique IP's switch, the schema's
  // unique_exit feature; Residential exits only (its switch and the status
  // line's Get Pro, which only its gate offers) is a feature gate with no
  // schema feature, as android and windows send it.
  std::function<void(bool uniqueExit)> on_upgrade;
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
    std::string clientId;  // RemoveProvider names it by this
    Gtk::Box* root = nullptr;  // a group to assistive tech, named by advanced::SpeedRowName
    Gtk::Label* place = nullptr;
    Gtk::Label* metrics = nullptr;  // "42 ms · 24 Mbps", or "No answer"
    // the indicator the sdk says (AdvancedSpeedRow.Indicator): the spinner,
    // the ring at its progress, or a dash
    Gtk::Spinner* queued = nullptr;
    ProgressRing* ring = nullptr;
    Gtk::Label* dash = nullptr;
    Gtk::Button* remove = nullptr;
  };

  void BuildUi();
  // A card of the form under its caption; none for an empty caption.
  Gtk::Box* MakeSection(Gtk::Box& form, const Glib::ustring& caption, bool proBadge = false);
  Stepper MakeStepperRow(Gtk::Box& card, const Glib::ustring& label,
                         std::function<void(int delta)> step);
  Gtk::Switch* MakeSwitchRow(Gtk::Box& card, const Glib::ustring& title,
                             const Glib::ustring& note);
  Gtk::Button* MakeOpenRow(Gtk::Box& card, const Glib::ustring& title, Gtk::Label*& value);
  // An exit type switch flipped by the user: the controller's action for Pro,
  // else put back and the upgrade flow opened.
  void OnExitTypeToggled(Gtk::Switch& source, bool residential);
  // The snapshot drawn: the settings, the line under Exit type, the speed check.
  void ApplySettings();
  void ApplyStatus();
  // New address under Unique IP, while that is on: the button and its line.
  void ApplyNewAddress();
  void ApplySpeedCheck();
  // The carrier and Fixed IP backup rows as the sdk says: whether each picks,
  // and the note under a greyed one saying why.
  void ApplyRowReasons();
  // The speed check's rows: a new one, one row drawn again, and a row's remove
  // icon (the focus moves to the next row's icon first).
  SpeedRow MakeSpeedRow(const std::string& key, const std::string& clientId);
  void ApplySpeedRow(SpeedRow& row, const urnet::AdvancedSpeedRow& result);
  void RemoveSpeedRow(const std::string& clientId);
  // The carrier picker: the snapshot's carriers (asked again after a failed
  // ask), drawn again with each snapshot while it shows.
  void OpenCarrierPicker();
  void ShowCarriers();

  SdkHost& host_;
  // the controller's snapshot as last drawn, a loaded one
  urnet::AdvancedSettingsSnapshot snapshot_;
  // every section of the form: greyed while the controller has not read its
  // sources
  Gtk::Box* form_ = nullptr;
  bool syncing_ = false;  // guards the switches while the sheet writes them

  Stepper min_;
  Stepper max_;
  Gtk::Switch* residential_ = nullptr;
  Gtk::Switch* uniqueIp_ = nullptr;
  // New address, under Unique IP while it is on: the button, and one line that
  // says where the change stands
  Gtk::Box* newAddress_ = nullptr;
  Gtk::Button* newAddressButton_ = nullptr;
  Gtk::Label* newAddressNote_ = nullptr;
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
  // why the carrier row is greyed, under it ("Not used while Unique IP is
  // on."), and the backup row's one note: its reason while greyed ("Not used
  // while Unique IP is on.", "Works with Fixed IP on."), else what the backup
  // is for
  Gtk::Label* carrierReason_ = nullptr;
  Gtk::Label* backupNote_ = nullptr;
  Gtk::Switch* nearbyLocations_ = nullptr;
  Gtk::Label* nearbyStatus_ = nullptr;
  Gtk::Box* postQuantumCard_ = nullptr;
  Gtk::Switch* postQuantum_ = nullptr;
};

}  // namespace urnw
