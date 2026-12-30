// The tray's StatusNotifierItem and its dbusmenu, driven over D-Bus the way a
// desktop's tray host drives them (TrayMenuSniSmoke.py builds and runs this).
// One process holds a private message bus, a StatusNotifierWatcher, two tray
// hosts and the real urnw::Tray (src/Tray.cpp), with SdkHost's side scripted:
// the session's auth epoch and the sdk's readouts, laid out by the real
// presentation (NetworkMenuPresentation.hpp) as main.cpp lays them out. The
// checks register the icon, open the menu, read its order, click its rows and
// close it, from the opening host and from another, and end openings by every
// way they end.
//
// The bus is this file's own (PrivateBus): a GDBusServer that routes by
// destination and answers the parts of org.freedesktop.DBus that GDBus
// clients call. It is no dbus-daemon: it keeps no match rules (each client
// filters its own signals), activates nothing and queues no name, so a taken
// name answers EXISTS. Like a Flatpak's bus proxy, it can refuse a name. With
// --session-bus the smoke runs on DBUS_SESSION_BUS_ADDRESS instead, which is
// how a Linux runner puts it on a real session bus (dbus-run-session); there
// the check that needs a refused name is skipped.
//
// Prints "ok: <check>" or "FAIL: <check>: <why>" for each check; exits 1 if
// any failed, 2 if the bus or a connection could not be set up.
//
// SPDX-License-Identifier: MPL-2.0
#include <gio/gio.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "NetworkBridgeReview.hpp"
#include "NetworkPairing.hpp"
#include "NetworkProgramPage.hpp"
#include "NetworkThreadPage.hpp"
#include "Tray.hpp"
#include "TrayNetworkMenu.hpp"
#include "NetworkMenuProgress.hpp"

namespace {

namespace nm = urnw::networkmenu;

// The fixture's own bounds, in ms. A wait ends at its event; these only end a
// wait whose event never comes, so a broken tray fails instead of hanging.
struct SmokeSettings {
  int callTimeoutMs = 10 * 1000;
  int waitBoundMs = 15 * 1000;
};

const SmokeSettings kSmoke{};

constexpr const char* kBusName = "org.freedesktop.DBus";
constexpr const char* kBusPath = "/org/freedesktop/DBus";
constexpr const char* kWatcherName = "org.kde.StatusNotifierWatcher";
constexpr const char* kWatcherPath = "/StatusNotifierWatcher";
constexpr const char* kMenuInterface = "com.canonical.dbusmenu";
// Tray.cpp's ids for the fixed rows (0 is the root); the network's rows take
// ids from 100.
constexpr int kIdDevices = 8;
constexpr int kIdConnectionStatus = 9;
constexpr int kIdListeners = 10;
constexpr int kIdPrograms = 13;

int failures = 0;
int checks = 0;

void Check(bool ok, const std::string& name, const std::string& why = std::string()) {
  ++checks;
  if (ok) {
    std::printf("ok: %s\n", name.c_str());
  } else {
    ++failures;
    std::printf("FAIL: %s: %s\n", name.c_str(), why.empty() ? "not as expected" : why.c_str());
  }
  std::fflush(stdout);
}

// Runs the main loop until `done` holds or the bound passes; says whether it holds.
bool WaitFor(const std::function<bool()>& done, int boundMs = kSmoke.waitBoundMs) {
  bool expired = false;
  const guint timer = g_timeout_add(
      boundMs, +[](gpointer user) -> gboolean {
        *static_cast<bool*>(user) = true;
        return G_SOURCE_REMOVE;
      },
      &expired);
  while (!done() && !expired) g_main_context_iteration(nullptr, TRUE);
  if (!expired) g_source_remove(timer);
  return done();
}

// ---- the private bus --------------------------------------------------------

class PrivateBus {
 public:
  PrivateBus() = default;
  PrivateBus(const PrivateBus&) = delete;
  PrivateBus& operator=(const PrivateBus&) = delete;
  ~PrivateBus() { Stop(); }

  bool Start(const std::string& dir) {
    gchar* guid = g_dbus_generate_guid();
    guid_ = guid;
    g_free(guid);
    const std::string address = "unix:tmpdir=" + dir;
    GError* error = nullptr;
    server_ = g_dbus_server_new_sync(address.c_str(), G_DBUS_SERVER_FLAGS_NONE, guid_.c_str(),
                                     nullptr, nullptr, &error);
    if (!server_) {
      std::printf("bus: cannot listen at %s: %s\n", address.c_str(), error->message);
      g_error_free(error);
      return false;
    }
    g_signal_connect(server_, "new-connection", G_CALLBACK(&PrivateBus::OnNewConnection), this);
    g_dbus_server_start(server_);
    address_ = g_dbus_server_get_client_address(server_);
    return true;
  }

  const std::string& Address() const { return address_; }

  // From now on RequestName for `name` answers AccessDenied, as a Flatpak's
  // bus proxy answers for a name its sandbox may not own.
  void Refuse(const std::string& name) {
    std::lock_guard<std::mutex> lock(stateLock_);
    refused_.insert(name);
  }

  void Stop() {
    if (!server_) return;
    g_dbus_server_stop(server_);
    std::map<GDBusConnection*, Peer> peers;
    {
      std::lock_guard<std::mutex> lock(stateLock_);
      peers.swap(peers_);
      names_.clear();
    }
    for (auto& [connection, peer] : peers) {
      g_signal_handlers_disconnect_by_data(connection, this);
      g_dbus_connection_remove_filter(connection, peer.filterId);
      g_dbus_connection_close_sync(connection, nullptr, nullptr);
      g_object_unref(connection);
    }
    g_object_unref(server_);
    server_ = nullptr;
  }

 private:
  struct Peer {
    std::string unique;  // empty before Hello
    guint filterId = 0;
  };

  static gboolean OnNewConnection(GDBusServer*, GDBusConnection* connection, gpointer user) {
    auto* bus = static_cast<PrivateBus*>(user);
    g_object_ref(connection);
    const guint filterId = g_dbus_connection_add_filter(connection, &PrivateBus::Filter, bus, nullptr);
    {
      std::lock_guard<std::mutex> lock(bus->stateLock_);
      bus->peers_[connection] = Peer{std::string(), filterId};
    }
    g_signal_connect(connection, "closed", G_CALLBACK(&PrivateBus::OnClosed), bus);
    return TRUE;
  }

  static void OnClosed(GDBusConnection* connection, gboolean, GError*, gpointer user) {
    auto* bus = static_cast<PrivateBus*>(user);
    std::string unique;
    std::vector<std::string> owned;
    guint filterId = 0;
    {
      std::lock_guard<std::mutex> lock(bus->stateLock_);
      auto peer = bus->peers_.find(connection);
      if (peer == bus->peers_.end()) return;
      unique = peer->second.unique;
      filterId = peer->second.filterId;
      bus->peers_.erase(peer);
      for (auto name = bus->names_.begin(); name != bus->names_.end();) {
        if (name->second == connection) {
          if (name->first != unique) owned.push_back(name->first);
          name = bus->names_.erase(name);
        } else {
          ++name;
        }
      }
    }
    g_signal_handlers_disconnect_by_data(connection, bus);
    g_dbus_connection_remove_filter(connection, filterId);
    for (const auto& name : owned) bus->Broadcast(bus->OwnerChanged(name, unique, ""));
    if (!unique.empty()) bus->Broadcast(bus->OwnerChanged(unique, unique, ""));
    g_object_unref(connection);
  }

  // Runs on GDBus's worker thread for every message a peer sends.
  static GDBusMessage* Filter(GDBusConnection* connection, GDBusMessage* message, gboolean incoming,
                              gpointer user) {
    if (!incoming) return message;
    static_cast<PrivateBus*>(user)->Route(connection, message);
    g_object_unref(message);
    return nullptr;
  }

  void Route(GDBusConnection* from, GDBusMessage* message) {
    std::string sender;
    {
      std::lock_guard<std::mutex> lock(stateLock_);
      auto peer = peers_.find(from);
      if (peer == peers_.end()) return;
      sender = peer->second.unique;
    }
    const GDBusMessageType type = g_dbus_message_get_message_type(message);
    const char* destination = g_dbus_message_get_destination(message);
    const bool toBus = destination && g_str_equal(destination, kBusName);
    if (sender.empty()) {
      // the first message must be Hello
      if (toBus && type == G_DBUS_MESSAGE_TYPE_METHOD_CALL &&
          g_strcmp0(g_dbus_message_get_member(message), "Hello") == 0) {
        Hello(from, message);
      }
      return;
    }
    if (toBus) {
      if (type == G_DBUS_MESSAGE_TYPE_METHOD_CALL) BusCall(from, sender, message);
      return;
    }
    if (!destination) {
      // a signal to whoever listens: each client filters its own
      if (type != G_DBUS_MESSAGE_TYPE_SIGNAL) return;
      for (GDBusConnection* to : Listeners()) {
        Send(to, Forwarded(message, sender), true);
        g_object_unref(to);
      }
      return;
    }
    GDBusConnection* to = Owner(destination);
    if (!to) {
      if (type == G_DBUS_MESSAGE_TYPE_METHOD_CALL && WantsReply(message)) {
        ReplyError(from, sender, message, "org.freedesktop.DBus.Error.ServiceUnknown",
                   std::string("The name ") + destination + " is not owned");
      }
      return;
    }
    Send(to, Forwarded(message, sender), true);
    g_object_unref(to);
  }

  void Hello(GDBusConnection* from, GDBusMessage* message) {
    std::string unique;
    {
      std::lock_guard<std::mutex> lock(stateLock_);
      auto peer = peers_.find(from);
      if (peer == peers_.end()) return;
      unique = ":1." + std::to_string(nextUnique_++);
      peer->second.unique = unique;
      names_[unique] = from;
    }
    Reply(from, unique, message, g_variant_new("(s)", unique.c_str()));
    Broadcast(OwnerChanged(unique, "", unique));
    Send(from, BusSignal("NameAcquired", g_variant_new("(s)", unique.c_str()), unique), false);
  }

  void BusCall(GDBusConnection* from, const std::string& sender, GDBusMessage* message) {
    const char* interface = g_dbus_message_get_interface(message);
    const std::string member = g_dbus_message_get_member(message) ? g_dbus_message_get_member(message) : "";
    GVariant* body = g_dbus_message_get_body(message);
    const auto bodyIs = [&](const char* type) {
      return body ? g_variant_is_of_type(body, G_VARIANT_TYPE(type)) : g_str_equal(type, "()");
    };
    const auto reply = [&](GVariant* value) {
      if (WantsReply(message)) {
        Reply(from, sender, message, value);
      } else if (value) {
        g_variant_unref(g_variant_ref_sink(value));
      }
    };
    if (interface && g_str_equal(interface, "org.freedesktop.DBus.Peer")) {
      if (member == "Ping") return reply(nullptr);
      if (member == "GetMachineId") return reply(g_variant_new("(s)", guid_.c_str()));
    } else if (member == "Hello") {
      return ReplyError(from, sender, message, "org.freedesktop.DBus.Error.Failed",
                        "Already handled an Hello message");
    } else if (member == "RequestName" && bodyIs("(su)")) {
      const gchar* name = nullptr;
      guint32 flags = 0;
      g_variant_get(body, "(&su)", &name, &flags);
      if (!g_dbus_is_name(name) || g_dbus_is_unique_name(name) || g_str_equal(name, kBusName)) {
        return ReplyError(from, sender, message, "org.freedesktop.DBus.Error.InvalidArgs",
                          "Cannot request that name");
      }
      guint32 result = 0;  // refused
      {
        std::lock_guard<std::mutex> lock(stateLock_);
        auto owner = names_.find(name);
        if (refused_.count(name)) {
          result = 0;
        } else if (owner == names_.end()) {
          names_[name] = from;
          result = 1;  // the primary owner
        } else {
          result = owner->second == from ? 4 : 3;  // already the owner; exists
        }
      }
      if (result == 0) {
        return ReplyError(from, sender, message, "org.freedesktop.DBus.Error.AccessDenied",
                          std::string("Connection \"") + sender + "\" is not allowed to own the service \"" +
                              name + "\"");
      }
      reply(g_variant_new("(u)", result));
      if (result == 1) {
        Send(from, BusSignal("NameAcquired", g_variant_new("(s)", name), sender), false);
        Broadcast(OwnerChanged(name, "", sender));
      }
      return;
    } else if (member == "ReleaseName" && bodyIs("(s)")) {
      const gchar* name = nullptr;
      g_variant_get(body, "(&s)", &name);
      guint32 result = 2;  // non-existent
      {
        std::lock_guard<std::mutex> lock(stateLock_);
        auto owner = names_.find(name);
        if (owner != names_.end() && !g_dbus_is_unique_name(name)) {
          if (owner->second == from) {
            names_.erase(owner);
            result = 1;  // released
          } else {
            result = 3;  // not the owner
          }
        }
      }
      reply(g_variant_new("(u)", result));
      if (result == 1) {
        Send(from, BusSignal("NameLost", g_variant_new("(s)", name), sender), false);
        Broadcast(OwnerChanged(name, sender, ""));
      }
      return;
    } else if (member == "GetNameOwner" && bodyIs("(s)")) {
      const gchar* name = nullptr;
      g_variant_get(body, "(&s)", &name);
      if (g_str_equal(name, kBusName)) return reply(g_variant_new("(s)", kBusName));
      const std::string owner = UniqueOf(name);
      if (owner.empty()) {
        return ReplyError(from, sender, message, "org.freedesktop.DBus.Error.NameHasNoOwner",
                          std::string("The name ") + name + " does not have an owner");
      }
      return reply(g_variant_new("(s)", owner.c_str()));
    } else if (member == "NameHasOwner" && bodyIs("(s)")) {
      const gchar* name = nullptr;
      g_variant_get(body, "(&s)", &name);
      return reply(g_variant_new("(b)", g_str_equal(name, kBusName) || !UniqueOf(name).empty()));
    } else if (member == "ListNames") {
      GVariantBuilder names;
      g_variant_builder_init(&names, G_VARIANT_TYPE("as"));
      g_variant_builder_add(&names, "s", kBusName);
      {
        std::lock_guard<std::mutex> lock(stateLock_);
        for (const auto& [name, owner] : names_) g_variant_builder_add(&names, "s", name.c_str());
      }
      return reply(g_variant_new("(as)", &names));
    } else if (member == "AddMatch" || member == "RemoveMatch") {
      return reply(nullptr);
    } else if (member == "GetId") {
      return reply(g_variant_new("(s)", guid_.c_str()));
    } else if (member == "StartServiceByName" && bodyIs("(su)")) {
      const gchar* name = nullptr;
      guint32 flags = 0;
      g_variant_get(body, "(&su)", &name, &flags);
      if (!UniqueOf(name).empty()) return reply(g_variant_new("(u)", 2u));  // already running
      return ReplyError(from, sender, message, "org.freedesktop.DBus.Error.ServiceUnknown",
                        std::string("The name ") + name + " was not provided by any .service files");
    }
    ReplyError(from, sender, message, "org.freedesktop.DBus.Error.UnknownMethod",
               "This private bus does not answer " + member);
  }

  static bool WantsReply(GDBusMessage* message) {
    return !(g_dbus_message_get_flags(message) & G_DBUS_MESSAGE_FLAGS_NO_REPLY_EXPECTED);
  }

  std::string UniqueOf(const std::string& name) {
    std::lock_guard<std::mutex> lock(stateLock_);
    auto owner = names_.find(name);
    if (owner == names_.end()) return std::string();
    auto peer = peers_.find(owner->second);
    return peer == peers_.end() ? std::string() : peer->second.unique;
  }

  // A reference to the connection owning `name`, or null.
  GDBusConnection* Owner(const std::string& name) {
    std::lock_guard<std::mutex> lock(stateLock_);
    auto owner = names_.find(name);
    return owner == names_.end() ? nullptr : static_cast<GDBusConnection*>(g_object_ref(owner->second));
  }

  // References to every connection that said Hello.
  std::vector<GDBusConnection*> Listeners() {
    std::vector<GDBusConnection*> listeners;
    std::lock_guard<std::mutex> lock(stateLock_);
    for (const auto& [connection, peer] : peers_) {
      if (!peer.unique.empty()) listeners.push_back(static_cast<GDBusConnection*>(g_object_ref(connection)));
    }
    return listeners;
  }

  static GDBusMessage* Forwarded(GDBusMessage* message, const std::string& sender) {
    GError* error = nullptr;
    GDBusMessage* copy = g_dbus_message_copy(message, &error);
    if (!copy) {
      std::printf("bus: cannot copy a message: %s\n", error->message);
      g_error_free(error);
      return nullptr;
    }
    g_dbus_message_set_sender(copy, sender.c_str());
    return copy;
  }

  // Sends and releases `message`; `preserveSerial` for a forwarded one, whose
  // serial its replies name.
  static void Send(GDBusConnection* to, GDBusMessage* message, bool preserveSerial) {
    if (!message) return;
    g_dbus_connection_send_message(
        to, message,
        preserveSerial ? G_DBUS_SEND_MESSAGE_FLAGS_PRESERVE_SERIAL : G_DBUS_SEND_MESSAGE_FLAGS_NONE,
        nullptr, nullptr);
    g_object_unref(message);
  }

  static void Reply(GDBusConnection* to, const std::string& unique, GDBusMessage* call, GVariant* body) {
    GDBusMessage* reply = g_dbus_message_new_method_reply(call);
    g_dbus_message_set_sender(reply, kBusName);
    g_dbus_message_set_destination(reply, unique.c_str());
    if (body) g_dbus_message_set_body(reply, body);
    Send(to, reply, false);
  }

  static void ReplyError(GDBusConnection* to, const std::string& unique, GDBusMessage* call,
                         const char* name, const std::string& text) {
    GDBusMessage* reply = g_dbus_message_new_method_error_literal(call, name, text.c_str());
    g_dbus_message_set_sender(reply, kBusName);
    g_dbus_message_set_destination(reply, unique.c_str());
    Send(to, reply, false);
  }

  static GDBusMessage* BusSignal(const char* member, GVariant* body, const std::string& destination) {
    GDBusMessage* signal = g_dbus_message_new_signal(kBusPath, kBusName, member);
    g_dbus_message_set_sender(signal, kBusName);
    if (!destination.empty()) g_dbus_message_set_destination(signal, destination.c_str());
    g_dbus_message_set_body(signal, body);
    return signal;
  }

  GDBusMessage* OwnerChanged(const std::string& name, const std::string& oldOwner,
                             const std::string& newOwner) {
    return BusSignal("NameOwnerChanged",
                     g_variant_new("(sss)", name.c_str(), oldOwner.c_str(), newOwner.c_str()),
                     std::string());
  }

  // Sends `signal` to every connection that said Hello, and releases it.
  void Broadcast(GDBusMessage* signal) {
    for (GDBusConnection* to : Listeners()) {
      GError* error = nullptr;
      if (GDBusMessage* copy = g_dbus_message_copy(signal, &error)) {
        Send(to, copy, false);
      } else {
        g_error_free(error);
      }
      g_object_unref(to);
    }
    g_object_unref(signal);
  }

  GDBusServer* server_ = nullptr;
  std::string guid_;
  std::string address_;
  std::mutex stateLock_;
  std::map<GDBusConnection*, Peer> peers_;
  // well-known and unique names to the connection owning them
  std::map<std::string, GDBusConnection*> names_;
  // names RequestName refuses
  std::set<std::string> refused_;
  int nextUnique_ = 1;
};

// ---- clients ------------------------------------------------------------------

// Waits on the main loop for a connection `start` begins, so the private bus,
// which accepts on this loop, can answer its handshake.
GDBusConnection* AwaitConnection(const std::function<void(GAsyncReadyCallback, gpointer)>& start,
                                 GDBusConnection* (*finish)(GAsyncResult*, GError**),
                                 const std::string& what) {
  struct Pending {
    GDBusConnection* (*finish)(GAsyncResult*, GError**) = nullptr;
    bool done = false;
    GDBusConnection* connection = nullptr;
    std::string error;
  } pending;
  pending.finish = finish;
  start(
      +[](GObject*, GAsyncResult* result, gpointer user) {
        auto* p = static_cast<Pending*>(user);
        GError* error = nullptr;
        p->connection = p->finish(result, &error);
        if (error) {
          p->error = error->message;
          g_error_free(error);
        }
        p->done = true;
      },
      &pending);
  // the connection's own handshake ends this wait, success or not
  WaitFor([&] { return pending.done; }, kSmoke.callTimeoutMs * 3);
  if (!pending.done) {
    std::printf("connect: no answer from %s\n", what.c_str());
    std::fflush(stdout);
    std::_Exit(2);
  }
  if (!pending.connection) std::printf("connect: %s: %s\n", what.c_str(), pending.error.c_str());
  return pending.connection;
}

GDBusConnection* Connect(const std::string& address) {
  return AwaitConnection(
      [&](GAsyncReadyCallback done, gpointer user) {
        g_dbus_connection_new_for_address(
            address.c_str(),
            static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                              G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
            nullptr, nullptr, done, user);
      },
      &g_dbus_connection_new_for_address_finish, address);
}

// The session bus connection every tray's g_bus_own_name takes. Held for the
// run, it is one connection as in the app, and it is closed here rather than
// finalized while GDBus's worker still polls it (on macOS that poll fails).
GDBusConnection* SessionConnection() {
  GDBusConnection* session = AwaitConnection(
      [](GAsyncReadyCallback done, gpointer user) { g_bus_get(G_BUS_TYPE_SESSION, nullptr, done, user); },
      &g_bus_get_finish, "the session bus");
  // the fixture's checks fail on a lost bus; the process does not exit
  if (session) g_dbus_connection_set_exit_on_close(session, FALSE);
  return session;
}

struct CallResult {
  GVariant* reply = nullptr;  // owned
  std::string error;
};

// A method call, waited for on the main loop: the tray answers from it. The
// call's own timeout answers before the wait's bound; `pending` is shared with
// the callback, which can still come after a wait that gave up.
CallResult Call(GDBusConnection* connection, const std::string& destination, const char* path,
                const char* interface, const char* method, GVariant* parameters,
                const char* replyType) {
  struct Pending {
    bool done = false;
    CallResult result;
  };
  auto pending = std::make_shared<Pending>();
  auto* held = new std::shared_ptr<Pending>(pending);
  g_dbus_connection_call(
      connection, destination.c_str(), path, interface, method, parameters,
      replyType ? G_VARIANT_TYPE(replyType) : nullptr, G_DBUS_CALL_FLAGS_NONE, kSmoke.callTimeoutMs,
      nullptr,
      +[](GObject* source, GAsyncResult* result, gpointer user) {
        auto* p = static_cast<std::shared_ptr<Pending>*>(user);
        GError* error = nullptr;
        (*p)->result.reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
        if (error) {
          (*p)->result.error = error->message;
          g_error_free(error);
        }
        (*p)->done = true;
        delete p;
      },
      held);
  WaitFor([&] { return pending->done; }, kSmoke.callTimeoutMs * 2);
  if (!pending->done) pending->result.error = "no answer";
  CallResult result = pending->result;
  pending->result.reply = nullptr;
  return result;
}

// The StatusNotifierWatcher: takes items and says a host draws them.
class Watcher {
 public:
  explicit Watcher(GDBusConnection* connection) : connection_(connection) {}
  Watcher(const Watcher&) = delete;
  Watcher& operator=(const Watcher&) = delete;
  ~Watcher() {
    Release();
    if (registration_) g_dbus_connection_unregister_object(connection_, registration_);
    if (info_) g_dbus_node_info_unref(info_);
  }

  bool Register() {
    static const char* kXml = R"XML(
<node>
  <interface name="org.kde.StatusNotifierWatcher">
    <method name="RegisterStatusNotifierItem"><arg name="service" type="s" direction="in"/></method>
    <method name="RegisterStatusNotifierHost"><arg name="service" type="s" direction="in"/></method>
    <property name="RegisteredStatusNotifierItems" type="as" access="read"/>
    <property name="IsStatusNotifierHostRegistered" type="b" access="read"/>
    <property name="ProtocolVersion" type="i" access="read"/>
    <signal name="StatusNotifierItemRegistered"><arg type="s"/></signal>
    <signal name="StatusNotifierHostRegistered"/>
  </interface>
</node>)XML";
    GError* error = nullptr;
    info_ = g_dbus_node_info_new_for_xml(kXml, &error);
    if (!info_) {
      std::printf("watcher: %s\n", error->message);
      g_error_free(error);
      return false;
    }
    static const GDBusInterfaceVTable kVtable = {&Watcher::Method, &Watcher::Property, nullptr, {nullptr}};
    registration_ = g_dbus_connection_register_object(connection_, kWatcherPath, info_->interfaces[0],
                                                      &kVtable, this, nullptr, &error);
    if (!registration_) {
      std::printf("watcher: %s\n", error->message);
      g_error_free(error);
      return false;
    }
    return true;
  }

  // Takes org.kde.StatusNotifierWatcher and waits until the bus says so.
  bool Own() {
    owned_ = false;
    ownerId_ = g_bus_own_name_on_connection(
        connection_, kWatcherName, G_BUS_NAME_OWNER_FLAGS_NONE,
        +[](GDBusConnection*, const gchar*, gpointer user) { static_cast<Watcher*>(user)->owned_ = true; },
        nullptr, this, nullptr);
    return WaitFor([&] { return owned_; });
  }

  void Release() {
    if (ownerId_) g_bus_unown_name(std::exchange(ownerId_, 0));
    owned_ = false;
  }

  // The services items registered, in order, and the bus name each came from.
  std::vector<std::pair<std::string, std::string>> items;

 private:
  static void Method(GDBusConnection*, const gchar* sender, const gchar*, const gchar*,
                     const gchar* method, GVariant* parameters, GDBusMethodInvocation* invocation,
                     gpointer user) {
    auto* self = static_cast<Watcher*>(user);
    if (g_str_equal(method, "RegisterStatusNotifierItem")) {
      const gchar* service = nullptr;
      g_variant_get(parameters, "(&s)", &service);
      self->items.emplace_back(service, sender ? sender : "");
    }
    g_dbus_method_invocation_return_value(invocation, nullptr);
  }

  static GVariant* Property(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                            const gchar* property, GError**, gpointer user) {
    auto* self = static_cast<Watcher*>(user);
    if (g_str_equal(property, "IsStatusNotifierHostRegistered")) return g_variant_new_boolean(TRUE);
    if (g_str_equal(property, "ProtocolVersion")) return g_variant_new_int32(0);
    GVariantBuilder services;
    g_variant_builder_init(&services, G_VARIANT_TYPE("as"));
    for (const auto& item : self->items) g_variant_builder_add(&services, "s", item.first.c_str());
    return g_variant_builder_end(&services);
  }

  GDBusConnection* connection_;
  GDBusNodeInfo* info_ = nullptr;
  guint registration_ = 0;
  guint ownerId_ = 0;
  bool owned_ = false;
};

// One item of a dbusmenu layout.
struct Item {
  int id = -1;
  std::string label;
  bool enabled = true;  // dbusmenu's default when the property is absent
  bool separator = false;
  bool submenu = false;
  std::vector<Item> children;
};

Item ParseItem(GVariant* layout) {
  Item item;
  GVariant* properties = nullptr;
  GVariant* children = nullptr;
  g_variant_get(layout, "(i@a{sv}@av)", &item.id, &properties, &children);
  GVariantIter iter;
  g_variant_iter_init(&iter, properties);
  const gchar* key = nullptr;
  GVariant* value = nullptr;
  while (g_variant_iter_next(&iter, "{&sv}", &key, &value)) {
    if (g_str_equal(key, "label") && g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
      item.label = g_variant_get_string(value, nullptr);
    } else if (g_str_equal(key, "enabled") && g_variant_is_of_type(value, G_VARIANT_TYPE_BOOLEAN)) {
      item.enabled = g_variant_get_boolean(value);
    } else if (g_str_equal(key, "type") && g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
      item.separator = g_str_equal(g_variant_get_string(value, nullptr), "separator");
    } else if (g_str_equal(key, "children-display") && g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
      item.submenu = g_str_equal(g_variant_get_string(value, nullptr), "submenu");
    }
    g_variant_unref(value);
  }
  GVariantIter childIter;
  g_variant_iter_init(&childIter, children);
  GVariant* child = nullptr;
  while (g_variant_iter_next(&childIter, "v", &child)) {
    item.children.push_back(ParseItem(child));
    g_variant_unref(child);
  }
  g_variant_unref(properties);
  g_variant_unref(children);
  return item;
}

// "label" for an enabled row, "(label)" for a disabled one, "-" for a separator.
std::vector<std::string> Shape(const Item& menu) {
  std::vector<std::string> shape;
  for (const Item& item : menu.children) {
    if (item.separator) {
      shape.push_back("-");
    } else {
      shape.push_back(item.enabled ? item.label : "(" + item.label + ")");
    }
  }
  return shape;
}

std::string Join(const std::vector<std::string>& parts) {
  std::string joined;
  for (const auto& part : parts) joined += (joined.empty() ? "" : " | ") + part;
  return joined;
}

const Item* FindItem(const Item& menu, int id) {
  if (menu.id == id) return &menu;
  for (const Item& child : menu.children) {
    if (const Item* found = FindItem(child, id)) return found;
  }
  return nullptr;
}

// A desktop's tray host: it shows the item's menu and sends its events.
class Host {
 public:
  explicit Host(GDBusConnection* connection) : connection_(connection) {
    subscription_ = g_dbus_connection_signal_subscribe(
        connection_, nullptr, kMenuInterface, "LayoutUpdated", "/MenuBar", nullptr,
        G_DBUS_SIGNAL_FLAGS_NONE,
        +[](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*,
            GVariant* parameters, gpointer user) {
          guint32 revision = 0;
          gint32 parent = 0;
          g_variant_get(parameters, "(ui)", &revision, &parent);
          static_cast<Host*>(user)->layoutUpdates.emplace_back(revision, parent);
        },
        this, nullptr);
  }
  Host(const Host&) = delete;
  Host& operator=(const Host&) = delete;
  ~Host() { g_dbus_connection_signal_unsubscribe(connection_, subscription_); }

  void SetItem(const std::string& service) { item_ = service; }

  std::optional<Item> Layout(int parent = 0, int depth = -1) {
    CallResult result = Call(connection_, item_, "/MenuBar", kMenuInterface, "GetLayout",
                             g_variant_new("(ii@as)", parent, depth, g_variant_new_strv(nullptr, 0)),
                             "(u(ia{sv}av))");
    if (!result.reply) {
      lastError = result.error;
      return std::nullopt;
    }
    GVariant* layout = nullptr;
    g_variant_get(result.reply, "(u@(ia{sv}av))", &revision, &layout);
    Item menu = ParseItem(layout);
    g_variant_unref(layout);
    g_variant_unref(result.reply);
    return menu;
  }

  // AboutToShow's needUpdate, or nullopt when the call failed.
  std::optional<bool> AboutToShow(int id) {
    CallResult result = Call(connection_, item_, "/MenuBar", kMenuInterface, "AboutToShow",
                             g_variant_new("(i)", id), "(b)");
    if (!result.reply) {
      lastError = result.error;
      return std::nullopt;
    }
    gboolean needUpdate = FALSE;
    g_variant_get(result.reply, "(b)", &needUpdate);
    g_variant_unref(result.reply);
    return needUpdate;
  }

  bool Event(int id, const char* event) {
    CallResult result = Call(connection_, item_, "/MenuBar", kMenuInterface, "Event",
                             g_variant_new("(isvu)", id, event, g_variant_new_int32(0), 0u), nullptr);
    if (!result.reply) {
      lastError = result.error;
      return false;
    }
    g_variant_unref(result.reply);
    return true;
  }

  std::optional<std::string> ItemProperty(const char* property) {
    CallResult result = Call(connection_, item_, "/StatusNotifierItem", "org.freedesktop.DBus.Properties",
                             "Get", g_variant_new("(ss)", "org.kde.StatusNotifierItem", property), "(v)");
    if (!result.reply) {
      lastError = result.error;
      return std::nullopt;
    }
    GVariant* value = nullptr;
    g_variant_get(result.reply, "(v)", &value);
    std::string text = g_variant_is_of_type(value, G_VARIANT_TYPE_STRING) ||
                               g_variant_is_of_type(value, G_VARIANT_TYPE_OBJECT_PATH)
                           ? g_variant_get_string(value, nullptr)
                           : std::string();
    g_variant_unref(value);
    g_variant_unref(result.reply);
    return text;
  }

  // Whether a LayoutUpdated for `parent` came after the first `since` updates.
  bool UpdatedSince(size_t since, int parent) const {
    for (size_t at = since; at < layoutUpdates.size(); ++at) {
      if (layoutUpdates[at].second == parent) return true;
    }
    return false;
  }

  std::vector<std::pair<guint32, gint32>> layoutUpdates;
  guint32 revision = 0;
  std::string lastError;

 private:
  GDBusConnection* connection_;
  std::string item_;
  guint subscription_ = 0;
};

// What a new controller reads before its first read: Loading.
nm::Snapshot Loading() {
  nm::Snapshot snapshot;
  snapshot.active = true;
  return snapshot;
}

// SdkHost's side of the tray, scripted as main.cpp wires it: the signed-in
// session, the sdk's readout through the presentation, the openings and the
// copies.
struct ScriptedSdk {
  uint64_t epoch = 7;
  bool authCurrent = true;
  // what the controller has read; Loading again at each opening
  nm::Snapshot readout = Loading();
  // every opening (true) and close (false), in order
  std::vector<bool> opens;
  // the session of every read of the rows
  std::vector<uint64_t> reads;
  std::vector<std::pair<uint64_t, std::string>> copies;
  int shows = 0;
  std::vector<nm::Link> destinations;

  static nm::Words English() {
    nm::Words words;
    words.lookup = [](const nm::Text& text) { return std::string(text.english); };
    words.more = [](int64_t count) { return std::to_string(count) + " more"; };
    words.questions = [](int64_t n) { return std::to_string(n) + (n == 1 ? " question" : " questions"); };
    words.unmerged = [](int64_t n) { return std::to_string(n) + " unmerged"; };
    words.problems = [](int64_t n) { return std::to_string(n) + (n == 1 ? " problem" : " problems"); };
    words.progress = nm::ProgramProgress;
    words.pairedTitle = [](size_t n) { return "Paired devices (" + std::to_string(n) + ")"; };
    words.store = [](const std::string& name) { return "On " + name; };
    words.sync = [](const nm::Snapshot& snapshot) {
      auto count = std::to_string(snapshot.syncWaitingCount);
      return snapshot.syncOffline ? snapshot.syncHolder + " is offline · " + count + " changes waiting"
                                  : count + " changes waiting for " + snapshot.syncHolder;
    };
    return words;
  }

  void Wire(urnw::Tray& tray) {
    tray.network_menu_auth_current = [this](uint64_t session) { return authCurrent && session == epoch; };
    tray.network_menu = [this](uint64_t session) {
      reads.push_back(session);
      if (!authCurrent || session != epoch) return nm::Menu{};
      return nm::MenuOf(readout, English());
    };
    tray.on_menu_opened = [this] {
      opens.push_back(true);
      readout = Loading();
    };
    tray.on_menu_closed = [this] { opens.push_back(false); };
    tray.on_copy = [this](uint64_t session, const std::string& text) {
      if (authCurrent && session == epoch) copies.emplace_back(session, text);
    };
    tray.on_show = [this] { ++shows; };
    tray.on_navigate = [this](uint64_t session, const nm::Link& link) {
      if (!authCurrent || session != epoch) return;
      destinations.push_back(link);
      ++shows;
    };
  }

  // the controller read `snapshot` and said so (SetNetworkMenuChangedHandler)
  void Publish(urnw::Tray& tray, const nm::Snapshot& snapshot) {
    readout = snapshot;
    tray.NetworkMenuChanged();
  }

  bool Open() const { return !opens.empty() && opens.back(); }
};

nm::Snapshot Devices() {
  nm::Snapshot snapshot = Loading();
  snapshot.loaded = true;
  snapshot.hasThisDevice = true;
  snapshot.thisDevice = nm::Device{"desk_top", "Linux", true, "client-self"};
  snapshot.peers = {
      nm::Device{"Alpha", "macOS", true, "client-a"},
      nm::Device{"beta", "Windows", true, "client-b"},
      nm::Device{"Gamma\nphone", "Android", false, "client-c"},
      nm::Device{"Delta", "", false, "client-d"},
  };
  snapshot.peerOverflowCount = 3;
  return snapshot;
}

// The id of the row labeled `label` among `menu`'s rows and its submenus' rows.
int RowId(const Item& menu, const std::string& label) {
  for (const Item& item : menu.children) {
    if (item.label == label) return item.id;
    for (const Item& child : item.children) {
      if (child.label == label) return child.id;
    }
  }
  return -1;
}

// Builds the tray, waits until the watcher took it and a host may draw it.
std::unique_ptr<urnw::Tray> StartTray(const urnw::tray_network_menu::Settings& settings,
                                      ScriptedSdk& sdk, Watcher& watcher, const std::string& name) {
  const size_t registered = watcher.items.size();
  auto tray = std::make_unique<urnw::Tray>(settings);
  sdk.Wire(*tray);
  tray->SetState(false, false, "Disconnected", true);
  tray->SetNetworkMenuSession(sdk.epoch);
  const bool available =
      WaitFor([&] { return watcher.items.size() > registered && tray->Available(); });
  Check(available, name + ": the watcher takes the icon and the tray is available",
        "items=" + std::to_string(watcher.items.size()) +
            " available=" + std::to_string(tray->Available()));
  return tray;
}

// The checks, on three connections to the bus; `bus` is the fixture's own,
// null on a session bus. The watcher, the hosts and the trays all end here,
// before their connections close.
void RunChecksOn(PrivateBus* bus, GDBusConnection* watcherConnection,
                 GDBusConnection* hostConnection, GDBusConnection* otherConnection) {
  Watcher watcher(watcherConnection);
  if (!watcher.Register() || !watcher.Own()) {
    std::printf("watcher: could not own %s\n", kWatcherName);
    std::_Exit(2);
  }
  Host host(hostConnection);
  Host other(otherConnection);
  ScriptedSdk sdk;

  // A click shown before the close is taken long after it; a close is the host's.
  urnw::tray_network_menu::Settings settings = urnw::tray_network_menu::DefaultSettings();
  settings.closedClickMs = 60 * 60 * 1000;
  auto tray = StartTray(settings, sdk, watcher, "register");
  const std::string service = "org.kde.StatusNotifierItem-" + std::to_string(::getpid()) + "-1";
  Check(!watcher.items.empty() && watcher.items.back().first == service,
        "register: the item registers under its well-known name",
        watcher.items.empty() ? "none" : watcher.items.back().first);
  host.SetItem(service);
  other.SetItem(service);
  Check(host.ItemProperty("Menu") == std::optional<std::string>("/MenuBar"),
        "register: the item names its menu", host.lastError);

  // Before any opening the devices read Loading, and nothing is read.
  {
    const auto menu = host.Layout();
    const std::string want = "(Disconnected) | Devices | - | Connect | - | Show URnetwork | Quit";
    Check(menu && Join(Shape(*menu)) == want, "closed: the menu reads Loading and today's items",
          menu ? Join(Shape(*menu)) : host.lastError);
    const Item* devices = menu ? FindItem(*menu, kIdDevices) : nullptr;
    Check(devices && devices->submenu && Join(Shape(*devices)) == "(Loading...)",
          "closed: Devices is a submenu reading Loading",
          devices ? Join(Shape(*devices)) : "no Devices");
    Check(sdk.opens.empty() && sdk.reads.empty(), "closed: fetching the layout opens and reads nothing");
    tray->NetworkMenuChanged();
    Check(sdk.reads.empty(), "closed: a change while the menu is closed reads nothing");
  }

  // Open: AboutToShow on the root opens the menu, and a readout lays it out.
  int alpha = -1, beta = -1, gamma = -1, delta = -1, own = -1;
  {
    const auto needUpdate = host.AboutToShow(0);
    Check(needUpdate.has_value() && sdk.Open() && sdk.reads == std::vector<uint64_t>{sdk.epoch},
          "open: AboutToShow on the root opens the menu and reads its session's rows", host.lastError);
    const size_t before = host.layoutUpdates.size();
    sdk.Publish(*tray, Devices());
    Check(WaitFor([&] { return host.UpdatedSince(before, 0) && host.UpdatedSince(before, kIdDevices); }),
          "open: a readout tells the host the root and Devices changed");
    const auto menu = host.Layout();
    const std::string wantRoot =
        "(Disconnected) | (This device) | desk__top — Linux | Devices | - | Connect | - | Show URnetwork | Quit";
    Check(menu && Join(Shape(*menu)) == wantRoot,
          "order: this device's row follows its header, its mnemonic escaped",
          menu ? Join(Shape(*menu)) : host.lastError);
    const Item* devices = menu ? FindItem(*menu, kIdDevices) : nullptr;
    const std::string wantDevices =
        "Alpha — macOS | beta — Windows | - | (Offline) | Gamma phone — Android | Delta | - | (3 more)";
    Check(devices && Join(Shape(*devices)) == wantDevices,
          "order: Devices lists online devices, then Offline, then offline devices, then the rest's count",
          devices ? Join(Shape(*devices)) : "no Devices");
    if (menu) {
      alpha = RowId(*menu, "Alpha — macOS");
      beta = RowId(*menu, "beta — Windows");
      gamma = RowId(*menu, "Gamma phone — Android");
      delta = RowId(*menu, "Delta");
      own = RowId(*menu, "desk__top — Linux");
      const std::set<int> ids{alpha, beta, gamma, delta, own, RowId(*menu, "This device"),
                              RowId(*menu, "Offline"), RowId(*menu, "3 more")};
      Check(ids.size() == 8 && *ids.begin() >= 100 && FindItem(*menu, kIdConnectionStatus) &&
                !FindItem(*menu, kIdListeners),
            "order: the network's rows take their own ids past the fixed rows");
    }
  }

  // Stable slots: a renamed device takes a new id; the others keep theirs.
  {
    nm::Snapshot renamed = Devices();
    renamed.peers[0].name = "Alpha Two";
    const size_t before = host.layoutUpdates.size();
    sdk.Publish(*tray, renamed);
    const auto menu = host.Layout();
    Check(menu && RowId(*menu, "beta — Windows") == beta && RowId(*menu, "Delta") == delta &&
              RowId(*menu, "desk__top — Linux") == own,
          "slots: unchanged rows keep their ids across a readout");
    const int alphaTwo = menu ? RowId(*menu, "Alpha Two — macOS") : -1;
    Check(alphaTwo >= 100 && alphaTwo != alpha, "slots: a renamed device's row takes a new id");
    Check(host.UpdatedSince(before, kIdDevices) && !host.UpdatedSince(before, 0),
          "slots: a change among the other devices updates Devices, not the root");
    // the old id belongs to a row no longer in the menu; the click ends the
    // opening, as every click of its host does
    const size_t copies = sdk.copies.size();
    host.Event(alpha, "clicked");
    Check(alpha >= 100 && sdk.copies.size() == copies && !sdk.Open(),
          "slots: the renamed row's old id copies nothing, and the click closes the menu");
    // open again: a closed menu's rows take new ids when it opens
    host.AboutToShow(0);
    sdk.Publish(*tray, renamed);
    const auto reopened = host.Layout();
    Check(sdk.Open() && reopened && RowId(*reopened, "beta — Windows") >= 100 &&
              RowId(*reopened, "beta — Windows") != beta,
          "slots: reopened, the rows take ids of their own");
    beta = reopened ? RowId(*reopened, "beta — Windows") : -1;
    alpha = reopened ? RowId(*reopened, "Alpha Two — macOS") : -1;
  }

  // Another host's click copies nothing, even on a row the opener was shown.
  {
    const size_t copies = sdk.copies.size();
    Check(other.Event(beta, "clicked") && sdk.copies.size() == copies && sdk.Open(),
          "click: another host's click copies nothing and leaves the menu open", other.lastError);
  }

  // A row the opener never fetched copies nothing: another host read it.
  {
    nm::Snapshot more = Devices();
    more.peers[0].name = "Alpha Two";
    more.peers.insert(more.peers.begin() + 2, nm::Device{"Epsilon", "iOS", true, "client-e"});
    sdk.Publish(*tray, more);
    const auto seenByOther = other.Layout();
    const int epsilon = seenByOther ? RowId(*seenByOther, "Epsilon — iOS") : -1;
    const size_t copies = sdk.copies.size();
    Check(epsilon >= 100 && host.Event(epsilon, "clicked") && sdk.copies.size() == copies,
          "click: a row the opening host was never shown copies nothing",
          "epsilon=" + std::to_string(epsilon));
    // shown, it copies
    host.AboutToShow(0);
    sdk.Publish(*tray, more);
    const auto shown = host.Layout();
    const int shownEpsilon = shown ? RowId(*shown, "Epsilon — iOS") : -1;
    Check(shownEpsilon >= 100 && host.Event(shownEpsilon, "clicked") && sdk.copies.size() == copies + 1 &&
              sdk.copies.back() == std::make_pair(sdk.epoch, std::string("client-e")),
          "click: a shown row's click copies its address for the session");
    Check(!sdk.Open(), "click: a copy closes the menu");
  }

  // Close the root: the devices go back to Loading; a shown row's click still
  // lands within the click window.
  {
    host.AboutToShow(0);
    sdk.Publish(*tray, Devices());
    const auto menu = host.Layout();
    const int shownBeta = menu ? RowId(*menu, "beta — Windows") : -1;
    host.Event(kIdDevices, "opened");
    host.Event(kIdDevices, "closed");
    Check(sdk.Open(), "close: closing Devices inside the open root keeps the menu open");
    const size_t before = host.layoutUpdates.size();
    host.Event(0, "closed");
    Check(!sdk.Open(), "close: closing the root closes the menu");
    Check(WaitFor([&] { return host.UpdatedSince(before, 0); }),
          "close: the host is told to fetch the closed menu");
    const auto closed = host.Layout();
    const Item* devices = closed ? FindItem(*closed, kIdDevices) : nullptr;
    Check(devices && Join(Shape(*devices)) == "(Loading...)",
          "close: a closed menu reads Loading again", devices ? Join(Shape(*devices)) : "no Devices");
    const size_t copies = sdk.copies.size();
    Check(host.Event(shownBeta, "clicked") && sdk.copies.size() == copies + 1 &&
              sdk.copies.back().second == "client-b",
          "close: the click that closed the popup still copies the row it showed");
    const size_t after = sdk.copies.size();
    host.Event(shownBeta, "clicked");
    Check(sdk.copies.size() == after, "close: the window ends with that click");
  }

  // Listeners (D3): a submenu beside Devices while sidecar has listeners; an
  // entry copies once shown, "Review in app" opens the app, and a change among
  // the listeners updates Listeners alone.
  {
    host.AboutToShow(0);
    nm::Snapshot listening = Devices();
    listening.listenersState = nm::kListenersShown;
    nm::ListenerGroup own;
    own.deviceName = "desk_top";
    own.thisDevice = true;
    own.entries = {{"100.88.1.20:5432", "postgres", "reachable", "", "100.88.1.20:5432"}};
    nm::ListenerGroup peer;
    peer.deviceName = "build";
    peer.reviewInApp = true;
    listening.listenerGroups = {own, peer};
    sdk.Publish(*tray, listening);
    const auto menu = host.Layout();
    const Item* listeners = menu ? FindItem(*menu, kIdListeners) : nullptr;
    const std::string want = "(This device) | 100.88.1.20:5432 (postgres) | - | (build) | Review in app";
    Check(listeners && listeners->submenu && listeners->label == "Listeners" &&
              Join(Shape(*listeners)) == want,
          "listeners: a Listeners submenu lists each device's entries",
          listeners ? Join(Shape(*listeners)) : "no Listeners");
    Check(menu && Join(Shape(*menu)) ==
                      "(Disconnected) | (This device) | desk__top — Linux | Devices | Listeners | - | "
                      "Connect | - | Show URnetwork | Quit",
          "listeners: Listeners follows Devices", menu ? Join(Shape(*menu)) : host.lastError);
    const int entry = menu ? RowId(*listeners, "100.88.1.20:5432 (postgres)") : -1;
    const int review = menu ? RowId(*listeners, "Review in app") : -1;
    const int shows = sdk.shows;
    const size_t copies = sdk.copies.size();
    Check(review >= 100 && host.Event(review, "clicked") && sdk.shows == shows + 1 &&
              sdk.copies.size() == copies,
          "listeners: Review in app opens the app and copies nothing");
    host.AboutToShow(0);
    sdk.Publish(*tray, listening);
    const auto again = host.Layout();
    const int entryAgain = again ? RowId(*again, "100.88.1.20:5432 (postgres)") : -1;
    const size_t before = host.layoutUpdates.size();
    listening.listenerGroups[0].entries[0].description = "db";
    sdk.Publish(*tray, listening);
    // the signals come in the order sent: root and Devices would come first
    Check(WaitFor([&] { return host.UpdatedSince(before, kIdListeners); }) && !host.UpdatedSince(before, 0) &&
              !host.UpdatedSince(before, kIdDevices),
          "listeners: a change among the listeners updates Listeners alone");
    host.Layout();
    Check(entry >= 100 && entryAgain >= 100 && host.Event(entryAgain, "clicked") &&
              sdk.copies.size() == copies,
          "listeners: an entry changed since it was shown copies nothing");
    host.AboutToShow(0);
    sdk.Publish(*tray, listening);
    const auto shown = host.Layout();
    const int db = shown ? RowId(*shown, "100.88.1.20:5432 (db)") : -1;
    Check(db >= 100 && host.Event(db, "clicked") && sdk.copies.size() == copies + 1 &&
              sdk.copies.back().second == "100.88.1.20:5432",
          "listeners: a shown entry's click copies its address");
    host.Event(0, "closed");
  }

  // A menu target grants no pairing permission. Only the app can open
  // pairing, select a live peer and answer the exact number still on screen.
  {
    using namespace urnw::networkpage;
    nlohmann::json state{
        {"status", {{"mode", "island"}, {"holder_this", true}}},
        {"pairings", nlohmann::json::array()},
        {"candidates", {{{"sidecar_id", "peer"}, {"state", "live"}}}}};
    const PairAction open{PairAct::Open, {}, {}, {}};
    const PairAction start{PairAct::Start, "peer", {}, {}};
    Check(!Permitted(state, open), "pair: raw storage rows give the app no controls");
    auto& controls = state["pairing_controls"];
    controls = {{"open", false}, {"actions", nlohmann::json::object()}, {"candidates", nlohmann::json::array()}};
    Check(Permitted(state, open) && !Permitted(state, start), "pair: the app first opens its pairing window");
    controls["open"] = true;
    Check(!Permitted(state, start), "pair: no button for a cached candidate absent from the controls");
    controls["candidates"] = {"peer"};
    Check(!Permitted(state, open) && Permitted(state, start), "pair: a live candidate is selectable");
    controls["candidates"] = nlohmann::json::array();
    controls["actions"]["pair"] = "start";
    state["pairings"] = {{{"peer_id", "peer"}, {"pairing_id", "pair"}, {"state", "incoming"}}};
    Check(Permitted(state, {PairAct::Start, "peer", "pair", {}}) && !Permitted(state, start),
          "pair: accepting an incoming offer requires the offer still shown");
    auto& pair = state["pairings"][0];
    const std::string line = "12345 67890 12345 67890";
    const std::string number = line + "\n" + line + "\n" + line;
    const PairAction match{PairAct::Match, "peer", "pair", number};
    const PairAction mismatch{PairAct::Mismatch, "peer", "pair", number};
    pair["number"] = number;
    controls["actions"]["pair"] = "compare";
    pair["state"] = "confirming";
    Check(Permitted(state, match) && Permitted(state, mismatch) && !SafetyNumber("12345"),
          "pair: compare the full number on both devices");
    pair["number"] = "67890" + number.substr(5);
    Check(!Permitted(state, match) && !Permitted(state, mismatch), "pair: a changed number retires both answers");
    pair["number"] = number;
    controls["actions"].erase("pair");
    const PairAction unpair{PairAct::Unpair, "peer", "pair", {}};
    Check(!Permitted(state, match) && !Permitted(state, unpair), "pair: local approval still waits on the peer");
    controls["actions"]["pair"] = "unpair";
    pair["state"] = "paired";
    controls["open"] = false;
    Check(Permitted(state, unpair) && !Permitted(state, match), "pair: a standing pairing offers Unpair");
    pair["state"] = "ended";
    Check(Permitted(state, unpair), "pair: app offers Unpair when a revocation needs local confirmation");
    controls["actions"].erase("pair");
    Check(!Permitted(state, unpair), "pair: no action after the sdk retires the revocation");
    controls["actions"]["pair"] = "unpair";
    pair["peer_id"] = "other";
    Check(!Permitted(state, unpair), "pair: a different peer invalidates the button");
    state.erase("pairing_controls");
    Check(!Permitted(state, unpair) && !Permitted(state, open), "pair: designating an indexer retires pairing");
  }

  // Community links are scoped to their session and the host shown the row.
  {
    host.AboutToShow(0);
    auto island = Devices();
    island.showPairDevice = true;
    island.peers[0].paired = true;
    sdk.Publish(*tray, island);
    const auto shown = host.Layout();
    const int pair = shown ? RowId(*shown, "Pair a device…") : -1;
    const auto before = sdk.destinations.size();
    Check(pair >= 100 && other.Event(pair, "clicked") && sdk.destinations.size() == before && sdk.Open(),
          "island: another host cannot open Paired devices");
    Check(host.Event(pair, "clicked") && sdk.destinations.size() == before + 1 &&
              sdk.destinations.back().screen == nm::Screen::PairedDevices && !sdk.Open(),
          "island: Pair a device opens Paired devices");
    host.AboutToShow(0);
    auto network = Devices();
    network.showSyncStatus = true;
    network.syncHolder = "test store";
    network.syncWaitingCount = 12;
    sdk.Publish(*tray, network);
    const auto menu = host.Layout();
    const int sync = menu ? RowId(*menu, "12 changes waiting for test store") : -1;
    Check(sync >= 100 && host.Event(sync, "clicked") && sdk.destinations.size() == before + 2 &&
              sdk.destinations.back().screen == nm::Screen::Storage, "network: sync opens Storage");
  }

  // The app can review only the current listeners:publish text. A
  // per-device publication needs its own choice after acknowledgment.
  {
    using namespace urnw::networkpage;
    nlohmann::json list{{"v", 1}, {"disclosure", "required"}, {"disclosure_version", 3}};
    const nlohmann::json policy{{"policy_version", 5}, {"disclosures",
        {{{"id", "listeners:publish"}, {"version", 3}, {"revision", 2}, {"locale", "en"},
          {"scope", "person"}, {"asks", true},
          {"summary", "A test notice"}, {"asks_text", "Before publishing"},
          {"exposed", {"endpoint"}}, {"private", {"other"}}}}}};
    auto shown = PublicationOf(list, policy);
    Check(shown && shown->version == 3 && shown->revision == 2 && shown->locale == "en" &&
              shown->exposed.size() == 1 && shown->privateItems.size() == 1,
          "bridge: review the complete current personal disclosure");
    auto otherPolicy = policy;
    auto& text = otherPolicy.at("disclosures").at(0);
    text["scope"] = "network";
    Check(!PublicationOf(list, otherPolicy), "bridge: no personal approval of a network disclosure");
    text.erase("scope");
    Check(!PublicationOf(list, otherPolicy), "bridge: no approval with unread scope");
    text["scope"] = "person";
    text["exposed"] = nullptr;
    Check(!PublicationOf(list, otherPolicy), "bridge: no approval with unread exposure details");
    nlohmann::json entry{{"kind", "socket"}, {"proto", "tcp"}, {"port", 8432}};
    Check(ReviewEndpoint(entry) == "tcp:8432", "bridge: first review shows the port before claiming an address");
    entry["address"] = "192.0.2.55:8432";
    Check(ReviewEndpoint(entry) == "192.0.2.55:8432", "bridge: review keeps the assigned address");
    list["disclosure_version"] = 4;
    Check(!PublicationOf(list, policy), "bridge: no stale consent after the list advances");
    nlohmann::json device{{"whose", "this_device"}, {"withheld", "device"},
                          {"entries", nlohmann::json::array()}};
    Check(!MayPublish(list, device), "bridge: a pending disclosure blocks publication");
    list["disclosure"] = "acknowledged";
    Check(MayPublish(list, device), "bridge: publication still requires its own button in the app");
    device["whose"] = "own";
    Check(!MayPublish(list, device), "bridge: no publication decision on behalf of a peer");
  }

  // T13 takes a fresh, uncapped library and opens by identity. T14
  // accepts a status only for that program, with the tray's progress words.
  {
    using namespace urnw::networkpage;
    nlohmann::json all = nlohmann::json::array();
    for (int i = 0; i < 27; ++i) all.push_back({{"id", std::to_string(i)}, {"name", "Program"}});
    const nlohmann::json view{{"running", {all[2]}}, {"scheduled", {all[2], all[1]}},
                              {"favorites", {all[1], all[0]}}, {"recent", {all[3]}}, {"all", all}};
    const auto library = ProgramsOf(view);
    Check(library.size() == 27 && library[0].program.at("id") == "2" &&
              library[1].section == "scheduled" && library[2].section == "favorites" &&
              library[3].section == "recent" && library.back().program.at("id") == "26",
          "programs: the app shows every library item once in section order");
    const nlohmann::json status{{"v", 1}, {"program", "2"}, {"busy", "working"}, {"needs_you", 1},
        {"progress", {{"kind", "count"}, {"done", 10}, {"failed", 1}, {"skipped", 1},
                      {"total", 20}, {"unit", "files"}, {"time_left_s", 600}}}};
    Check(nm::ProgramProgress(ProgramOf("2", status)) ==
              "12 of 20 files · 1 failed · about 10 min left · Needs you (1)",
          "programs: app progress uses the selected program's current count and time");
    // a run without a plan says what it did so far, and never that it has no goal
    nlohmann::json planless{{"v", 1}, {"program", "2"}, {"busy", "working"}, {"needs_you", 1},
        {"progress", {{"kind", "none"}, {"open", 2}}},
        {"counts", {{"v", 1}, {"files", {{"read", 12}, {"written", 3}, {"open", 1}}},
                    {"tool_calls", 41}, {"approvals_waiting", 1}, {"approvals_given", 2}}}};
    Check(nm::ProgramProgress(ProgramOf("2", planless)) ==
              "12 files read · 3 written · 1 open now · 41 tool calls · 1 approval waiting · "
              "2 agents running · Needs you (1)",
          "programs: a run without a plan says what it did");
    planless["counts"]["files"] = nullptr;
    planless["progress"]["ended"] = "done";
    planless["needs_you"] = 0;
    Check(nm::ProgramProgress(ProgramOf("2", planless)) ==
              "Done · 41 tool calls · 1 approval waiting",
          "programs: how it ended comes first, and files that nobody counted are left out");
    planless["counts"]["v"] = 2;
    planless["progress"] = {{"kind", "none"}, {"open", 0}};
    Check(nm::ProgramProgress(ProgramOf("2", planless)) == "Working",
          "programs: counts of another version, or none, leave its state");
    bool refused = false;
    try {
      ProgramOf("3", status);
    } catch (const std::invalid_argument&) {
      refused = true;
    }
    Check(refused, "programs: a different program's status never replaces this one");
  }

  // D4 follows Listeners. Distinct program ids retire stale click targets
  // even if the text still matches, and a click never copies an address.
  {
    host.AboutToShow(0);
    auto current = Devices();
    current.listenersState = nm::kListenersLoading;
    current.programsState = nm::kProgramsShown;
    nm::Program review;
    review.id = "review-id";
    review.name = "Review";
    review.busy = "working";
    review.progressKind = "steps";
    review.finished = 12;
    review.total = 20;
    review.hasTimeLeft = true;
    review.timeLeftSeconds = 600;
    review.needsYouCount = 2;
    nm::Program tasks;
    tasks.name = "Tasks";
    tasks.id = "tasks-id";
    tasks.busy = "waiting";
    tasks.progressKind = "open_ended";
    tasks.open = 5;
    nm::Program planless;
    planless.name = "Upgrade";
    planless.id = "upgrade-id";
    planless.busy = "working";
    planless.progressKind = "none";
    planless.counts = urnw::RunCounts{true, 0, 3, 0, 1, 0, 0, 0};
    current.programs = {review, tasks, planless};
    sdk.Publish(*tray, current);
    const auto menu = host.Layout();
    const auto* programs = menu ? FindItem(*menu, kIdPrograms) : nullptr;
    const std::string name = "● Review — 12 of 20 · about 10 min left · Needs you (2)";
    Check(programs && programs->submenu && programs->label == "Programs" &&
              Join(Shape(*programs)) ==
                  name + " | ◐ Tasks — 5 open | ● Upgrade — 3 files written · 1 tool call" &&
              Join(Shape(*menu)).find("Devices | Listeners | Programs | - | Connect") != std::string::npos,
          "programs: order, busy dots, localized progress, remaining time and Needs you",
          programs ? Join(Shape(*programs)) : "no Programs");
    const int stale = programs ? RowId(*programs, name) : -1;
    const size_t changes = host.layoutUpdates.size();
    const size_t openings = sdk.destinations.size();
    const size_t copies = sdk.copies.size();
    current.programs[0].id = "different-id";
    sdk.Publish(*tray, current);
    Check(WaitFor([&] { return host.UpdatedSince(changes, kIdPrograms); }) &&
              !host.UpdatedSince(changes, 0) && !host.UpdatedSince(changes, kIdListeners),
          "programs: new id updates Programs alone");
    Check(stale >= 100 && host.Event(stale, "clicked") && sdk.destinations.size() == openings,
          "programs: retired id cannot open an identically named program");
    host.AboutToShow(0);
    sdk.Publish(*tray, current);
    const auto fresh = host.Layout();
    const int selected = fresh ? RowId(*fresh, name) : -1;
    Check(selected >= 100 && host.Event(selected, "clicked") && sdk.destinations.size() == openings + 1 &&
              sdk.destinations.back().screen == nm::Screen::Program &&
              sdk.destinations.back().programId == "different-id" && sdk.copies.size() == copies,
          "programs: opens the selected program in the app");
    host.AboutToShow(0);
    current.programOverflowCount = 7;
    sdk.Publish(*tray, current);
    const auto overflow = host.Layout();
    const int more = overflow ? RowId(*overflow, "7 more") : -1;
    host.Event(kIdPrograms, "opened");
    host.Event(kIdPrograms, "closed");
    Check(sdk.Open() && more >= 100 && host.Event(more, "clicked") && sdk.destinations.size() == openings + 2 &&
              sdk.destinations.back().screen == nm::Screen::Programs && sdk.copies.size() == copies,
          "programs: closing the submenu leaves the root open and N more opens Programs");
  }

  // The real network-page predicates run over synthetic SDK responses.
  {
    using namespace urnw::networkpage;
    const std::string revision(32, 'b');
    const std::string digest(64, 'c');
    ThreadData row = {{"id", std::string(32, 'a')}, {"revision", revision}, {"title", "Fix branch"},
                      {"kind", "work"}, {"state", "open"}, {"waitsOn", "person"}, {"amber", true}};
    ThreadData review = {{"cursor", digest}, {"questions", 0}, {"work", 1}, {"problems", 0}, {"amber", true},
                         {"groups", ThreadData::array({{{"name", "app"}, {"kind", "repository"},
                                                       {"rows", ThreadData::array({row})}}})}};
    const auto counts = ThreadSnapshot(review);
    Check(counts.threadWork == 1 && counts.threadAmber && ThreadCanReview(row),
          "threads: the session's review uses the exact work and warning");
    review.at("groups").at(0).at("rows").push_back(row);
    bool invalid = false;
    try {
      (void)ThreadSnapshot(review);
    } catch (const std::exception&) {
      invalid = true;
    }
    Check(invalid, "threads: duplicate rows cannot become two actions");
    row["what"] = "redacted";
    const bool privateRow = !ThreadCanReview(row);
    row["what"] = "editor draft";
    Check(privateRow && !ThreadCanReview(row), "threads: private rows cannot use a generic action");
    ThreadData sheet = {{"title", "Finish work"}, {"digest", digest}, {"revision", revision}};
    Check(ThreadCanConfirm(sheet, revision) && !ThreadCanConfirm(sheet, std::string(32, 'e')),
          "threads: confirmation binds the displayed revision");
    sheet["blocked"] = "offline";
    Check(!ThreadCanConfirm(sheet, revision), "threads: no action while unavailable");
    sheet.erase("blocked");
    sheet["need"] = "practice";
    Check(!ThreadCanConfirm(sheet, revision), "threads: missing practice requires another review");
    sheet.erase("need");
    sheet.erase("digest");
    Check(!ThreadCanConfirm(sheet, revision), "threads: a sheet with no digest never grants consent");
  }

  // D1 retains the quiet zero and only opens a fresh, app-owned T35.
  {
    host.AboutToShow(0);
    auto current = Devices();
    current.listenersState = nm::kListenersLoading;
    current.programsState = nm::kProgramsLoading;
    current.threadsState = "ready";
    current.threadVersion = 1;
    current.threadQuestions = 2;
    current.threadWork = 3;
    current.threadAmber = true;
    const size_t openings = sdk.destinations.size();
    const size_t copies = sdk.copies.size();
    sdk.Publish(*tray, current);
    auto first = host.Layout();
    const std::string label = "🟠 2 questions · 3 unmerged";
    const int stale = first ? RowId(*first, label) : -1;
    Check(stale >= 100 && Join(Shape(*first)).find(
              "Devices | Listeners | Programs | " + label + " | - | Connect") != std::string::npos,
          "threads: amber counts follow Programs and precede the actions");
    const size_t changes = host.layoutUpdates.size();
    ++current.threadVersion;
    sdk.Publish(*tray, current);
    Check(WaitFor([&] { return host.UpdatedSince(changes, 0); }) &&
              !host.UpdatedSince(changes, kIdPrograms) && !host.UpdatedSince(changes, kIdListeners),
          "threads: changed work with equal counts updates the root alone");
    Check(host.Event(stale, "clicked") && sdk.destinations.size() == openings,
          "threads: stale revision cannot open a destination");
    host.AboutToShow(0);
    current.threadAmber = false;
    ++current.threadVersion;
    sdk.Publish(*tray, current);
    const auto fresh = host.Layout();
    const int selected = fresh ? RowId(*fresh, "2 questions · 3 unmerged") : -1;
    Check(selected >= 100 && host.Event(selected, "clicked") && sdk.destinations.size() == openings + 1 &&
              sdk.destinations.back().screen == nm::Screen::Threads &&
              sdk.destinations.back().threadVersion == current.threadVersion &&
              sdk.destinations.back().lines.empty() && sdk.copies.size() == copies,
          "threads: a new commit clears amber, click only opens T35");
    host.AboutToShow(0);
    current.threadQuestions = current.threadWork = 0;
    ++current.threadVersion;
    sdk.Publish(*tray, current);
    const auto zero = host.Layout();
    const int quiet = zero ? RowId(*zero, "Left open") : -1;
    Check(quiet >= 100 && host.Event(quiet, "clicked") && sdk.destinations.size() == openings + 2 &&
              sdk.destinations.back().screen == nm::Screen::Threads && sdk.copies.size() == copies,
          "threads: three zeros say only where to look, and open the review of dropped work");
  }

  // Devices opened alone closes with Devices.
  {
    host.Event(kIdDevices, "opened");
    Check(sdk.Open(), "submenu: Devices opened alone opens the menu");
    host.Event(kIdDevices, "closed");
    Check(!sdk.Open(), "submenu: closing Devices then closes it");
  }

  // A stale session's devices leave the menu.
  {
    host.AboutToShow(0);
    sdk.Publish(*tray, Devices());
    const auto shown = host.Layout();
    const int shownAlpha = shown ? RowId(*shown, "Alpha — macOS") : -1;
    sdk.authCurrent = false;
    const auto stale = host.Layout();
    Check(stale && Join(Shape(*stale)) == "Connect | - | Show URnetwork | Quit" && !sdk.Open(),
          "session: a session no longer current leaves today's items only",
          stale ? Join(Shape(*stale)) : host.lastError);
    const size_t copies = sdk.copies.size();
    host.Event(shownAlpha, "clicked");
    Check(sdk.copies.size() == copies, "session: its rows copy nothing");
    sdk.authCurrent = true;
    sdk.epoch += 1;
    tray->SetNetworkMenuSession(sdk.epoch);
    const size_t reads = sdk.reads.size();
    host.AboutToShow(0);
    sdk.Publish(*tray, Devices());
    const auto next = host.Layout();
    bool newSessionOnly = sdk.reads.size() > reads;
    for (size_t at = reads; at < sdk.reads.size(); ++at) newSessionOnly &= sdk.reads[at] == sdk.epoch;
    Check(newSessionOnly && next && RowId(*next, "Alpha — macOS") >= 100 &&
              RowId(*next, "Alpha — macOS") != shownAlpha,
          "session: the next session's rows are read for it, under ids of their own");
    host.Event(0, "closed");
  }

  // The watcher going away closes the menu; its return takes the icon again.
  {
    host.AboutToShow(0);
    const size_t registered = watcher.items.size();
    watcher.Release();
    Check(WaitFor([&] { return !tray->Available(); }) && !sdk.Open(),
          "watcher: losing the watcher closes the menu and the icon is off the tray");
    watcher.Own();
    Check(WaitFor([&] { return watcher.items.size() > registered && tray->Available(); }),
          "watcher: a new watcher takes the icon again");
  }
  host.AboutToShow(0);
  const bool openBeforeTeardown = sdk.Open();
  tray.reset();
  Check(openBeforeTeardown && !sdk.Open(), "teardown: a tray going away closes its open menu");

  // With no click window, nothing is taken after a close.
  {
    ScriptedSdk quick;
    urnw::tray_network_menu::Settings noWindow = urnw::tray_network_menu::DefaultSettings();
    noWindow.closedClickMs = 0;
    auto second = StartTray(noWindow, quick, watcher, "no click window");
    host.AboutToShow(0);
    quick.Publish(*second, Devices());
    const auto menu = host.Layout();
    const int shownBeta = menu ? RowId(*menu, "beta — Windows") : -1;
    host.Event(0, "closed");
    host.Event(shownBeta, "clicked");
    Check(shownBeta >= 100 && quick.copies.empty(),
          "no click window: a click after the close copies nothing");
  }

  // An opening its host never closes ends by itself.
  {
    ScriptedSdk forgetful;
    urnw::tray_network_menu::Settings shortOpen = urnw::tray_network_menu::DefaultSettings();
    shortOpen.openMs = 1;
    auto third = StartTray(shortOpen, forgetful, watcher, "open deadline");
    host.AboutToShow(0);
    // its 1 ms can pass before AboutToShow's answer: the first call is the opening
    Check(!forgetful.opens.empty() && forgetful.opens.front(), "open deadline: the menu opens");
    Check(WaitFor([&] { return !forgetful.Open(); }), "open deadline: an opening with no close ends");
  }

  // Inside a Flatpak the sandbox's bus proxy refuses the item's hyphenated
  // name, and the item registers under its connection's unique name.
  if (!bus) {
    std::printf("skip: unique name: only the fixture's own bus refuses a name\n");
  } else {
    bus->Refuse(service);
    ScriptedSdk sandboxed;
    const size_t registered = watcher.items.size();
    auto fourth = StartTray(urnw::tray_network_menu::DefaultSettings(), sandboxed, watcher, "unique name");
    const bool unique = watcher.items.size() > registered &&
                        g_dbus_is_unique_name(watcher.items.back().first.c_str()) &&
                        watcher.items.back().first == watcher.items.back().second;
    Check(unique, "unique name: the item registers under its connection's unique name",
          watcher.items.empty() ? "none" : watcher.items.back().first);
    if (unique) {
      host.SetItem(watcher.items.back().first);
      const auto needUpdate = host.AboutToShow(0);
      sandboxed.Publish(*fourth, Devices());
      const auto menu = host.Layout();
      Check(needUpdate.has_value() && menu && RowId(*menu, "Alpha — macOS") >= 100,
            "unique name: its menu opens and lists the devices", host.lastError);
      host.Event(0, "closed");
    }
  }
}

void RunChecks(const std::string& address, PrivateBus* bus) {
  GDBusConnection* watcherConnection = Connect(address);
  GDBusConnection* hostConnection = Connect(address);
  GDBusConnection* otherConnection = Connect(address);
  if (!watcherConnection || !hostConnection || !otherConnection) std::_Exit(2);
  RunChecksOn(bus, watcherConnection, hostConnection, otherConnection);
  for (GDBusConnection* connection : {watcherConnection, hostConnection, otherConnection}) {
    g_dbus_connection_close_sync(connection, nullptr, nullptr);
    g_object_unref(connection);
  }
}

}  // namespace

int main(int argc, char** argv) {
  bool sessionBus = false;
  std::string busDir;
  for (int at = 1; at < argc; ++at) {
    const std::string arg = argv[at];
    if (arg == "--session-bus") {
      sessionBus = true;
    } else if (arg == "--bus-dir" && at + 1 < argc) {
      busDir = argv[++at];
    } else {
      std::printf("usage: %s (--bus-dir <dir> | --session-bus)\n", argv[0]);
      return 2;
    }
  }
  PrivateBus bus;
  std::string address;
  if (sessionBus) {
    const char* session = g_getenv("DBUS_SESSION_BUS_ADDRESS");
    if (!session || !*session) {
      std::printf("--session-bus: DBUS_SESSION_BUS_ADDRESS is not set\n");
      return 2;
    }
    address = session;
    std::printf("bus: the session bus\n");
  } else {
    if (busDir.empty() || !bus.Start(busDir)) return 2;
    address = bus.Address();
    // the tray takes the session bus; here that is the private bus
    g_setenv("DBUS_SESSION_BUS_ADDRESS", address.c_str(), TRUE);
    std::printf("bus: private, at %s\n", address.c_str());
  }
  GDBusConnection* session = SessionConnection();
  if (!session) return 2;
  RunChecks(address, sessionBus ? nullptr : &bus);
  g_dbus_connection_close_sync(session, nullptr, nullptr);
  g_object_unref(session);
  bus.Stop();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
