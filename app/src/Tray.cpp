// SPDX-License-Identifier: MPL-2.0
#include "Tray.hpp"

#include <unistd.h>

#include <algorithm>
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
  // the network submenus (NetworkMenuPresentation.hpp)
  kIdDevices = 8,
  kIdConnectionStatus = 9,
  kIdListeners = 10,
  kIdNetworkSep = 11,
  // Devices' one row until a host opens the menu
  kIdDevicesState = 12,
  kIdPrograms = 13,
  kIdFindLogin = 14,
  // The network rows take ids from tray_network_menu::Row::kFirstId (100) up,
  // each kept while its row reads the same.
};

std::string ConnectLabel(bool connected) {
  return connected ? T_("disconnect", "Disconnect") : T_("connect", "Connect");
}

// The connect item as the menu offers it now (tray_policy::ConnectItemFor).
tray_policy::ConnectItem ConnectItemOf(const Tray& tray) {
  return tray_policy::ConnectItemFor(tray.hasStatus(), tray.sessionUp());
}

bool Wants(GVariant* filter, const char* property) {
  if (g_variant_n_children(filter) == 0) return true;
  GVariantIter names;
  g_variant_iter_init(&names, filter);
  const gchar* name;
  while (g_variant_iter_next(&names, "&s", &name)) {
    if (g_str_equal(name, property)) return true;
  }
  return false;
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

struct Tray::MenuItem {
  enum class Kind { Action, Disabled, Separator, Submenu };

  MenuItem(int id, Kind kind, std::string label = {})
      : id(id), kind(kind), label(std::move(label)) {}

  const MenuItem* Find(int wanted) const {
    if (id == wanted) return this;
    for (const auto& child : children) {
      if (const MenuItem* match = child.Find(wanted)) return match;
    }
    return nullptr;
  }

  GVariant* Properties(GVariant* filter, tray_network_menu::Rows* displayed) const {
    GVariantBuilder props;
    g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
    if (kind == Kind::Separator) {
      if (Wants(filter, "type")) {
        g_variant_builder_add(&props, "{sv}", "type", g_variant_new_string("separator"));
      }
    } else if (id != 0) {
      if (Wants(filter, "label")) {
        const std::string escaped = tray_network_menu::EscapeMnemonics(label);
        gchar* valid = g_utf8_make_valid(escaped.data(), escaped.size());
        g_variant_builder_add(&props, "{sv}", "label", g_variant_new_take_string(valid));
        if (displayed) displayed->NoteDisplayed(id);
      }
      if (Wants(filter, "enabled")) {
        g_variant_builder_add(&props, "{sv}", "enabled", g_variant_new_boolean(kind != Kind::Disabled));
      }
      if (Wants(filter, "visible")) {
        g_variant_builder_add(&props, "{sv}", "visible", g_variant_new_boolean(TRUE));
      }
    }
    if (kind == Kind::Submenu && Wants(filter, "children-display")) {
      g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));
    }
    return g_variant_builder_end(&props);
  }

  GVariant* Layout(int depth, GVariant* filter, tray_network_menu::Rows* displayed) const {
    GVariantBuilder items;
    g_variant_builder_init(&items, G_VARIANT_TYPE("av"));
    if (depth != 0) {
      for (const auto& child : children) {
        g_variant_builder_add(&items, "v", child.Layout(depth < 0 ? -1 : depth - 1, filter, displayed));
      }
    }
    return g_variant_new("(i@a{sv}@av)", id, Properties(filter, displayed),
                         g_variant_builder_end(&items));
  }

  void AddGroupProperties(GVariantBuilder& result, GVariant* filter,
                          tray_network_menu::Rows* displayed, bool recurse) const {
    g_variant_builder_add(&result, "(i@a{sv})", id, Properties(filter, displayed));
    if (recurse) {
      for (const auto& child : children) child.AddGroupProperties(result, filter, displayed, true);
    }
  }

  int id;
  Kind kind;
  std::string label;
  std::vector<MenuItem> children;
};

Tray::MenuItem Tray::BuildMenu() const {
  using Kind = MenuItem::Kind;
  using networkmenu::RowKind;
  MenuItem root(0, Kind::Submenu);
  auto& items = root.children;
  // A network row as an item: a label does nothing, so it is drawn disabled,
  // and so is a row with nothing to do.
  const auto rowItem = [](const tray_network_menu::Row& row) {
    switch (row.kind) {
      case RowKind::Separator:
        return MenuItem(row.id, Kind::Separator);
      case RowKind::Copy:
        return MenuItem(row.id, row.Copyable() ? Kind::Action : Kind::Disabled, row.label);
      case RowKind::OpenApp:
        return MenuItem(row.id, row.OpensApp() ? Kind::Action : Kind::Disabled, row.label);
      case RowKind::Label:
        break;
    }
    return MenuItem(row.id, Kind::Disabled, row.label);
  };
  // D1 (sidecar DESIGN-UI.md): today's status row, then the network (this
  // device, the Devices, Listeners and Programs submenus; owner, 2026-12-01), then
  // today's actions. Signed out, today's items only. Until a host opens the
  // menu, Devices reads Loading and nothing of the network is shown.
  const bool network = network_menu_epoch_ && network_menu;
  if (network) {
    if (hasStatus() && !status_.empty()) {
      items.emplace_back(kIdConnectionStatus, Kind::Disabled, status_);
    }
    if (network_menu_open_ && network_rows_.active()) {
      for (const auto& row : network_rows_.top()) items.push_back(rowItem(row));
      items.emplace_back(kIdDevices, Kind::Submenu, network_rows_.devicesTitle());
      for (const auto& row : network_rows_.devices()) items.back().children.push_back(rowItem(row));
      if (network_rows_.showsListeners()) {
        items.emplace_back(kIdListeners, Kind::Submenu, network_rows_.listenersTitle());
        for (const auto& row : network_rows_.listeners()) items.back().children.push_back(rowItem(row));
      }
      if (network_rows_.showsPrograms()) {
        items.emplace_back(kIdPrograms, Kind::Submenu, network_rows_.programsTitle());
        for (const auto& row : network_rows_.programs()) items.back().children.push_back(rowItem(row));
      }
      for (const auto& row : network_rows_.leftOpen()) items.push_back(rowItem(row));
    } else {
      items.emplace_back(kIdDevices, Kind::Submenu, T_("devices", "Devices"));
      items.back().children.emplace_back(kIdDevicesState, Kind::Disabled, T_("loading", "Loading..."));
    }
  }
  // No status means no connection to start or end (apple e46555b7).
  if (ConnectItemOf(*this) != tray_policy::ConnectItem::None) {
    // the network rows stand apart from the actions
    if (network) items.emplace_back(kIdNetworkSep, Kind::Separator);
    items.emplace_back(kIdConnect, Kind::Action, ConnectLabel(sessionUp()));
  }
  if (offersForceTunnelOff() || offersLiftKillSwitch()) {
    items.emplace_back(kIdRecoverySep, Kind::Separator);
  }
  if (offersForceTunnelOff()) {
    const failsafe_notice::Copy copy = failsafe_notice::TrayRecovery::ForceTunnelOffCopy();
    items.emplace_back(kIdForceTunnelOff, Kind::Action, T_(copy.key, copy.english));
  }
  if (offersLiftKillSwitch()) {
    const failsafe_notice::Copy copy = failsafe_notice::TrayRecovery::LiftKillSwitchCopy();
    items.emplace_back(kIdLiftKillSwitch, Kind::Action, T_(copy.key, copy.english));
  }
  items.emplace_back(kIdSep, Kind::Separator);
  if (find_login_) {
    items.emplace_back(kIdFindLogin, Kind::Action, T_("quick_login_title", "Find a login"));
  }
  items.emplace_back(kIdShow, Kind::Action, T_("show_urnetwork", "Show URnetwork"));
  items.emplace_back(kIdQuit, Kind::Action, T_("quit", "Quit"));
  return root;
}

void Tray::MenuMethod(GDBusConnection*, const gchar* sender, const gchar*, const gchar*,
                      const gchar* method, GVariant* params, GDBusMethodInvocation* inv,
                      gpointer user) {
  auto* self = static_cast<Tray*>(user);
  self->CheckNetworkMenu();
  auto* displayed = sender && self->network_menu_open_ && self->network_menu_sender_ == sender
                        ? &self->network_rows_ : nullptr;
  if (g_strcmp0(method, "GetLayout") == 0) {
    gint id, depth;
    GVariant* filter;
    g_variant_get(params, "(ii@as)", &id, &depth, &filter);
    const auto menu = self->BuildMenu();
    if (const MenuItem* subtree = menu.Find(id); subtree && depth >= -1) {
      g_dbus_method_invocation_return_value(inv, g_variant_new(
          "(u@(ia{sv}av))", self->menuRevision(), subtree->Layout(depth, filter, displayed)));
    } else {
      g_dbus_method_invocation_return_error_literal(
          inv, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "Unknown menu item or invalid depth");
    }
    g_variant_unref(filter);
    return;
  }
  if (g_strcmp0(method, "Event") == 0) {
    gint id;
    const gchar* event;
    g_variant_get_child(params, 0, "i", &id);
    g_variant_get_child(params, 1, "&s", &event);
    self->HandleMenuEvent(id, event, sender);
    g_dbus_method_invocation_return_value(inv, nullptr);
    return;
  }
  if (g_strcmp0(method, "EventGroup") == 0) {
    GVariantBuilder unknown;
    g_variant_builder_init(&unknown, G_VARIANT_TYPE("ai"));
    const auto menu = self->BuildMenu();
    GVariantIter* events = nullptr;
    g_variant_get(params, "(a(isvu))", &events);
    gint id = 0;
    const gchar* event = nullptr;
    GVariant* data = nullptr;
    guint32 timestamp = 0;
    while (g_variant_iter_loop(events, "(i&svu)", &id, &event, &data, &timestamp)) {
      // a row of a menu that has just closed still takes the click that closed it
      if (menu.Find(id) || self->network_rows_.Holds(id)) {
        self->HandleMenuEvent(id, event, sender);
      } else {
        g_variant_builder_add(&unknown, "i", id);
      }
    }
    g_variant_iter_free(events);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(ai)", &unknown));
    return;
  }
  if (g_strcmp0(method, "AboutToShow") == 0) {
    gint id;
    g_variant_get(params, "(i)", &id);
    const guint revision = self->menuRevision();
    self->OpenNetworkMenu(id, sender);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(b)", revision != self->menuRevision()));
    return;
  }
  if (g_strcmp0(method, "AboutToShowGroup") == 0) {
    GVariantBuilder updates;
    g_variant_builder_init(&updates, G_VARIANT_TYPE("ai"));
    GVariantIter* ids = nullptr;
    g_variant_get(params, "(ai)", &ids);
    gint id = -1;
    while (g_variant_iter_loop(ids, "i", &id)) {
      const guint revision = self->menuRevision();
      self->OpenNetworkMenu(id, sender);
      if (revision != self->menuRevision()) g_variant_builder_add(&updates, "i", id);
    }
    g_variant_iter_free(ids);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(aiai)", &updates, nullptr));
    return;
  }
  if (g_strcmp0(method, "GetGroupProperties") == 0) {
    GVariant* ids;
    GVariant* filter;
    g_variant_get(params, "(@ai@as)", &ids, &filter);
    const auto menu = self->BuildMenu();
    GVariantBuilder result;
    g_variant_builder_init(&result, G_VARIANT_TYPE("a(ia{sv})"));
    if (g_variant_n_children(ids) == 0) {
      menu.AddGroupProperties(result, filter, displayed, true);
    } else {
      GVariantIter requested;
      g_variant_iter_init(&requested, ids);
      gint id;
      while (g_variant_iter_next(&requested, "i", &id)) {
        if (const auto* item = menu.Find(id)) item->AddGroupProperties(result, filter, displayed, false);
      }
    }
    g_variant_unref(ids);
    g_variant_unref(filter);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(a(ia{sv}))", &result));
    return;
  }
  g_dbus_method_invocation_return_value(inv, nullptr);
}

void Tray::CheckNetworkMenu() {
  if (network_menu_epoch_ && network_menu_auth_current &&
      !network_menu_auth_current(*network_menu_epoch_)) {
    SetNetworkMenuSession(std::nullopt);
  } else if (network_menu_deadline_ && g_get_monotonic_time() >= network_menu_deadline_) {
    CloseNetworkMenu();
  }
}

void Tray::OpenNetworkMenu(int id, const char* sender) {
  if (!network_menu_epoch_ || !network_menu || !sender ||
      (id != 0 && id != kIdDevices && id != kIdListeners && id != kIdPrograms)) {
    return;
  }
  if (network_menu_open_ && network_menu_sender_ == sender) {
    if (id == 0) root_menu_open_ = true;
    return;
  }
  CloseNetworkMenu();
  network_menu_sender_ = sender;
  root_menu_open_ = id == 0;
  network_menu_open_ = true;
  if (settings_.openMs > 0) {
    network_menu_deadline_ =
        g_get_monotonic_time() + static_cast<gint64>(settings_.openMs) * G_TIME_SPAN_MILLISECOND;
    network_menu_timeout_ = g_timeout_add(settings_.openMs, +[](gpointer user) -> gboolean {
      auto& tray = *static_cast<Tray*>(user);
      tray.network_menu_timeout_ = 0;
      tray.CloseNetworkMenu();
      return G_SOURCE_REMOVE;
    }, this);
  } else {
    // open until the host closes it
    network_menu_deadline_ = G_MAXINT64;
  }
  // the sdk reads the network while the menu is open; what it has now shows at
  // once, and a read that lands later comes back through NetworkMenuChanged
  if (on_menu_opened) on_menu_opened();
  ReadNetworkMenu();
}

void Tray::ReadNetworkMenu() {
  if (!network_menu_open_ || !network_menu_epoch_ || !network_menu) return;
  const auto changes = network_rows_.Set(network_menu(*network_menu_epoch_));
  if (changes) EmitMenuLayoutUpdated(changes);
}

void Tray::StopNetworkMenu(bool allowPendingClick) {
  const bool wasOpen = std::exchange(network_menu_open_, false);
  root_menu_open_ = false;
  if (network_menu_timeout_) g_source_remove(std::exchange(network_menu_timeout_, 0));
  if (network_menu_click_timeout_) g_source_remove(std::exchange(network_menu_click_timeout_, 0));
  if (wasOpen && on_menu_closed) on_menu_closed();
  if (allowPendingClick && settings_.closedClickMs > 0) {
    // Some hosts close a popup before emitting the click that dismissed it.
    // Keep only that sender's already displayed ids for the event handoff.
    const gint64 clickDeadline = g_get_monotonic_time() +
        static_cast<gint64>(settings_.closedClickMs) * G_TIME_SPAN_MILLISECOND;
    network_menu_deadline_ = std::min(network_menu_deadline_, clickDeadline);
    network_menu_click_timeout_ = g_timeout_add(settings_.closedClickMs, +[](gpointer user) -> gboolean {
      auto& tray = *static_cast<Tray*>(user);
      tray.network_menu_click_timeout_ = 0;
      tray.CloseNetworkMenu();
      return G_SOURCE_REMOVE;
    }, this);
  } else {
    network_menu_deadline_ = 0;
    network_menu_sender_.clear();
    network_rows_.Clear();
  }
  if (wasOpen) EmitMenuLayoutUpdated({true, true, true});
}

void Tray::CloseNetworkMenu() { StopNetworkMenu(false); }

void Tray::SetNetworkMenuSession(std::optional<uint64_t> epoch) {
  CloseNetworkMenu();
  if (network_menu_epoch_ == epoch) return;
  network_menu_epoch_ = epoch;
  EmitMenuLayoutUpdated();
}

void Tray::NetworkMenuChanged() {
  CheckNetworkMenu();
  ReadNetworkMenu();
}

void Tray::HandleMenuEvent(int id, const char* event, const char* sender) {
  if (g_str_equal(event, "opened")) {
    OpenNetworkMenu(id, sender);
  } else if (g_str_equal(event, "closed")) {
    if (sender && network_menu_open_ && network_menu_sender_ == sender &&
        (id == 0 || ((id == kIdDevices || id == kIdListeners || id == kIdPrograms) && !root_menu_open_))) {
      StopNetworkMenu(true);
    }
  } else if (g_str_equal(event, "clicked")) {
    const bool opener = sender && network_menu_epoch_ && network_menu_sender_ == sender;
    if (id == kIdConnect && ConnectItemOf(*this) != tray_policy::ConnectItem::None &&
        on_toggle_connect) {
      on_toggle_connect();
    } else if (id == kIdShow && on_show) {
      on_show();
    } else if (id == kIdFindLogin && find_login_ && on_find_login) {
      on_find_login();
    } else if (id == kIdQuit && on_quit) {
      on_quit();
    } else if (id == kIdForceTunnelOff && offersForceTunnelOff() && on_force_tunnel_off) {
      on_force_tunnel_off();
    } else if (id == kIdLiftKillSwitch && offersLiftKillSwitch() && on_lift_kill_switch) {
      on_lift_kill_switch();
    } else if (opener && network_rows_.OpensApp(id)) {
      if (const auto link = network_rows_.Destination(id)) {
        const auto epoch = *network_menu_epoch_;
        CloseNetworkMenu();
        if (on_navigate) on_navigate(epoch, *link);
        else if (on_show) on_show();
      }
    } else if (opener && on_copy) {
      if (const auto text = network_rows_.CopyText(id)) {
        const auto epoch = *network_menu_epoch_;
        CloseNetworkMenu();
        on_copy(epoch, *text);
      }
    }
    // a click ends its host's opening (the menu closes as it is taken)
    if (opener && (network_menu_open_ || network_menu_click_timeout_)) CloseNetworkMenu();
  }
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

Tray::Tray(tray_network_menu::Settings settings) : settings_(std::move(settings)) {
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
  CloseNetworkMenu();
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
  if (!available) CloseNetworkMenu();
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

void Tray::SetFindLogin(bool offers) {
  if (offers == find_login_) return;
  find_login_ = offers;
  EmitMenuLayoutUpdated();
}

void Tray::EmitMenuLayoutUpdated(tray_network_menu::LayoutChanges changes) {
  menu_revision_++;
  if (!conn_) return;
  if (changes.root) {
    g_dbus_connection_emit_signal(conn_, nullptr, "/MenuBar", "com.canonical.dbusmenu",
                                  "LayoutUpdated", g_variant_new("(ui)", menu_revision_, 0), nullptr);
  }
  if (changes.devices && network_menu_epoch_) {
    g_dbus_connection_emit_signal(
        conn_, nullptr, "/MenuBar", "com.canonical.dbusmenu", "LayoutUpdated",
        g_variant_new("(ui)", menu_revision_, static_cast<int>(kIdDevices)), nullptr);
  }
  if (changes.listeners && network_menu_epoch_) {
    g_dbus_connection_emit_signal(
        conn_, nullptr, "/MenuBar", "com.canonical.dbusmenu", "LayoutUpdated",
        g_variant_new("(ui)", menu_revision_, static_cast<int>(kIdListeners)), nullptr);
  }
  if (changes.programs && network_menu_epoch_) {
    g_dbus_connection_emit_signal(
        conn_, nullptr, "/MenuBar", "com.canonical.dbusmenu", "LayoutUpdated",
        g_variant_new("(ui)", menu_revision_, static_cast<int>(kIdPrograms)), nullptr);
  }
}

Tray::~Tray() {
  CloseNetworkMenu();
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
