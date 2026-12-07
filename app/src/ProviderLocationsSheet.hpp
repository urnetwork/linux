// The connected providers and where they are: a fixed globe over an
// independently scrolling list, one row per provider in the current connect
// window. Opened from the home screen's "Connected to N providers" label.
//
// Port of the android ProviderLocationsScreen, with the desktop affordances the
// android version could not have (an explicit dismiss in the header, an inline
// remove button rather than a swipe, and a mouse wheel driving the globe).
//
// The SDK returns the providers in DISPLAY ORDER -- west to east about their
// centroid, then the ones with no coordinates -- and that order is preserved
// verbatim, so the list reads left to right in the order the globe's wheel
// steps through. It is not a duration order, so the location override's target
// ("the oldest provider with coordinates") is found by stamp, not by taking the
// first plottable row: see OldestPlottableIndex.
//
// Above the globe sits the device-location override toggle (see
// LocationOverride.hpp), which is a real, supported feature on linux.
//
// The selected row offers "Stay on this exit" (ProviderLocationRow.hpp), which
// reconnects to that one provider by its client id; the provider the connection
// already stays on says so instead.
//
// A provider reached through extenders wears their rings on its dot, in the
// list and on the globe, and its row lists each extender under the connected
// time: a ring in the extender's color and its address, copied on a click
// (connect/EXTENDER.md K9). A direct or p2p provider shows neither.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <set>
#include <string>
#include <vector>

#include <adwaita.h>
#include <gtkmm.h>

#include <map>

#include "LocationOverride.hpp"
#include "LocationOverrideGuide.hpp"
#include "PostQuantumIdentity.hpp"
#include "ProviderGlobe.hpp"
#include "ProviderLocationRow.hpp"
#include "SdkHost.hpp"

namespace urnw {

// Maps the SDK list onto the render rows, preserving the SDK's ordering
// (the view controller's display order) verbatim. Coordinates come from the city centroid
// when the server knows it, else the region centroid; a provider with neither
// is listed but not plotted. Shared by the sheet and by MainWindow, which keeps
// the location override following the oldest provider even while the sheet is
// closed and the window is hidden to the tray.
std::vector<ProviderLocationRow> MapConnectedProviderLocations(
    const urnet::ConnectedProviderLocationList& locations);

class ProviderLocationsSheet : public Gtk::Window {
 public:
  ProviderLocationsSheet(Gtk::Window& parent, SdkHost& host,
                         LocationOverrideController* locationOverride);
  ~ProviderLocationsSheet() override;

  void Open();
  // Re-read the SDK getter and reconcile. Safe to call on every change event:
  // the rows are compared by value first, so the frequent window-turnover
  // notifications and the per-second duration clock cannot thrash the widgets.
  void Refresh();

 private:
  struct RowWidgets {
    Gtk::Box* container = nullptr;
    Gtk::DrawingArea* dot = nullptr;
    Gtk::Label* clientId = nullptr;
    // the provider's e2e identity identicon, shown to the right of the client
    // id only when the provider has a verified session (nullptr otherwise)
    IdenticonWidget* pqBadge = nullptr;
    // the address-family tag ("both" / "v4" / "v6"), trailing the id row
    Gtk::Label* ipFamily = nullptr;
    Gtk::Label* place = nullptr;
    Gtk::Label* coordinates = nullptr;
    Gtk::Label* duration = nullptr;
    // the extender lines' addresses, faint like the client id unless the row
    // is selected; one per extender, none for a direct or p2p route
    std::vector<Gtk::Label*> extenderAddresses;
    Gtk::Button* remove = nullptr;
    // "Stay on this exit": the offer (note + button) and the staying line, both
    // built for every row and shown by UpdateSelection
    Gtk::Box* stayOffer = nullptr;
    Gtk::Label* staying = nullptr;
  };

  std::vector<ProviderLocationRow> ReadRows();
  void BuildHeader(Gtk::Box& root);
  void BuildOverrideSection(Gtk::Box& root);
  void RebuildList();
  Gtk::Widget* BuildRow(size_t index, RowWidgets& out);
  void UpdateSelection();
  void UpdateDurations();
  void Select(const std::string& clientId);
  // Mirrors the SDK view controller's selection (the source of truth) into the
  // list and the globe.
  void RefreshSelection();
  // Brings the selected row back on screen when it has scrolled out of sight.
  void ScrollSelectedIntoView();
  void CopyClientId(const std::string& clientId);
  void CopyExtenderAddress(const std::string& ip);
  void RemoveProvider(const std::string& clientId);
  // connect to the row's provider alone (SdkHost::Connect) and close the sheet
  void StayOnExit(const ProviderLocationRow& row);
  void RefreshOverrideSection();
  bool OnDurationTick();

  SdkHost& host_;
  LocationOverrideController* locationOverride_ = nullptr;

  AdwToastOverlay* toastOverlay_ = nullptr;
  ProviderGlobe* globe_ = nullptr;
  Gtk::Box listBox_{Gtk::Orientation::VERTICAL};
  Gtk::ScrolledWindow* scroller_ = nullptr;
  Gtk::Label* statusLabel_ = nullptr;  // empty state / "unavailable until connected"

  // override section widgets
  Gtk::Box* overrideBox_ = nullptr;
  Gtk::Switch* overrideSwitch_ = nullptr;
  Gtk::Label* overrideNote_ = nullptr;
  bool updatingOverrideSwitch_ = false;

  std::vector<ProviderLocationRow> rows_;
  std::vector<RowWidgets> rowWidgets_;
  // providers with a verified e2e session, keyed by egress client id (the same
  // id the rows carry). Membership drives the identicon badge; the badge raster
  // comes from the entry's key via cache_. Snapshotted each Refresh and value-
  // compared so an identity change forces a rebuild even when the location rows
  // are unchanged.
  std::vector<IdentityRow> identityRows_;
  std::map<std::string, const IdentityRow*> identityByClientId_;
  IdenticonCache cache_;
  std::string selectedClientId_;
  // the client id of the current location when it is a client id location (a
  // stayed exit or a network peer), else empty; re-read on every Refresh
  std::string stayingClientId_;
  bool deviceAvailable_ = false;

  sigc::connection durationTick_;
  std::unique_ptr<LocationOverrideGuide> guide_;
};

}  // namespace urnw
