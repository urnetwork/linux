// SPDX-License-Identifier: MPL-2.0
#include "Tray.hpp"

#include <unistd.h>

#include <string>
#include <utility>
#include <vector>

#include "FailsafeNotice.hpp"
#include "I18n.hpp"
#include "RuntimePaths.hpp"
#include "TrayPolicy.hpp"

// Where the tray art is installed (meson passes the configured package data
// dir); the ladder in RuntimePaths.hpp prefixes $APPDIR inside an AppImage
// and falls back to the build tree.
#ifndef UR_PKGDATADIR
#define UR_PKGDATADIR "/usr/share/urnetwork"
#endif

namespace urnw {
namespace {

// Resolved once: the directory holding urnetwork-tray-*.png, handed to the
// SNI host as IconThemePath so it can resolve our bare IconName. Empty when
// the art is missing, which is the correct signal to the host ("use the
// theme") rather than a broken path.
const std::string& TrayIconThemePath() {
  static const std::string path = ResolveRuntimePath(UR_PKGDATADIR "/icons",
                                                     G_FILE_TEST_IS_DIR, "assets");
  return path;
}

// The desktop's tray, which takes the icon (RegisterStatusNotifierItem).
constexpr const char* kWatcherName = "org.kde.StatusNotifierWatcher";
constexpr const char* kWatcherPath = "/StatusNotifierWatcher";
// Whether a host is there to draw the icons the watcher took.
constexpr const char* kHostRegisteredProperty = "IsStatusNotifierHostRegistered";

// ---- interface definitions ------------------------------------------------

constexpr const char* kSniXml = R"XML(
<node>
  <interface name="org.kde.StatusNotifierItem">
    <property name="Category" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Title" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="IconName" type="s" access="read"/>
    <property name="IconThemePath" type="s" access="read"/>
    <property name="Menu" type="o" access="read"/>
    <property name="ItemIsMenu" type="b" access="read"/>
    <property name="ToolTip" type="(sa(iiay)ss)" access="read"/>
    <method name="Activate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="SecondaryActivate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="Scroll"><arg name="delta" type="i" direction="in"/><arg name="orientation" type="s" direction="in"/></method>
    <signal name="NewIcon"/>
    <signal name="NewToolTip"/>
    <signal name="NewStatus"><arg name="status" type="s"/></signal>
  </interface>
</node>)XML";

// Hosts read this in two ways. KDE takes the items from GetLayout and sends a
// click as Event. The hosts that draw it with libdbusmenu (Linux Mint, Xfce,
// MATE) never show an item GetGroupProperties does not answer for, and send
// the clicks on a menu of Version 3 as EventGroup.
constexpr const char* kMenuXml = R"XML(
<node>
  <interface name="com.canonical.dbusmenu">
    <property name="Version" type="u" access="read"/>
    <property name="Status" type="s" access="read"/>
    <method name="GetLayout">
      <arg name="parentId" type="i" direction="in"/>
      <arg name="recursionDepth" type="i" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="revision" type="u" direction="out"/>
      <arg name="layout" type="(ia{sv}av)" direction="out"/>
    </method>
    <method name="GetGroupProperties">
      <arg name="ids" type="ai" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="properties" type="a(ia{sv})" direction="out"/>
    </method>
    <method name="Event">
      <arg name="id" type="i" direction="in"/>
      <arg name="eventId" type="s" direction="in"/>
      <arg name="data" type="v" direction="in"/>
      <arg name="timestamp" type="u" direction="in"/>
    </method>
    <method name="EventGroup">
      <arg name="events" type="a(isvu)" direction="in"/>
      <arg name="idErrors" type="ai" direction="out"/>
    </method>
    <method name="AboutToShow">
      <arg name="id" type="i" direction="in"/>
      <arg name="needUpdate" type="b" direction="out"/>
    </method>
    <method name="AboutToShowGroup">
      <arg name="ids" type="ai" direction="in"/>
      <arg name="updatesNeeded" type="ai" direction="out"/>
      <arg name="idErrors" type="ai" direction="out"/>
    </method>
    <signal name="LayoutUpdated"><arg name="revision" type="u"/><arg name="parent" type="i"/></signal>
  </interface>
</node>)XML";

// Menu item ids (0 is the root).
enum : int {
  kIdConnect = 1,
  kIdSep = 2,
  kIdShow = 3,
  kIdQuit = 4,
  kIdRecoverySep = 5,
  kIdForceTunnelOff = 6,
  kIdLiftKillSwitch = 7,
  kIdNetworkSep = 8,
  // the network submenus (NetworkMenuPresentation.hpp)
  kIdDevices = 9,
  kIdListeners = 10,
  // The network rows, each list's from its first id, at most kNetworkRowRange
  // of them: a row's id less its list's first is its place in the list.
  kIdTopFirst = 1000,
  kIdDevicesFirst = 2000,
  kIdListenersFirst = 3000,
  kNetworkRowRange = 1000,
};

std::string ConnectLabel(bool connected) {
  return connected ? T_("disconnect", "Disconnect") : T_("connect", "Connect");
}

// The connect item as the menu offers it now (tray_policy::ConnectItemFor).
tray_policy::ConnectItem ConnectItemOf(const Tray& tray) {
  return tray_policy::ConnectItemFor(tray.hasStatus(), tray.sessionUp());
}

// One item of the menu the host draws, with its submenu's items.
struct MenuItem {
  int id = 0;
  std::string label;
  bool separator = false;
  bool enabled = true;
  // a submenu, whose items are `children`; the root is one
  bool submenu = false;
  std::vector<MenuItem> children;
};

MenuItem BuildItem(int id, const std::string& label, bool separator) {
  MenuItem item;
  item.id = id;
  item.label = label;
  item.separator = separator;
  return item;
}

// A network row's label as an item shows it. The names are other devices'
// words: a control character is dropped, and an underscore is doubled, so it
// shows rather than marking the next letter as the item's access key.
std::string NetworkRowLabel(const std::string& text) {
  std::string label;
  for (const char c : text) {
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) continue;
    if (c == '_') label += '_';
    label += c;
  }
  return label;
}

// The network rows as items, from `firstId`, at most kNetworkRowRange of them.
// A label does nothing, so it is drawn disabled.
std::vector<MenuItem> NetworkRowItems(const std::vector<networkmenu::Row>& rows, int firstId) {
  std::vector<MenuItem> items;
  for (size_t i = 0; i < rows.size() && i < static_cast<size_t>(kNetworkRowRange); ++i) {
    const networkmenu::Row& row = rows[i];
    MenuItem item = BuildItem(firstId + static_cast<int>(i), NetworkRowLabel(row.label),
                             row.kind == networkmenu::RowKind::Separator);
    item.enabled = row.kind != networkmenu::RowKind::Label;
    items.push_back(std::move(item));
  }
  return items;
}

// The network row an item id names in the rows served last, or null.
const networkmenu::Row* NetworkRowOf(const networkmenu::Menu& menu, int id) {
  const auto in = [id](const std::vector<networkmenu::Row>& rows, int firstId) -> const networkmenu::Row* {
    if (id < firstId || firstId + kNetworkRowRange <= id) return nullptr;
    const size_t i = static_cast<size_t>(id - firstId);
    return i < rows.size() ? &rows[i] : nullptr;
  };
  if (const networkmenu::Row* row = in(menu.top, kIdTopFirst)) return row;
  if (const networkmenu::Row* row = in(menu.devices, kIdDevicesFirst)) return row;
  return in(menu.listeners, kIdListenersFirst);
}

// This device, the Devices and Listeners submenus (owner, 2026-12-01): a quick
// look at the network, as Tailscale's menu has it.
void AppendNetworkItems(MenuItem& root, const networkmenu::Menu& network) {
  if (network.active) {
    root.children.push_back(BuildItem(kIdNetworkSep, "", true));
    for (MenuItem& item : NetworkRowItems(network.top, kIdTopFirst)) root.children.push_back(std::move(item));
    MenuItem devices = BuildItem(kIdDevices, NetworkRowLabel(network.devicesTitle), false);
    devices.submenu = true;
    devices.children = NetworkRowItems(network.devices, kIdDevicesFirst);
    root.children.push_back(std::move(devices));
    if (network.showsListeners) {
      MenuItem listeners = BuildItem(kIdListeners, NetworkRowLabel(network.listenersTitle), false);
      listeners.submenu = true;
      listeners.children = NetworkRowItems(network.listeners, kIdListenersFirst);
      root.children.push_back(std::move(listeners));
    }
  }
}

// The whole menu as it is now, with the network rows served last.
MenuItem BuildMenu(const Tray& tray) {
  MenuItem root;
  root.submenu = true;
  // no status, no connection to start or end: no item (apple e46555b7)
  if (ConnectItemOf(tray) != tray_policy::ConnectItem::None) {
    root.children.push_back(BuildItem(kIdConnect, ConnectLabel(tray.sessionUp()), false));
  }
  AppendNetworkItems(root, tray.servedNetworkMenu());
  // The recovery items, apart from the everyday ones so they read as
  // recovery, and only while each is the answer to something.
  if (tray.offersForceTunnelOff() || tray.offersLiftKillSwitch()) {
    root.children.push_back(BuildItem(kIdRecoverySep, "", true));
  }
  if (tray.offersForceTunnelOff()) {
    const failsafe_notice::Copy copy = failsafe_notice::TrayRecovery::ForceTunnelOffCopy();
    root.children.push_back(BuildItem(kIdForceTunnelOff, T_(copy.key, copy.english), false));
  }
  if (tray.offersLiftKillSwitch()) {
    const failsafe_notice::Copy copy = failsafe_notice::TrayRecovery::LiftKillSwitchCopy();
    root.children.push_back(BuildItem(kIdLiftKillSwitch, T_(copy.key, copy.english), false));
  }
  root.children.push_back(BuildItem(kIdSep, "", true));
  root.children.push_back(BuildItem(kIdShow, T_("show_urnetwork", "Show URnetwork"), false));
  root.children.push_back(BuildItem(kIdQuit, T_("quit", "Quit"), false));
  return root;
}

// The item with `id` in the menu, or null.
const MenuItem* FindItem(const MenuItem& item, int id) {
  if (item.id == id) return &item;
  for (const MenuItem& child : item.children) {
    if (const MenuItem* found = FindItem(child, id)) return found;
  }
  return nullptr;
}

// An item's properties as dbusmenu's a{sv}.
GVariant* SerializeProperties(const MenuItem& item) {
  GVariantBuilder props;
  g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
  if (item.separator) {
    g_variant_builder_add(&props, "{sv}", "type", g_variant_new_string("separator"));
  } else if (item.id != 0) {
    g_variant_builder_add(&props, "{sv}", "label", g_variant_new_string(item.label.c_str()));
    g_variant_builder_add(&props, "{sv}", "enabled", g_variant_new_boolean(item.enabled));
    g_variant_builder_add(&props, "{sv}", "visible", g_variant_new_boolean(TRUE));
  }
  if (item.submenu) {
    g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));
  }
  return g_variant_builder_end(&props);
}

// An item as dbusmenu's (ia{sv}av), its submenu's items to `depth` levels
// (-1 for all of them).
GVariant* SerializeItem(const MenuItem& item, int depth) {
  GVariantBuilder children;
  g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
  if (depth != 0) {
    for (const MenuItem& child : item.children) {
      g_variant_builder_add(&children, "v", SerializeItem(child, depth < 0 ? -1 : depth - 1));
    }
  }
  return g_variant_new("(i@a{sv}@av)", item.id, SerializeProperties(item),
                       g_variant_builder_end(&children));
}

// `item` and every item below it as (ia{sv}) into `groups`.
void AddGroupProperties(const MenuItem& item, GVariantBuilder* groups) {
  g_variant_builder_add(groups, "(i@a{sv})", item.id, SerializeProperties(item));
  for (const MenuItem& child : item.children) AddGroupProperties(child, groups);
}

}  // namespace

// ---- SNI vtable -----------------------------------------------------------

static void SniMethod(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                      const gchar* method, GVariant*, GDBusMethodInvocation* inv, gpointer user) {
  auto* self = static_cast<Tray*>(user);
  if (g_strcmp0(method, "Activate") == 0 || g_strcmp0(method, "SecondaryActivate") == 0) {
    if (self->on_activate) self->on_activate();
  }
  g_dbus_method_invocation_return_value(inv, nullptr);
}

static GVariant* SniGetProp(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                            const gchar* prop, GError**, gpointer user) {
  auto* self = static_cast<Tray*>(user);
  if (g_strcmp0(prop, "Category") == 0) return g_variant_new_string("ApplicationStatus");
  if (g_strcmp0(prop, "Id") == 0) return g_variant_new_string("urnetwork");
  // Title is the product name (the store never translates it), not UI copy.
  if (g_strcmp0(prop, "Title") == 0) return g_variant_new_string("URnetwork");
  if (g_strcmp0(prop, "Status") == 0) return g_variant_new_string("Active");
  // the slow-internet tunnel while the connection is slow, else connected or not
  if (g_strcmp0(prop, "IconName") == 0) {
    return g_variant_new_string(
        tray_policy::IconNameFor(self->provenForIcon(), self->slowLevelForIcon()).c_str());
  }
  // Where our tray PNGs actually live. IconName above is a bare name, so
  // without this the host can only resolve it from the icon THEME -- and our
  // art is installed to <pkgdatadir>/icons, not into hicolor, so the tray
  // silently falls back to a missing-image icon. The path must be resolved at
  // runtime for the same reason the catalogs are ($APPDIR relocation;
  // APPIMAGE.md §3b, the icon-staging item on §9's fix list).
  if (g_strcmp0(prop, "IconThemePath") == 0) {
    return g_variant_new_string(TrayIconThemePath().c_str());
  }
  if (g_strcmp0(prop, "Menu") == 0) return g_variant_new_object_path("/MenuBar");
  if (g_strcmp0(prop, "ItemIsMenu") == 0) return g_variant_new_boolean(FALSE);
  // (icon name, icon pixmaps, title, text): the product and the state's words,
  // with the slow line after them while there is one
  if (g_strcmp0(prop, "ToolTip") == 0) {
    GVariant* noPixmaps = g_variant_new_array(G_VARIANT_TYPE("(iiay)"), nullptr, 0);
    const std::string text = tray_policy::WithClockLine(
        tray_policy::ToolTipFor(self->statusForToolTip(), self->slowForToolTip()),
        self->clockForToolTip());
    return g_variant_new("(s@a(iiay)ss)", "", noPixmaps, "URnetwork", text.c_str());
  }
  return nullptr;
}

// ---- dbusmenu vtable ------------------------------------------------------

// One event of the host's: a click, or the menu opening or closing.
static void HandleMenuEvent(Tray* self, gint id, const gchar* eventId) {
  if (g_strcmp0(eventId, "clicked") == 0) {
    // a click on a menu fetched before the item was withdrawn does nothing
    if (id == kIdConnect && ConnectItemOf(*self) != tray_policy::ConnectItem::None &&
        self->on_toggle_connect) {
      self->on_toggle_connect();
    } else if (id == kIdShow && self->on_show) self->on_show();
    else if (id == kIdQuit && self->on_quit) self->on_quit();
    // A network row: copy its text, or open the window ("Review in app").
    if (const networkmenu::Row* row = NetworkRowOf(self->servedNetworkMenu(), id)) {
      if (row->kind == networkmenu::RowKind::Copy && self->on_copy) self->on_copy(row->copyText);
      if (row->kind == networkmenu::RowKind::OpenApp && self->on_show) self->on_show();
    }
    // A click on a menu the host fetched before the item was withdrawn does
    // nothing: forcing the tunnel off must never reach a session the window
    // has since taken up.
    if (id == kIdForceTunnelOff && self->offersForceTunnelOff() && self->on_force_tunnel_off) {
      self->on_force_tunnel_off();
    }
    if (id == kIdLiftKillSwitch && self->offersLiftKillSwitch() && self->on_lift_kill_switch) {
      self->on_lift_kill_switch();
    }
  }
  // The menu opened or closed, where the host says so; a click closes it.
  // The sdk reads the network's devices only while it is open.
  if (id == 0 && g_strcmp0(eventId, "opened") == 0 && self->on_menu_opened) {
    self->on_menu_opened();
  } else if ((g_strcmp0(eventId, "clicked") == 0 || (id == 0 && g_strcmp0(eventId, "closed") == 0)) &&
             self->on_menu_closed) {
    self->on_menu_closed();
  }
}

// The root is about to show: the menu opens. Its layout is built when the host
// fetches it, and a read that lands while it shows sends LayoutUpdated
// (NetworkMenuChanged), so there is never an update to report.
static void HandleAboutToShow(Tray* self, gint id) {
  if (id == 0 && self->on_menu_opened) self->on_menu_opened();
}

static void MenuMethod(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                       const gchar* method, GVariant* params, GDBusMethodInvocation* inv,
                       gpointer user) {
  auto* self = static_cast<Tray*>(user);
  if (g_strcmp0(method, "GetLayout") == 0) {
    gint parentId = 0;
    gint recursionDepth = -1;
    g_variant_get(params, "(ii@as)", &parentId, &recursionDepth, nullptr);
    // The rows served are kept, so a click names the row the host drew.
    self->ServeNetworkMenu(self->network_menu ? self->network_menu() : networkmenu::Menu{});
    const MenuItem root = BuildMenu(*self);
    // the item asked for with its submenu, or the whole menu for an item
    // that is gone since the host last fetched it
    const MenuItem* item = FindItem(root, parentId);
    if (!item) item = &root;
    g_dbus_method_invocation_return_value(
        inv, g_variant_new("(u@(ia{sv}av))", self->menuRevision(), SerializeItem(*item, recursionDepth)));
    return;
  }
  if (g_strcmp0(method, "Event") == 0) {
    gint id = 0;
    const gchar* eventId = nullptr;
    GVariant* data = nullptr;
    guint32 ts = 0;
    g_variant_get(params, "(i&svu)", &id, &eventId, &data, &ts);
    HandleMenuEvent(self, id, eventId);
    if (data) g_variant_unref(data);
    g_dbus_method_invocation_return_value(inv, nullptr);
    return;
  }
  if (g_strcmp0(method, "EventGroup") == 0) {
    GVariantBuilder unknown;
    g_variant_builder_init(&unknown, G_VARIANT_TYPE("ai"));
    const MenuItem root = BuildMenu(*self);
    GVariantIter* events = nullptr;
    g_variant_get(params, "(a(isvu))", &events);
    gint id = 0;
    const gchar* eventId = nullptr;
    GVariant* data = nullptr;
    guint32 ts = 0;
    while (g_variant_iter_loop(events, "(i&svu)", &id, &eventId, &data, &ts)) {
      if (FindItem(root, id)) {
        HandleMenuEvent(self, id, eventId);
      } else {
        g_variant_builder_add(&unknown, "i", id);
      }
    }
    g_variant_iter_free(events);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(ai)", &unknown));
    return;
  }
  if (g_strcmp0(method, "AboutToShow") == 0) {
    gint id = -1;
    g_variant_get(params, "(i)", &id);
    HandleAboutToShow(self, id);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(b)", FALSE));
    return;
  }
  if (g_strcmp0(method, "AboutToShowGroup") == 0) {
    GVariantIter* ids = nullptr;
    g_variant_get(params, "(ai)", &ids);
    gint id = -1;
    while (g_variant_iter_loop(ids, "i", &id)) HandleAboutToShow(self, id);
    g_variant_iter_free(ids);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(aiai)", nullptr, nullptr));
    return;
  }
  if (g_strcmp0(method, "GetGroupProperties") == 0) {
    // The items asked for, or all of them for no ids. An item gone since the
    // host's layout is left out. Every property is sent, whichever are named:
    // an item has at most three.
    const MenuItem root = BuildMenu(*self);
    GVariantBuilder groups;
    g_variant_builder_init(&groups, G_VARIANT_TYPE("a(ia{sv})"));
    GVariantIter* ids = nullptr;
    g_variant_get(params, "(ai@as)", &ids, nullptr);
    if (g_variant_iter_n_children(ids) == 0) AddGroupProperties(root, &groups);
    gint id = 0;
    while (g_variant_iter_loop(ids, "i", &id)) {
      if (const MenuItem* item = FindItem(root, id)) {
        g_variant_builder_add(&groups, "(i@a{sv})", id, SerializeProperties(*item));
      }
    }
    g_variant_iter_free(ids);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(a(ia{sv}))", &groups));
    return;
  }
  g_dbus_method_invocation_return_value(inv, nullptr);
}

static GVariant* MenuGetProp(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                             const gchar* prop, GError**, gpointer) {
  if (g_strcmp0(prop, "Version") == 0) return g_variant_new_uint32(3);
  if (g_strcmp0(prop, "Status") == 0) return g_variant_new_string("normal");
  return nullptr;
}

const GDBusInterfaceVTable Tray::kSniVtable = {SniMethod, SniGetProp, nullptr, {nullptr}};
const GDBusInterfaceVTable Tray::kMenuVtable = {MenuMethod, MenuGetProp, nullptr, {nullptr}};

// ---- lifecycle ------------------------------------------------------------

Tray::Tray() {
  cancellable_ = g_cancellable_new();
  service_name_ = "org.kde.StatusNotifierItem-" + std::to_string(::getpid()) + "-1";
  owner_id_ = g_bus_own_name(
      G_BUS_TYPE_SESSION, service_name_.c_str(), G_BUS_NAME_OWNER_FLAGS_NONE,
      +[](GDBusConnection* c, const gchar*, gpointer u) { static_cast<Tray*>(u)->OnBusAcquired(c); },
      +[](GDBusConnection*, const gchar*, gpointer u) { static_cast<Tray*>(u)->OnItemNamed(); },
      +[](GDBusConnection* c, const gchar*, gpointer u) { static_cast<Tray*>(u)->OnNameLost(c); },
      this, nullptr);
  // The watcher is the desktop's tray: it can come after the app (a session's
  // tray host starts late) and come back (a restarted plasmashell or
  // gnome-shell), and every new owner has to be told about the icon again.
  watcher_watch_id_ = g_bus_watch_name(
      G_BUS_TYPE_SESSION, kWatcherName, G_BUS_NAME_WATCHER_FLAGS_NONE,
      +[](GDBusConnection*, const gchar*, const gchar*, gpointer u) {
        static_cast<Tray*>(u)->OnWatcherAppeared();
      },
      +[](GDBusConnection*, const gchar*, gpointer u) {
        static_cast<Tray*>(u)->OnWatcherVanished();
      },
      this, nullptr);
}

void Tray::OnBusAcquired(GDBusConnection* conn) {
  conn_ = conn;
  GError* err = nullptr;
  if (GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kSniXml, &err)) {
    sni_reg_ = g_dbus_connection_register_object(conn, "/StatusNotifierItem", info->interfaces[0],
                                                 &kSniVtable, this, nullptr, nullptr);
    g_dbus_node_info_unref(info);
  }
  g_clear_error(&err);
  if (GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kMenuXml, &err)) {
    menu_reg_ = g_dbus_connection_register_object(conn, "/MenuBar", info->interfaces[0],
                                                  &kMenuVtable, this, nullptr, nullptr);
    g_dbus_node_info_unref(info);
  }
  g_clear_error(&err);
  // A host that comes or goes behind a watcher that stays: the spec's
  // StatusNotifierHostRegistered, KDE's StatusNotifierHostUnregistered, and
  // the property's change where the watcher announces it. Each is answered
  // by reading the property again.
  const auto onHostSignal = +[](GDBusConnection*, const gchar*, const gchar*, const gchar*,
                                const gchar*, GVariant*, gpointer u) {
    static_cast<Tray*>(u)->ReadHostRegistered();
  };
  host_registered_sub_ = g_dbus_connection_signal_subscribe(
      conn, kWatcherName, kWatcherName, "StatusNotifierHostRegistered", kWatcherPath, nullptr,
      G_DBUS_SIGNAL_FLAGS_NONE, onHostSignal, this, nullptr);
  host_unregistered_sub_ = g_dbus_connection_signal_subscribe(
      conn, kWatcherName, kWatcherName, "StatusNotifierHostUnregistered", kWatcherPath, nullptr,
      G_DBUS_SIGNAL_FLAGS_NONE, onHostSignal, this, nullptr);
  host_property_sub_ = g_dbus_connection_signal_subscribe(
      conn, kWatcherName, "org.freedesktop.DBus.Properties", "PropertiesChanged", kWatcherPath,
      kWatcherName, G_DBUS_SIGNAL_FLAGS_NONE, onHostSignal, this, nullptr);
}

// The well-known name could not be owned. Inside a Flatpak that is not a
// failure, it is the rule: the sandbox's D-Bus policy can only grant a dotted
// subtree (`org.foo.*`), and the SNI item name is HYPHENATED
// (org.kde.StatusNotifierItem-<pid>-<id>), so no --own-name can ever match it.
// The StatusNotifierItem spec allows the registered service to be either a
// well-known name or the connection's unique name, and a unique name needs no
// ownership at all — so registering under it is what gets a sandboxed build a
// tray icon instead of none. A null connection means there is no session bus,
// which really is "run without a tray".
void Tray::OnNameLost(GDBusConnection* conn) {
  if (!conn) return;
  if (!conn_) OnBusAcquired(conn);
  const char* unique = g_dbus_connection_get_unique_name(conn);
  if (!unique) return;
  service_name_ = unique;
  OnItemNamed();
}

void Tray::OnItemNamed() {
  item_named_ = true;
  RegisterWithWatcher();
}

// Registered once the item has its name and a watcher is there, whichever
// comes last; the reply says whether the icon is on a tray.
void Tray::RegisterWithWatcher() {
  if (!conn_ || !item_named_ || !watcher_present_) return;
  g_dbus_connection_call(conn_, kWatcherName, kWatcherPath, kWatcherName,
                         "RegisterStatusNotifierItem",
                         g_variant_new("(s)", service_name_.c_str()), nullptr,
                         G_DBUS_CALL_FLAGS_NONE, -1, cancellable_, &Tray::OnRegistered, this);
}

void Tray::OnRegistered(GObject* source, GAsyncResult* result, gpointer self) {
  GError* error = nullptr;
  if (GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error)) {
    g_variant_unref(reply);
  }
  // cancelled: the tray is being destroyed, and `self` with it
  if (error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
    g_error_free(error);
    return;
  }
  auto* tray = static_cast<Tray*>(self);
  if (error) {
    g_warning("tray: the StatusNotifierWatcher refused the icon: %s", error->message);
    g_error_free(error);
    tray->SetRegistered(false);
    return;
  }
  // a reply from a watcher that has gone since says nothing about the tray
  if (!tray->watcher_present_) return;
  tray->SetRegistered(true);
  tray->ReadHostRegistered();
}

// A watcher can run with no host to draw what it took: KDE's lives in kded,
// so it stays while the panel's tray is removed or plasmashell is down.
void Tray::ReadHostRegistered() {
  if (!conn_ || !watcher_present_) return;
  g_dbus_connection_call(conn_, kWatcherName, kWatcherPath, "org.freedesktop.DBus.Properties",
                         "Get", g_variant_new("(ss)", kWatcherName, kHostRegisteredProperty),
                         G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, -1, cancellable_,
                         &Tray::OnHostRegisteredRead, this);
}

void Tray::OnHostRegisteredRead(GObject* source, GAsyncResult* result, gpointer self) {
  GError* error = nullptr;
  GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
  // cancelled: the tray is being destroyed, and `self` with it
  if (error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
    g_error_free(error);
    return;
  }
  auto* tray = static_cast<Tray*>(self);
  bool hostRegistered = false;
  if (reply) {
    GVariant* value = nullptr;
    g_variant_get(reply, "(v)", &value);
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_BOOLEAN)) {
      hostRegistered = g_variant_get_boolean(value);
    }
    g_variant_unref(value);
    g_variant_unref(reply);
  } else {
    // no answer is no host: the window must not hide to an icon nobody draws
    g_warning("tray: could not read whether a tray host is registered: %s", error->message);
    g_error_free(error);
  }
  if (!tray->watcher_present_) return;
  tray->SetHostRegistered(hostRegistered);
}

void Tray::OnWatcherAppeared() {
  watcher_present_ = true;
  RegisterWithWatcher();
}

void Tray::OnWatcherVanished() {
  g_message("tray: no StatusNotifierWatcher on the session bus");
  watcher_present_ = false;
  SetRegistered(false);
  SetHostRegistered(false);
}

void Tray::SetRegistered(bool registered) {
  if (registered == registered_) return;
  const bool wasAvailable = Available();
  registered_ = registered;
  g_message("tray: the watcher %s the icon", registered ? "took" : "does not hold");
  NoteAvailability(wasAvailable);
}

void Tray::SetHostRegistered(bool hostRegistered) {
  if (hostRegistered == host_registered_) return;
  const bool wasAvailable = Available();
  host_registered_ = hostRegistered;
  g_message("tray: %s", hostRegistered ? "a tray host draws the icons"
                                       : "no tray host draws the icons");
  NoteAvailability(wasAvailable);
}

void Tray::NoteAvailability(bool wasAvailable) {
  const bool available = Available();
  if (available == wasAvailable) return;
  g_message("tray: the icon is %s the tray", available ? "on" : "off");
  if (on_availability_change) on_availability_change(available);
}

void Tray::SetState(bool sessionUp, bool proven, const std::string& status, bool hasStatus) {
  session_up_ = sessionUp;
  has_status_ = hasStatus;
  proven_ = proven;
  status_ = status;
  if (!conn_) return;
  // Tell the host the icon and the tooltip changed, and bump the menu so
  // "Connect"/"Disconnect" refreshes.
  EmitIconAndToolTip();
  EmitMenuLayoutUpdated();
}

void Tray::SetSlow(int level, const std::string& text) {
  if (level == slow_level_ && text == slow_text_) return;
  slow_level_ = level;
  slow_text_ = text;
  // the menu does not change: only the icon and the tooltip
  EmitIconAndToolTip();
}

void Tray::SetDeviceClock(const std::string& text) {
  if (text == clock_text_) return;
  clock_text_ = text;
  // the tooltip alone changes
  EmitIconAndToolTip();
}

void Tray::EmitIconAndToolTip() {
  if (!conn_) return;
  g_dbus_connection_emit_signal(conn_, nullptr, "/StatusNotifierItem",
                                "org.kde.StatusNotifierItem", "NewIcon", nullptr, nullptr);
  g_dbus_connection_emit_signal(conn_, nullptr, "/StatusNotifierItem",
                                "org.kde.StatusNotifierItem", "NewToolTip", nullptr, nullptr);
}

void Tray::SetRecovery(bool forceTunnelOff, bool liftKillSwitch) {
  if (forceTunnelOff == force_tunnel_off_ && liftKillSwitch == lift_kill_switch_) return;
  force_tunnel_off_ = forceTunnelOff;
  lift_kill_switch_ = liftKillSwitch;
  EmitMenuLayoutUpdated();
}

void Tray::EmitMenuLayoutUpdated() {
  menu_revision_++;
  if (!conn_) return;
  g_dbus_connection_emit_signal(conn_, nullptr, "/MenuBar", "com.canonical.dbusmenu",
                                "LayoutUpdated", g_variant_new("(ui)", menu_revision_, 0), nullptr);
}

Tray::~Tray() {
  g_cancellable_cancel(cancellable_);
  if (watcher_watch_id_) g_bus_unwatch_name(watcher_watch_id_);
  for (guint sub : {host_registered_sub_, host_unregistered_sub_, host_property_sub_}) {
    if (conn_ && sub) g_dbus_connection_signal_unsubscribe(conn_, sub);
  }
  if (conn_ && sni_reg_) g_dbus_connection_unregister_object(conn_, sni_reg_);
  if (conn_ && menu_reg_) g_dbus_connection_unregister_object(conn_, menu_reg_);
  if (owner_id_) g_bus_unown_name(owner_id_);
  g_object_unref(cancellable_);
}

}  // namespace urnw
