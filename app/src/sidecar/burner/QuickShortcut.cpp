// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/QuickShortcut.hpp"

#include <utility>

#include "AppPrefs.hpp"
#include "I18n.hpp"
#include "InstanceHandover.hpp"
#include "sidecar/burner/QuickLoginRules.hpp"

namespace urnw::sidecar::burner {
namespace {

constexpr const char* kPortal = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char* kShortcuts = "org.freedesktop.portal.GlobalShortcuts";
constexpr const char* kRequest = "org.freedesktop.portal.Request";
constexpr const char* kSession = "org.freedesktop.portal.Session";
// How a program outside a sandbox says which app it is. Portals before 1.19 don't have it,
// and go by the scope that the desktop started the program in.
constexpr const char* kRegistry = "org.freedesktop.host.portal.Registry";

constexpr const char* kId = "find-login";
constexpr const char* kKeys = "CTRL+ALT+l";
constexpr const char* kPref = "quick_login_shortcut";

GVariant* Options(const std::string& token, const char* name = "handle_token") {
  GVariantBuilder options;
  g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
  if (!token.empty()) {
    g_variant_builder_add(&options, "{sv}", name, g_variant_new_string(token.c_str()));
  }
  return g_variant_builder_end(&options);
}

}  // namespace

QuickShortcut::QuickShortcut(std::function<void(const std::string&)> pressed)
    : pressed_(std::move(pressed)), ending_(g_cancellable_new()) {
  gchar* address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (!address) {
    state_ = State::Missing;
    return;
  }
  // a connection of its own: the portal takes the app's name before anything else that a
  // connection asks of it, and GTK asks it for settings on the shared one
  struct Held {
    QuickShortcut* self;
    std::weak_ptr<bool> alive;
  };
  g_dbus_connection_new_for_address(
      address,
      static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                        G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
      nullptr, ending_,
      [](GObject*, GAsyncResult* result, gpointer data) {
        const std::unique_ptr<Held> held(static_cast<Held*>(data));
        GDBusConnection* connection = g_dbus_connection_new_for_address_finish(result, nullptr);
        if (held->alive.expired()) {
          if (connection) g_object_unref(connection);
          return;
        }
        if (connection) {
          held->self->Connected(connection);
        } else {
          held->self->Set(State::Missing);
        }
      },
      new Held{this, alive_});
  g_free(address);
}

QuickShortcut::~QuickShortcut() {
  alive_.reset();
  g_cancellable_cancel(ending_);
  g_object_unref(ending_);
  if (watch_) g_bus_unwatch_name(watch_);
  if (connection_) {
    if (signals_) g_dbus_connection_signal_unsubscribe(connection_, signals_);
    // its end on the bus ends the session too
    g_dbus_connection_close(connection_, nullptr, nullptr, nullptr);
    g_object_unref(connection_);
  }
}

void QuickShortcut::Connected(GDBusConnection* connection) {
  connection_ = connection;
  g_dbus_connection_set_exit_on_close(connection_, FALSE);
  Call(kRegistry, "Register",
       g_variant_new("(s@a{sv})", instance::kBusName, Options({})), [](GVariant*) {});
  signals_ = g_dbus_connection_signal_subscribe(
      connection_, kPortal, nullptr, nullptr, nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
      [](GDBusConnection*, const gchar*, const gchar* path, const gchar* interface,
         const gchar* signal, GVariant* parameters, gpointer data) {
        auto* self = static_cast<QuickShortcut*>(data);
        if (self->session_.empty()) return;
        if (g_strcmp0(interface, kSession) == 0 && g_strcmp0(signal, "Closed") == 0 &&
            self->session_ == path) {
          self->session_.clear();
          ++self->binding_;
          self->Set(State::Off);
          return;
        }
        if (g_strcmp0(interface, kShortcuts) != 0) return;
        const gchar* session = nullptr;
        if (g_strcmp0(signal, "Activated") == 0 &&
            g_variant_is_of_type(parameters, G_VARIANT_TYPE("(osta{sv})"))) {
          const gchar* id = nullptr;
          GVariant* options = nullptr;
          g_variant_get(parameters, "(&o&st@a{sv})", &session, &id, nullptr, &options);
          const gchar* token = nullptr;
          g_variant_lookup(options, "activation_token", "&s", &token);
          const std::string front = token ? token : "";
          const bool ours = self->session_ == session && g_strcmp0(id, kId) == 0;
          g_variant_unref(options);
          if (ours && self->pressed_) self->pressed_(front);
        } else if (g_strcmp0(signal, "ShortcutsChanged") == 0 &&
                   g_variant_is_of_type(parameters, G_VARIANT_TYPE("(oa(sa{sv}))"))) {
          GVariant* shortcuts = nullptr;
          g_variant_get(parameters, "(&o@a(sa{sv}))", &session, &shortcuts);
          if (self->session_ == session) self->TakeKeys(shortcuts);
          g_variant_unref(shortcuts);
        }
      },
      this, nullptr);
  watch_ = g_bus_watch_name_on_connection(
      connection_, kPortal, G_BUS_NAME_WATCHER_FLAGS_AUTO_START,
      [](GDBusConnection*, const gchar*, const gchar*, gpointer data) {
        static_cast<QuickShortcut*>(data)->Came();
      },
      [](GDBusConnection*, const gchar*, gpointer data) {
        static_cast<QuickShortcut*>(data)->Left();
      },
      this, nullptr);
}

void QuickShortcut::Came() {
  Call("org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", kShortcuts, "version"),
       [this](GVariant* result) {
         version_ = 0;
         if (result) {
           GVariant* value = nullptr;
           g_variant_get(result, "(v)", &value);
           if (g_variant_is_of_type(value, G_VARIANT_TYPE_UINT32)) {
             version_ = g_variant_get_uint32(value);
           }
           g_variant_unref(value);
         }
         if (version_ == 0) {
           Set(State::Missing);
         } else if (prefs::Get(kPref, false)) {
           Bind();
         } else {
           Set(State::Off);
         }
       });
}

void QuickShortcut::Left() {
  session_.clear();
  ++binding_;
  version_ = 0;
  Set(State::Missing);
}

void QuickShortcut::SetOn(bool on) {
  if (state_ == State::Missing || state_ == State::Looking) return;
  if (on == (state_ == State::On || state_ == State::Asking)) return;
  prefs::Set(kPref, on);
  if (on) {
    Bind();
  } else {
    EndSession();
    Set(State::Off);
  }
}

void QuickShortcut::EndSession() {
  ++binding_;
  if (session_.empty()) return;
  Call(kSession, "Close", nullptr, [](GVariant*) {}, session_);
  session_.clear();
}

void QuickShortcut::Bind() {
  EndSession();
  Set(State::Asking);
  const uint64_t binding = binding_;
  const auto refused = [this, binding] {
    if (binding != binding_) return;
    EndSession();
    Set(State::Off);
  };
  Request(
      "CreateSession",
      [](const std::string& token) {
        GVariantBuilder options;
        g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&options, "{sv}", "handle_token", g_variant_new_string(token.c_str()));
        g_variant_builder_add(&options, "{sv}", "session_handle_token",
                              g_variant_new_string(token.c_str()));
        return g_variant_new("(@a{sv})", g_variant_builder_end(&options));
      },
      [this, binding, refused](bool ok, GVariant* results) {
        if (binding != binding_) return;
        const gchar* session = nullptr;
        // a string by the portal's own documentation, though it is a path
        if (!ok || !(g_variant_lookup(results, "session_handle", "&s", &session) ||
                     g_variant_lookup(results, "session_handle", "&o", &session))) {
          refused();
          return;
        }
        session_ = session;
        Request(
            "BindShortcuts",
            [this](const std::string& token) {
              GVariantBuilder shortcut;
              g_variant_builder_init(&shortcut, G_VARIANT_TYPE_VARDICT);
              g_variant_builder_add(&shortcut, "{sv}", "description",
                                    g_variant_new_string(T_("quick_login_title", "Find a login")));
              g_variant_builder_add(&shortcut, "{sv}", "preferred_trigger",
                                    g_variant_new_string(kKeys));
              GVariantBuilder shortcuts;
              g_variant_builder_init(&shortcuts, G_VARIANT_TYPE("a(sa{sv})"));
              g_variant_builder_add(&shortcuts, "(s@a{sv})", kId, g_variant_builder_end(&shortcut));
              return g_variant_new("(o@a(sa{sv})s@a{sv})", session_.c_str(),
                                   g_variant_builder_end(&shortcuts), "", Options(token));
            },
            [this, binding, refused](bool bound, GVariant* bindings) {
              if (binding != binding_) return;
              GVariant* shortcuts =
                  bound ? g_variant_lookup_value(bindings, "shortcuts", G_VARIANT_TYPE("a(sa{sv})"))
                        : nullptr;
              if (!shortcuts) {
                // the person said no to the desktop: the switch goes back
                prefs::Set(kPref, false);
                refused();
                return;
              }
              TakeKeys(shortcuts);
              g_variant_unref(shortcuts);
            });
      });
}

void QuickShortcut::TakeKeys(GVariant* shortcuts) {
  std::string keys;
  GVariantIter each;
  g_variant_iter_init(&each, shortcuts);
  const gchar* id = nullptr;
  GVariant* about = nullptr;
  while (g_variant_iter_loop(&each, "(&s@a{sv})", &id, &about)) {
    const gchar* words = nullptr;
    if (g_strcmp0(id, kId) == 0 && g_variant_lookup(about, "trigger_description", "&s", &words)) {
      keys = words;
    }
  }
  Set(State::On, keys);
}

void QuickShortcut::Change() {
  if (!canChange() || session_.empty()) return;
  Call(kShortcuts, "ConfigureShortcuts",
       g_variant_new("(os@a{sv})", session_.c_str(), "", Options({})), [](GVariant*) {});
}

void QuickShortcut::Set(State state, const std::string& keys) {
  if (state == state_ && keys == keys_) return;
  state_ = state;
  keys_ = keys;
  changed_.emit();
}

void QuickShortcut::Call(const char* interface, const char* method, GVariant* parameters,
                         Answer then, const std::string& path) {
  struct Held {
    std::weak_ptr<bool> alive;
    Answer then;
  };
  g_dbus_connection_call(
      connection_, kPortal, path.empty() ? kPortalPath : path.c_str(), interface, method,
      parameters, nullptr, G_DBUS_CALL_FLAGS_NONE, -1, ending_,
      [](GObject* source, GAsyncResult* result, gpointer data) {
        const std::unique_ptr<Held> held(static_cast<Held*>(data));
        GVariant* answer =
            g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr);
        if (!held->alive.expired()) held->then(answer);
        if (answer) g_variant_unref(answer);
      },
      new Held{alive_, std::move(then)});
}

void QuickShortcut::Request(const char* method,
                            const std::function<GVariant*(const std::string&)>& parameters,
                            Response then) {
  const std::string token = "urnetwork_" + std::to_string(++requests_) + "_" +
                            std::to_string(g_random_int());
  struct Held {
    std::weak_ptr<bool> alive;
    Response then;
    guint signal = 0;
  };
  // shared by the signal and the call: whichever ends the request ends it once
  auto held = std::make_shared<Held>(Held{alive_, std::move(then)});
  const auto end = [connection = connection_](const std::shared_ptr<Held>& request, bool ok,
                                              GVariant* results) {
    if (!request->signal || request->alive.expired()) return;
    g_dbus_connection_signal_unsubscribe(connection, std::exchange(request->signal, 0));
    const Response answer = std::move(request->then);
    answer(ok, results);
  };
  using Ends = std::pair<std::shared_ptr<Held>, std::function<void(const std::shared_ptr<Held>&, bool, GVariant*)>>;
  // before the call: the portal may answer at once
  held->signal = g_dbus_connection_signal_subscribe(
      connection_, kPortal, kRequest, "Response",
      quick::RequestPath(g_dbus_connection_get_unique_name(connection_), token).c_str(), nullptr,
      G_DBUS_SIGNAL_FLAGS_NONE,
      [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*,
         GVariant* answer, gpointer data) {
        if (!g_variant_is_of_type(answer, G_VARIANT_TYPE("(ua{sv})"))) return;
        const Ends ends = *static_cast<Ends*>(data);
        guint32 code = 0;
        GVariant* results = nullptr;
        g_variant_get(answer, "(u@a{sv})", &code, &results);
        ends.second(ends.first, code == 0, results);
        g_variant_unref(results);
      },
      new Ends{held, end}, [](gpointer data) { delete static_cast<Ends*>(data); });
  Call(kShortcuts, method, parameters(token), [held, end](GVariant* result) {
    if (!result) end(held, false, nullptr);
  });
}

}  // namespace urnw::sidecar::burner
