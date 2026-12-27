// The location/provider chooser (port of the apple ProviderListSheet and the
// android BrowseLocations screen): a search box over the SDK-bucketed location
// sections. The SDK's LocationsViewController does all grouping and search; this
// sheet only renders the six lists it returns, with the connected network peers
// (PeerViewController — connected AND provide-enabled only) pinned as the first
// section. Tapping any row connects to it and hides the sheet.
//
// Section order mirrors mobile: network peers, then "best matches" (while
// searching) or a single "best available" row (idle), then countries, regions,
// cities, devices. Selection is reflected with a trailing check; peers also
// carry a green "providing" glyph. Every row is a button, named as the
// Network page names its rows (LocationRowName.hpp), so the chooser works
// from the keyboard and with a screen reader. SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <optional>
#include <string>

#include <gtkmm.h>

#include "PeerLocation.hpp"  // PeerDisplayName, PeerConnectLocation
#include "SdkHost.hpp"

namespace urnw {

class LocationsSheet : public Gtk::Window {
 public:
  LocationsSheet(Gtk::Window& parent, SdkHost& host);
  ~LocationsSheet() override;

  // the devices page, from the peers of a network that has too many to show
  std::function<void()> on_open_manage_devices;

  void Open();
  // The chooser as Fixed IP's backup picker (the Advanced editor; owner
  // 2026-12-07), over `over`: only the locations the sdk lets be a backup
  // (SdkHost::CanBeFixedIpBackup), "None" in place of the best available
  // provider, `current` marked, and a tap hands its choice to `picked` instead
  // of connecting. Open() makes it the connect chooser again.
  void OpenToPickBackup(Gtk::Window& over, const std::optional<urnet::ConnectLocation>& current,
                        std::function<void(const std::optional<urnet::ConnectLocation>&)> picked);
  // Re-read peers + filtered locations + the selected location and rebuild the
  // sections. Cheap enough to run on every locations/peers change event.
  void Refresh();
  // The peers changed: Refresh, unless they are the peers it shows, in whatever
  // order they came, so a push that moves no row leaves the rows alone.
  void OnPeersEvent();

 private:
  void RebuildSections();
  void AppendLocationSection(const std::string& title,
                             const std::optional<urnet::ConnectLocationList>& items,
                             const std::optional<urnet::ConnectLocation>& selected);
  // `caption` replaces the provider count line when it is not empty.
  Gtk::Button* MakeLocationRow(const urnet::ConnectLocation& location, bool selected,
                               const std::string& caption = {});
  Gtk::Button* MakePeerRow(const urnet::NetworkPeer& peer, bool selected);
  Gtk::Button* MakeBestAvailableRow(bool selected);
  void OnSearchChanged();
  // Picking a backup: `location` goes to the pick and the sheet hides, and
  // true; false when the chooser connects.
  bool Picked(const std::optional<urnet::ConnectLocation>& location);
  // A row the sheet shows: every one while connecting, a backup's while picking.
  bool Shows(const urnet::ConnectLocation& location) const;

  SdkHost& host_;
  Gtk::Window& parent_;
  // the rows built again at a scheme switch (their dots' data colors)
  sigc::connection schemeChanged_;
  // the backup pick while picking (OpenToPickBackup), else empty
  std::function<void(const std::optional<urnet::ConnectLocation>&)> pick_;
  std::optional<urnet::ConnectLocation> pickCurrent_;
  Gtk::SearchEntry searchEntry_;
  Gtk::Label statusLabel_;  // loading / no-results
  Gtk::Box sectionsBox_{Gtk::Orientation::VERTICAL, 12};
  std::string currentQuery_;
  // the peers the sections were built with
  std::optional<urnet::NetworkPeerList> drawnPeers_;
  bool drawnPeersOff_ = false;  // SdkHost::PeersListOff
};

}  // namespace urnw
