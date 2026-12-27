// System-tray icon via the StatusNotifierItem (SNI) spec, spoken directly over
// D-Bus with GDBus. We deliberately avoid libappindicator/ayatana because those
// pull GTK3 in-process for their menu — this app is GTK4-only, so we serve the
// SNI object and its com.canonical.dbusmenu ourselves. Falls back gracefully
// (no tray) on desktops without a StatusNotifierWatcher, or whose watcher has
// no host to draw the icons, and says so (Available): the window must not hide
// to a tray that is not there (TrayPolicy.hpp). The watcher's name is watched,
// so a tray host that starts after the app, or restarts, gets the icon again.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>

#include <gio/gio.h>

#include "NetworkMenuPresentation.hpp"
#include "TrayNetworkMenu.hpp"

namespace urnw {

class Tray {
 public:
  explicit Tray(tray_network_menu::Settings settings = tray_network_menu::DefaultSettings());
  ~Tray();

  Tray(const Tray&) = delete;
  Tray& operator=(const Tray&) = delete;

  // The connection as the window reads it: the Connect/Disconnect item
  // follows the session (`sessionUp`, so the label and a press agree), the
  // connected icon means a provider is proven to carry it, and the tooltip
  // names the state in the status row's words.
  // `hasStatus` is false while there is no connection status at all (signed
  // out): the menu then offers neither Connect nor Disconnect
  // (tray_policy::ConnectItemFor).
  void SetState(bool sessionUp, bool proven, const std::string& status, bool hasStatus);
  // The slow-internet indicator (SlowInternet.hpp): while `level` (1 to 4) is
  // above 0 the icon is the tunnel at that level and the tooltip adds `text`
  // ("Slow internet"); 0 and "" for none.
  void SetSlow(int level, const std::string& text);
  // The device clock message (DeviceClock.hpp) on its own lines in the
  // tooltip, under the state's words, while it shows; "" for none.
  void SetDeviceClock(const std::string& text);
  // Which recovery items the menu offers (failsafe_notice::TrayRecovery).
  void SetRecovery(bool forceTunnelOff, bool liftKillSwitch);
  // Whether the menu offers Find a login (sidecar/burner/QuickLogin.hpp).
  void SetFindLogin(bool offers);
  // The signed-in session the menu's network rows belong to, by its auth
  // epoch; nullopt signed out, when the menu shows today's items only. Any
  // change closes an open network menu.
  void SetNetworkMenuSession(std::optional<uint64_t> epoch);
  // The network rows changed (a read landed): while a host has the menu open
  // in the current session they are read again (network_menu), and the host
  // is told to fetch the part that changed; otherwise nothing is read.
  void NetworkMenuChanged();
  // Ends an opening at once: the rows are forgotten, and no click on a row
  // they showed is taken.
  void CloseNetworkMenu();
  // A StatusNotifierWatcher has taken the icon and says a host is registered
  // to draw it, so a click can bring the window back.
  bool Available() const { return registered_ && host_registered_; }

  std::function<void()> on_activate;         // left-click the tray icon
  std::function<void()> on_toggle_connect;   // menu: Connect/Disconnect
  std::function<void()> on_show;             // menu: Show window
  std::function<void()> on_quit;             // menu: Quit
  std::function<void()> on_find_login;       // menu: Find a login
  std::function<void()> on_force_tunnel_off;  // menu: Force the tunnel off (recovery)
  std::function<void()> on_lift_kill_switch;  // menu: Turn off the kill switch
  std::function<void(bool available)> on_availability_change;  // Available() flipped

  // The network rows (NetworkMenuPresentation.hpp; owner, 2026-12-01; sidecar
  // DESIGN-UI.md D1 to D4): this device, the Devices, Listeners and Programs submenus,
  // as Tailscale's menu shows a network, for the session `epoch`. Read when a
  // host opens the menu and at each NetworkMenuChanged while it stays open;
  // an inactive Menu for a session that is no longer the signed-in one.
  // Unset, the menu has no network rows.
  std::function<networkmenu::Menu(uint64_t epoch)> network_menu;
  // A host opened the menu (its AboutToShow or "opened" of the root or of a
  // network submenu), and the opening ended (its "closed", a click, the
  // opening's time running out, or the session ending): the sdk reads the
  // network only while it is open.
  std::function<void()> on_menu_opened;
  std::function<void()> on_menu_closed;
  // Whether the session `epoch` is still the signed-in one; asked at every
  // menu call, and a stale session's rows leave the menu.
  std::function<bool(uint64_t epoch)> network_menu_auth_current;
  // A copy row the host showed was clicked: copy `text`, for the session
  // `epoch`.
  std::function<void(uint64_t epoch, const std::string& text)> on_copy;

  // A displayed link opens a screen in the same session, never a tray action.
  std::function<void(uint64_t epoch, const networkmenu::Link& link)> on_navigate;

  // Read by the D-Bus vtable callbacks (free functions in the .cpp).
  bool sessionUp() const { return session_up_; }
  bool hasStatus() const { return has_status_; }
  bool provenForIcon() const { return proven_; }
  int slowLevelForIcon() const { return slow_level_; }
  const std::string& statusForToolTip() const { return status_; }
  const std::string& slowForToolTip() const { return slow_text_; }
  const std::string& clockForToolTip() const { return clock_text_; }
  guint menuRevision() const { return menu_revision_; }
  bool offersForceTunnelOff() const { return force_tunnel_off_; }
  bool offersLiftKillSwitch() const { return lift_kill_switch_; }

 private:
  struct MenuItem;
  MenuItem BuildMenu() const;
  static void MenuMethod(GDBusConnection*, const gchar* sender, const gchar*, const gchar*,
                         const gchar* method, GVariant* params, GDBusMethodInvocation*, gpointer);
  void CheckNetworkMenu();
  void OpenNetworkMenu(int id, const char* sender);
  // Reads the network rows again while the menu is open in the session.
  void ReadNetworkMenu();
  void StopNetworkMenu(bool allowPendingClick);
  void HandleMenuEvent(int id, const char* event, const char* sender);
  void OnBusAcquired(GDBusConnection* conn);
  // The item has its bus name: register it once a watcher is there too.
  void OnItemNamed();
  void RegisterWithWatcher();
  static void OnRegistered(GObject* source, GAsyncResult* result, gpointer self);
  // Whether the watcher has a host (IsStatusNotifierHostRegistered).
  void ReadHostRegistered();
  static void OnHostRegisteredRead(GObject* source, GAsyncResult* result, gpointer self);
  void OnWatcherAppeared();
  void OnWatcherVanished();
  void SetRegistered(bool registered);
  void SetHostRegistered(bool hostRegistered);
  // Tells on_availability_change when Available() differs from `wasAvailable`.
  void NoteAvailability(bool wasAvailable);
  // Fallback when the well-known name cannot be owned (a Flatpak sandbox):
  // register with the watcher under the connection's UNIQUE name.
  void OnNameLost(GDBusConnection* conn);
  // Bumps the revision and tells the host to fetch the menu again.
  void EmitMenuLayoutUpdated(tray_network_menu::LayoutChanges changes = {true, false, false});
  // Tells the host the icon and the tooltip changed.
  void EmitIconAndToolTip();

  GDBusConnection* conn_ = nullptr;
  guint owner_id_ = 0;
  guint watcher_watch_id_ = 0;
  // the watcher's host signals and its property changes
  guint host_registered_sub_ = 0;
  guint host_unregistered_sub_ = 0;
  guint host_property_sub_ = 0;
  // cancelled on destruction, so a registration reply never reaches a freed tray
  GCancellable* cancellable_ = nullptr;
  bool item_named_ = false;      // service_name_ is ours to register
  bool watcher_present_ = false;  // org.kde.StatusNotifierWatcher has an owner
  bool registered_ = false;       // and it took the icon
  bool host_registered_ = false;  // and a host is there to draw it
  guint sni_reg_ = 0;
  guint menu_reg_ = 0;
  guint menu_revision_ = 1;
  std::string service_name_;  // org.kde.StatusNotifierItem-<pid>-1
  bool session_up_ = false;
  bool find_login_ = false;
  bool has_status_ = false;
  bool proven_ = false;
  std::string status_;
  int slow_level_ = 0;
  std::string slow_text_;
  std::string clock_text_;
  bool force_tunnel_off_ = false;
  bool lift_kill_switch_ = false;
  const tray_network_menu::Settings settings_;
  // the signed-in session's auth epoch; nullopt signed out
  std::optional<uint64_t> network_menu_epoch_;
  tray_network_menu::Rows network_rows_;
  // a host has the menu open (AboutToShow or "opened" on the root or on a
  // network submenu)
  bool network_menu_open_ = false;
  // ...and that opening is the root's, so closing a submenu alone keeps it open
  bool root_menu_open_ = false;
  // the unique bus name of the host that opened it, the only one whose
  // fetches show rows and whose clicks copy
  std::string network_menu_sender_;
  // when the opening, or the click window after its close, ends; 0 for none
  gint64 network_menu_deadline_ = 0;
  guint network_menu_timeout_ = 0;
  guint network_menu_click_timeout_ = 0;

  static const GDBusInterfaceVTable kSniVtable;
  static const GDBusInterfaceVTable kMenuVtable;
};

}  // namespace urnw
