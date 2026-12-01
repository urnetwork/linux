// Settings > Connections > Hotspot proxy: shares this computer's URnetwork
// connection with the devices on its hotspot or shared connection
// (NetworkManager's Wi-Fi hotspot, or a connection shared with other
// computers) through an HTTP and a SOCKS5 proxy, as the android app's Hotspot
// proxy screen does. urnetworkd runs the proxy next to the tunnel session's
// device and the sdk owns every rule of it; this sheet shows its status and
// passes the owner's switch and New password on through SdkHost. What shows
// is decided in HotspotProxyPresentation.hpp; this draws it.
//
// The status is re-read on open and on the window's DrawerEvent dispatch
// (SettingsPage::OnHotspotProxyEvent): HotspotProxyStatus, DeviceLifecycle,
// and the command queue settling, since no read is made while commands are
// outstanding.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "HotspotProxyPresentation.hpp"
#include "SdkHost.hpp"
#include "Ui.hpp"

namespace urnw {

class HotspotProxySheet : public Gtk::Window {
 public:
  HotspotProxySheet(Gtk::Window& parent, SdkHost& host);

  // Reads the status, then presents the sheet.
  void Open();
  // Reads the status again and draws it; nothing while connect commands are
  // outstanding (SdkHost::CommandsBusy), when the window calls again once
  // they settle.
  void Refresh();

 private:
  void Apply(const std::optional<hotspot_proxy::Status>& status);
  void RenderRows(const std::vector<hotspot_proxy::CopyRow>& rows);
  // Puts the text on the clipboard and says so.
  void Copy(const std::string& text);

  SdkHost& host_;
  ToastSlot toasts_;
  Gtk::Widget* toastContext_ = nullptr;  // inside the sheet's toast overlay
  Gtk::Switch* share_ = nullptr;
  bool applyingShare_ = false;  // echo guard: Apply writes the switch
  Gtk::Label* line_ = nullptr;
  Gtk::Box* details_ = nullptr;
  Gtk::Box* rows_ = nullptr;
  Gtk::Button* copyDetails_ = nullptr;
  Gtk::Button* newPassword_ = nullptr;
  // the rows drawn, so a status that changes none of them leaves them and the
  // focus alone
  std::vector<hotspot_proxy::CopyRow> drawnRows_;
  // the status drawn, whose connection details Copy connection details copies
  std::optional<hotspot_proxy::Status> status_;
};

}  // namespace urnw
