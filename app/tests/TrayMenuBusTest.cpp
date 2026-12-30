// The tray's menu as a desktop's tray host reads it over D-Bus: the real
// Tray.cpp against a small session bus in this process, with the host's calls
// made from the bus's end of the connection. The host here follows
// libdbusmenu, which Linux Mint, Xfce and MATE draw the menu with: the layout
// gives an item's place, the item shows only once GetGroupProperties has
// answered for it, and a menu that says Version 3 gets its clicks as
// EventGroup. Needs gio, so it is a program of its own (meson.build).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "Tray.hpp"

#include <atomic>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr const char* kMenuPath = "/MenuBar";
constexpr const char* kMenuInterface = "com.canonical.dbusmenu";
// The host's unique name, which a session bus puts on each of its calls: the
// tray shows its network rows to the host that opened the menu, and to no other.
constexpr const char* kHostName = ":1.2";

constexpr const char* kBusXml = R"XML(
<node>
  <interface name="org.freedesktop.DBus">
    <method name="Hello"><arg type="s" direction="out"/></method>
    <method name="RequestName">
      <arg type="s" direction="in"/><arg type="u" direction="in"/><arg type="u" direction="out"/>
    </method>
    <method name="ReleaseName"><arg type="s" direction="in"/><arg type="u" direction="out"/></method>
    <method name="GetNameOwner"><arg type="s" direction="in"/><arg type="s" direction="out"/></method>
    <method name="AddMatch"><arg type="s" direction="in"/></method>
    <method name="RemoveMatch"><arg type="s" direction="in"/></method>
  </interface>
</node>)XML";

// The session bus, on a thread of its own because the tray gives its name back
// with a call that waits. It lives as long as the process: a session bus that
// goes away ends the process that used it.
class TestingBus {
 public:
  static TestingBus& Get() {
    static TestingBus* bus = new TestingBus();
    return *bus;
  }

  bool Up() const { return up_; }
  GDBusConnection* TrayEnd() const { return tray_end_; }
  // How many names were asked for: a tray asks once its objects are there.
  int Names() const { return names_; }

 private:
  TestingBus() {
    std::atomic<bool> ready{false};
    std::thread([this, &ready] { Run(&ready); }).detach();
    while (!ready) g_usleep(1000);
    if (up_) g_setenv("DBUS_SESSION_BUS_ADDRESS", address_.c_str(), TRUE);
  }

  void Run(std::atomic<bool>* ready) {
    GMainContext* context = g_main_context_new();
    g_main_context_push_thread_default(context);
    gchar* guid = g_dbus_generate_guid();
    GError* error = nullptr;
    GDBusServer* server = g_dbus_server_new_sync(
        "unix:tmpdir=/tmp", G_DBUS_SERVER_FLAGS_AUTHENTICATION_ALLOW_ANONYMOUS, guid, nullptr,
        nullptr, &error);
    g_free(guid);
    if (server) {
      g_signal_connect(server, "new-connection", G_CALLBACK(&TestingBus::OnConnection), this);
      g_dbus_server_start(server);
      address_ = g_dbus_server_get_client_address(server);
      up_ = true;
    } else {
      std::fprintf(stderr, "no test bus: %s\n", error->message);
      g_error_free(error);
    }
    *ready = true;
    g_main_loop_run(g_main_loop_new(context, FALSE));
  }

  static gboolean OnConnection(GDBusServer*, GDBusConnection* connection, gpointer user) {
    static const GDBusInterfaceVTable vtable = {&TestingBus::OnCall, nullptr, nullptr, {nullptr}};
    static GDBusNodeInfo* node = g_dbus_node_info_new_for_xml(kBusXml, nullptr);
    g_dbus_connection_register_object(connection, "/org/freedesktop/DBus", node->interfaces[0],
                                      &vtable, user, nullptr, nullptr);
    static_cast<TestingBus*>(user)->tray_end_ = G_DBUS_CONNECTION(g_object_ref(connection));
    return TRUE;
  }

  static void OnCall(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                     const gchar* method, GVariant*, GDBusMethodInvocation* call, gpointer user) {
    const std::string name = method;
    if (name == "GetNameOwner") {  // no watcher: this host comes to the menu by itself
      g_dbus_method_invocation_return_dbus_error(
          call, "org.freedesktop.DBus.Error.NameHasNoOwner", "no owner");
      return;
    }
    GVariant* reply = nullptr;
    if (name == "Hello") reply = g_variant_new("(s)", ":1.1");
    if (name == "ReleaseName") reply = g_variant_new("(u)", 1);
    if (name == "RequestName") {
      ++static_cast<TestingBus*>(user)->names_;
      reply = g_variant_new("(u)", 1);  // the primary owner
    }
    g_dbus_method_invocation_return_value(call, reply);
  }

  std::string address_;
  std::atomic<bool> up_{false};
  std::atomic<GDBusConnection*> tray_end_{nullptr};
  std::atomic<int> names_{0};
};

// Runs the main loop until `done`, 20 seconds at most.
template <typename Done>
bool RunUntil(const Done& done) {
  const gint64 end = g_get_monotonic_time() + 20 * G_USEC_PER_SEC;
  while (!done()) {
    if (end < g_get_monotonic_time()) return false;
    if (!g_main_context_iteration(nullptr, FALSE)) g_usleep(1000);
  }
  return true;
}

// An item's properties, each value printed.
using Properties = std::map<std::string, std::string>;

Properties ReadProperties(GVariant* dict) {
  Properties properties;
  GVariantIter iter;
  g_variant_iter_init(&iter, dict);
  const gchar* name = nullptr;
  GVariant* value = nullptr;
  while (g_variant_iter_loop(&iter, "{&sv}", &name, &value)) {
    gchar* text = g_variant_print(value, FALSE);
    properties[name] = text;
    g_free(text);
  }
  return properties;
}

GVariant* IdArray(const std::vector<int>& ids) {
  GVariantBuilder array;
  g_variant_builder_init(&array, G_VARIANT_TYPE("ai"));
  for (const int id : ids) g_variant_builder_add(&array, "i", id);
  return g_variant_builder_end(&array);
}

GVariant* NoNames() { return g_variant_new_array(G_VARIANT_TYPE_STRING, nullptr, 0); }

// The ids in the array `child` of a reply, which it takes.
std::vector<int> TakeIds(GVariant* reply, gsize child) {
  std::vector<int> ids;
  if (!reply) return ids;
  GVariant* array = g_variant_get_child_value(reply, child);
  GVariantIter iter;
  g_variant_iter_init(&iter, array);
  gint id = 0;
  while (g_variant_iter_next(&iter, "i", &id)) ids.push_back(id);
  g_variant_unref(array);
  g_variant_unref(reply);
  return ids;
}

// The id of the item with `label`, or -1.
int IdOf(const std::map<int, Properties>& items, const std::string& label) {
  for (const auto& item : items) {
    const auto property = item.second.find("label");
    if (property != item.second.end() && property->second == "'" + label + "'") return item.first;
  }
  return -1;
}

// A network with one device in it, whose row copies its address.
urnw::networkmenu::Menu OneDevice() {
  urnw::networkmenu::Row row;
  row.kind = urnw::networkmenu::RowKind::Copy;
  row.label = "laptop";
  row.copyText = "192.0.2.7";
  urnw::networkmenu::Menu menu;
  menu.active = true;
  menu.devicesTitle = "Devices";
  menu.devices.push_back(row);
  return menu;
}

// One tray, and the host that reads its menu.
class TestingHost {
 public:
  explicit TestingHost(
      urnw::tray_network_menu::Settings settings = urnw::tray_network_menu::DefaultSettings()) {
    TestingBus& bus = TestingBus::Get();
    if (!bus.Up()) return;
    const int names = bus.Names();
    tray = std::make_unique<urnw::Tray>(settings);
    up = RunUntil([&] { return names < bus.Names(); });
  }

  // The menu's reply, or null with `error` set.
  GVariant* Call(const char* interfaceName, const char* method, GVariant* params) {
    struct Answer {
      bool done = false;
      GVariant* reply = nullptr;
      std::string error;
    };
    // kept past a call that never came back
    auto* answer = new Answer();
    GDBusMessage* call = g_dbus_message_new_method_call(nullptr, kMenuPath, interfaceName, method);
    g_dbus_message_set_sender(call, kHostName);
    g_dbus_message_set_body(call, params);
    g_dbus_connection_send_message_with_reply(
        TestingBus::Get().TrayEnd(), call, G_DBUS_SEND_MESSAGE_FLAGS_NONE, -1, nullptr, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer user) {
          auto* to = static_cast<Answer*>(user);
          GError* failure = nullptr;
          GDBusMessage* reply = g_dbus_connection_send_message_with_reply_finish(
              G_DBUS_CONNECTION(source), result, &failure);
          if (reply && !g_dbus_message_to_gerror(reply, &failure)) {
            // null for a reply with nothing in it
            GVariant* body = g_dbus_message_get_body(reply);
            to->reply = body ? g_variant_ref(body) : g_variant_ref_sink(g_variant_new("()"));
          }
          if (failure) {
            to->error = failure->message;
            g_error_free(failure);
          }
          if (reply) g_object_unref(reply);
          to->done = true;
        },
        answer);
    g_object_unref(call);
    if (!RunUntil([&] { return answer->done; })) {
      error = "no answer";
      return nullptr;
    }
    GVariant* reply = answer->reply;
    error = answer->error;
    delete answer;
    return reply;
  }

  GVariant* CallMenu(const char* method, GVariant* params) {
    return Call(kMenuInterface, method, params);
  }

  // Tells the menu, for Version 3, that these items are about to show; the ids
  // whose layout to fetch again.
  std::vector<int> Open(const std::vector<int>& ids) {
    return TakeIds(CallMenu("AboutToShowGroup", g_variant_new("(@ai)", IdArray(ids))), 0);
  }

  guint32 Version() {
    GVariant* reply = Call("org.freedesktop.DBus.Properties", "Get",
                           g_variant_new("(ss)", kMenuInterface, "Version"));
    if (!reply) return 0;
    GVariant* value = nullptr;
    g_variant_get(reply, "(v)", &value);
    const guint32 version = g_variant_get_uint32(value);
    g_variant_unref(value);
    g_variant_unref(reply);
    return version;
  }

  // Reads the layout, then asks for the properties of its items at once.
  void Read() {
    layout.clear();
    shown.clear();
    GVariant* reply = CallMenu("GetLayout", g_variant_new("(ii@as)", 0, -1, NoNames()));
    if (!reply) return;
    GVariant* root = g_variant_get_child_value(reply, 1);
    AddLayout(root);
    g_variant_unref(root);
    g_variant_unref(reply);
    std::vector<int> ids;
    for (const auto& item : layout) ids.push_back(item.first);
    shown = GroupProperties(ids);
  }

  std::map<int, Properties> GroupProperties(const std::vector<int>& ids) {
    std::map<int, Properties> items;
    GVariant* reply =
        CallMenu("GetGroupProperties", g_variant_new("(@ai@as)", IdArray(ids), NoNames()));
    if (!reply) return items;
    GVariantIter* groups = nullptr;
    g_variant_get(reply, "(a(ia{sv}))", &groups);
    gint id = 0;
    GVariant* dict = nullptr;
    while (g_variant_iter_loop(groups, "(i@a{sv})", &id, &dict)) items[id] = ReadProperties(dict);
    g_variant_iter_free(groups);
    g_variant_unref(reply);
    return items;
  }

  // Sends events as libdbusmenu does for Version 3; the ids refused.
  std::vector<int> Send(const std::vector<std::pair<int, std::string>>& events) {
    GVariantBuilder array;
    g_variant_builder_init(&array, G_VARIANT_TYPE("a(isvu)"));
    for (const auto& event : events) {
      g_variant_builder_add(&array, "(isvu)", event.first, event.second.c_str(),
                            g_variant_new_int32(0), 0u);
    }
    return TakeIds(CallMenu("EventGroup", g_variant_new("(a(isvu))", &array)), 0);
  }

  std::unique_ptr<urnw::Tray> tray;
  bool up = false;
  std::string error;  // the last call's
  std::map<int, Properties> layout;
  std::map<int, Properties> shown;  // the items the host can draw

 private:
  void AddLayout(GVariant* item) {
    gint id = 0;
    GVariant* dict = nullptr;
    GVariantIter* children = nullptr;
    g_variant_get(item, "(i@a{sv}av)", &id, &dict, &children);
    layout[id] = ReadProperties(dict);
    g_variant_unref(dict);
    GVariant* child = nullptr;
    while (g_variant_iter_loop(children, "v", &child)) AddLayout(child);
    g_variant_iter_free(children);
  }
};

}  // namespace

// Every item of the layout is shown, with the layout's own properties. Before,
// the answer named no item, and the menu had nothing in it.
UR_TEST(TrayMenuBus_AHostThatAsksForPropertiesShowsEveryItem) {
  TestingHost host;
  UR_EXPECT_TRUE(host.up);
  if (!host.up) return;
  host.tray->SetState(/*sessionUp=*/true, /*proven=*/true, "Connected", /*hasStatus=*/true);
  host.tray->SetRecovery(/*forceTunnelOff=*/true, /*liftKillSwitch=*/false);
  host.Read();
  UR_EXPECT_TRUE(IdOf(host.layout, "Quit") != -1);
  UR_EXPECT_TRUE(IdOf(host.shown, "Disconnect") != -1);
  UR_EXPECT_TRUE(IdOf(host.shown, "Show URnetwork") != -1);
  UR_EXPECT_TRUE(IdOf(host.shown, "Quit") != -1);
  UR_EXPECT_TRUE(host.shown == host.layout);
  // no ids asks for all of them, and an id that is not in the menu is left out
  UR_EXPECT_TRUE(host.GroupProperties({}) == host.layout);
  UR_EXPECT_TRUE(host.GroupProperties({999}).empty());
}

// The network rows are the ones that the opening read: asking for the layout and
// for their properties reads the network no second time, and a submenu says that
// it is one.
UR_TEST(TrayMenuBus_NetworkRowsShowAndCopy) {
  TestingHost host;
  UR_EXPECT_TRUE(host.up);
  if (!host.up) return;
  int reads = 0;
  uint64_t copiedFor = 0;
  std::string copied;
  host.tray->network_menu = [&](uint64_t) {
    ++reads;
    return OneDevice();
  };
  host.tray->on_copy = [&](uint64_t epoch, const std::string& text) {
    copiedFor = epoch;
    copied = text;
  };
  host.tray->SetNetworkMenuSession(7);
  host.Read();
  UR_EXPECT_EQ(0, reads);
  UR_EXPECT_EQ(-1, IdOf(host.shown, "laptop"));
  // the opening put rows in, so the host has to fetch the menu again
  UR_EXPECT_TRUE(host.Open({0}) == std::vector<int>{0});
  host.Read();
  UR_EXPECT_EQ(1, reads);
  UR_EXPECT_TRUE(host.shown == host.layout);
  const int devices = IdOf(host.shown, "Devices");
  UR_EXPECT_TRUE(devices != -1);
  UR_EXPECT_TRUE(host.shown[devices]["children-display"] == "'submenu'");
  UR_EXPECT_TRUE(host.Send({{IdOf(host.shown, "laptop"), "clicked"}}).empty());
  UR_EXPECT_TRUE(host.error.empty());
  UR_EXPECT_TRUE(copied == "192.0.2.7");
  UR_EXPECT_EQ(7, static_cast<int>(copiedFor));
}

// Some hosts send the menu's close before the click that closed it: the click
// on a row the host drew is still taken, once, and the row is gone after it.
UR_TEST(TrayMenuBus_AGroupedClickAfterTheCloseStillCopies) {
  urnw::tray_network_menu::Settings settings = urnw::tray_network_menu::DefaultSettings();
  settings.closedClickMs = settings.openMs;  // the click window never runs out here
  TestingHost host(settings);
  UR_EXPECT_TRUE(host.up);
  if (!host.up) return;
  int copies = 0;
  host.tray->network_menu = [](uint64_t) { return OneDevice(); };
  host.tray->on_copy = [&](uint64_t, const std::string&) { ++copies; };
  host.tray->SetNetworkMenuSession(7);
  host.Open({0});
  host.Read();
  const int row = IdOf(host.shown, "laptop");
  UR_EXPECT_TRUE(row != -1);
  UR_EXPECT_TRUE(host.Send({{0, "closed"}}).empty());
  UR_EXPECT_TRUE(host.Send({{row, "clicked"}}).empty());
  UR_EXPECT_EQ(1, copies);
  UR_EXPECT_TRUE(host.Send({{row, "clicked"}}) == std::vector<int>{row});
  UR_EXPECT_EQ(1, copies);
}

// The menu says Version 3, so the clicks come as EventGroup. Before, the call
// was unknown and Quit did nothing.
UR_TEST(TrayMenuBus_GroupedClicksReachTheApp) {
  TestingHost host;
  UR_EXPECT_TRUE(host.up);
  if (!host.up) return;
  int quits = 0;
  int shows = 0;
  int opened = 0;
  int closed = 0;
  host.tray->on_quit = [&] { ++quits; };
  host.tray->on_show = [&] { ++shows; };
  host.tray->on_menu_opened = [&] { ++opened; };
  host.tray->on_menu_closed = [&] { ++closed; };
  // the menu opens and closes for a session, here one with no network rows yet
  host.tray->network_menu = [](uint64_t) { return urnw::networkmenu::Menu{}; };
  host.tray->SetNetworkMenuSession(7);
  UR_EXPECT_EQ(3, static_cast<int>(host.Version()));
  host.Read();
  UR_EXPECT_TRUE(host.Open({0}).empty());
  UR_EXPECT_TRUE(host.error.empty());
  UR_EXPECT_EQ(1, opened);
  const std::vector<int> refused =
      host.Send({{IdOf(host.layout, "Quit"), "clicked"}, {999, "clicked"}});
  UR_EXPECT_TRUE(host.error.empty());
  UR_EXPECT_TRUE(refused == std::vector<int>{999});
  UR_EXPECT_EQ(1, quits);
  UR_EXPECT_EQ(0, shows);
  UR_EXPECT_EQ(1, closed);
}

// KDE's way stays: one Event for a click.
UR_TEST(TrayMenuBus_ASingleClickReachesTheApp) {
  TestingHost host;
  UR_EXPECT_TRUE(host.up);
  if (!host.up) return;
  int quits = 0;
  host.tray->on_quit = [&] { ++quits; };
  host.Read();
  if (GVariant* reply =
          host.CallMenu("Event", g_variant_new("(isvu)", IdOf(host.layout, "Quit"), "clicked",
                                               g_variant_new_int32(0), 0u))) {
    g_variant_unref(reply);
  }
  UR_EXPECT_TRUE(host.error.empty());
  UR_EXPECT_EQ(1, quits);
}
