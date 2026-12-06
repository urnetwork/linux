// Settings > Connections > Hotspot proxy: shares this computer's URnetwork
// connection with the devices on its hotspot or shared connection
// (NetworkManager's Wi-Fi hotspot, or a connection shared with other
// computers) through an HTTP and a SOCKS5 proxy, as the android app's Hotspot
// proxy screen does. urnetworkd runs the proxy next to the tunnel session's
// device and the sdk owns every rule of it; this sheet shows its status and
// passes the owner's switch and New password on through SdkHost. What shows
// is decided in HotspotProxyPresentation.hpp; this draws it.
//
// While the proxy is on it also lists the devices using it, as a phone's
// hotspot screen does (sdk PROXY-DEVICES.md): Connected devices with their
// count and a row each, Data usage, Blocked devices with Allow, and the
// Notify when a device joins switch, with a line and Open Settings while the
// system blocks the notifications. They come from the sheet's controller (sdk
// ProxyViewController), which SdkHost opens while the sheet shows. A row opens
// the device's dialog (its name, Rename, Disconnect), and Disconnect asks
// first; every write goes through SdkHost to the controller. A join
// notification's click opens the sheet with its device first and marked.
//
// The status and the devices are re-read on open and on the window's
// DrawerEvent dispatch (SettingsPage::OnHotspotProxyEvent):
// HotspotProxyStatus, HotspotProxyDevices, DeviceLifecycle, and the command
// queue settling, since no read is made while commands are outstanding.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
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
  ~HotspotProxySheet() override;

  // Reads the status, then presents the sheet.
  void Open();
  // Reads the status and the devices again and draws them; nothing while
  // connect commands are outstanding (SdkHost::CommandsBusy), when the window
  // calls again once they settle.
  void Refresh();

 private:
  // A connected device's row, keyed by its device id so a row keeps its
  // focus while its usage moves.
  struct DeviceRowView {
    std::string deviceId;
    Gtk::Button* root = nullptr;
    Gtk::Label* title = nullptr;
    Gtk::Label* detail = nullptr;
    Gtk::Label* rate = nullptr;
    // shown for the device a link opened the sheet on
    Gtk::Box* marker = nullptr;
    // the root's accessible label as last set
    std::string accessibleLabel;
  };

  void Apply(const SdkHost::HotspotProxyReading& reading);
  void RenderRows(const std::vector<hotspot_proxy::CopyRow>& rows);
  // The device sections from the last reading, at the current time: the read
  // and the clock's tick both draw through it.
  void RenderDevices();
  void RenderDeviceRows(const std::vector<hotspot_proxy::DeviceRow>& rows);
  DeviceRowView BuildDeviceRow(const std::string& deviceId);
  void UpdateDeviceRow(DeviceRowView& view, const hotspot_proxy::DeviceRow& row);
  void RenderBlocked(const std::vector<hotspot_proxy::BlockedRow>& rows);
  // The device's dialog for a row the owner clicked, and the confirmation
  // its Disconnect asks (hotspot_proxy::DeviceFlow).
  void OpenDeviceDialog(const std::string& deviceId);
  void OpenDisconnectConfirm();
  // Closes the flow's dialogs, as their Cancel would.
  void CloseFlowDialogs();
  // The controller opens as the sheet shows and closes as it hides, with the
  // clock's tick and the device rows.
  void OnShown();
  void OnHidden();
  // Tells the controller whether the system lets the app's notifications
  // through (DesktopNotifications.hpp), as the sheet shows and each time it is
  // in front again; the bus answers on the main loop.
  void ReportSystemNotifications();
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

  // ---- the devices ----
  // the last reading, which the clock's tick draws again
  SdkHost::HotspotProxyReading reading_;
  // the switches show a tap until the controller reads it back
  hotspot_proxy::HeldSwitch shareHold_;
  hotspot_proxy::HeldSwitch notifyHold_;
  // the rows as last drawn, which the dialog opens on
  std::vector<hotspot_proxy::DeviceRow> deviceRowsDrawn_;
  std::vector<hotspot_proxy::BlockedRow> blockedRowsDrawn_;
  hotspot_proxy::DeviceFlow flow_;
  Gtk::Box* devices_ = nullptr;  // sections 2-6, shown while the proxy is on
  Gtk::Label* count_ = nullptr;
  Gtk::Box* deviceRows_ = nullptr;
  std::vector<DeviceRowView> deviceRowViews_;
  Gtk::Label* noDevices_ = nullptr;
  Gtk::Label* usage_ = nullptr;
  Gtk::Box* blocked_ = nullptr;
  Gtk::Box* blockedRows_ = nullptr;
  Gtk::Switch* notify_ = nullptr;
  bool applyingNotify_ = false;  // echo guard: RenderDevices writes the switch
  // hotspot_proxy_notifications_blocked and Open Settings, while the
  // controller says the system blocks the notifications
  Gtk::Label* notifyBlocked_ = nullptr;
  Gtk::Button* notificationSettings_ = nullptr;
  // the desktop's notification settings open here (GNOME Settings)
  bool canOpenNotificationSettings_ = false;
  // the device a join notification's link opened this showing on
  std::string focusDeviceId_;
  // the flow's open dialog, cleared as GTK finalizes it
  GtkWidget* deviceDialog_ = nullptr;
  GtkWidget* confirmDialog_ = nullptr;
  // false once the sheet is gone, for a dialog's answer that comes after
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  // a second's tick while the sheet shows: the connected times move
  sigc::connection clockTick_;
  sigc::connection shownSignal_;
  sigc::connection hiddenSignal_;
  sigc::connection activeSignal_;
};

}  // namespace urnw
