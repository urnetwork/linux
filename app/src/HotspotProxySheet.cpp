// SPDX-License-Identifier: MPL-2.0
#include "HotspotProxySheet.hpp"

#include <adwaita.h>

#include <cstddef>
#include <cstdint>
#include <utility>

#include "DesktopNotifications.hpp"
#include "ExternalLaunch.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "KeyedReconcile.hpp"
#include "PaneKit.hpp"
#include "UrTheme.hpp"

namespace urnw {

namespace {

constexpr int kSheetWidth = 480;
constexpr int kSheetHeight = 560;
constexpr int kInset = 24;    // the sheets' content margin
constexpr int kRowTall = 44;  // the settings row species (SettingsPage kRowTall)

// The store's word for what a row's value is.
Glib::ustring FieldLabel(hotspot_proxy::Field field) {
  switch (field) {
    case hotspot_proxy::Field::Http:
      return T_("hotspot_proxy_http", "HTTP proxy");
    case hotspot_proxy::Field::Socks:
      return T_("hotspot_proxy_socks", "SOCKS5 proxy");
    case hotspot_proxy::Field::Username:
      return T_("hotspot_proxy_username", "Username");
    case hotspot_proxy::Field::Password:
      return T_("password_label", "Password");
  }
  return {};
}

Gtk::Label* MakeWrappedLabel(const Glib::ustring& text, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  label->set_hexpand(true);
  return label;
}

// A section's title, with what it counts or totals at its end.
Gtk::Box* MakeSectionHead(const Glib::ustring& title, Gtk::Label*& value) {
  auto* head = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  head->set_margin_top(8);
  auto* label = Gtk::make_managed<Gtk::Label>(title);
  label->add_css_class("heading");
  label->set_xalign(0);
  label->set_hexpand(true);
  head->append(*label);
  value = Gtk::make_managed<Gtk::Label>();
  value->add_css_class("dim-label");
  value->set_xalign(1);
  head->append(*value);
  return head;
}

// How long a device has been connected, as the provider rows say it.
std::string FormatDuration(const hotspot_proxy::Duration& duration) {
  switch (duration.unit) {
    case hotspot_proxy::DurationUnit::None:
      return {};
    case hotspot_proxy::DurationUnit::Seconds:
      return Format(T_("provider_connected_duration_seconds", "{}s"), duration.seconds);
    case hotspot_proxy::DurationUnit::Minutes:
      return Format(T_("provider_connected_duration_minutes", "{}m"), duration.minutes);
    case hotspot_proxy::DurationUnit::Hours:
      return Format(T_("provider_connected_duration_hours", "{0}h {1}m"), duration.hours,
                    duration.minutes);
  }
  return {};
}

int64_t NowMillis() { return g_get_real_time() / 1000; }

// how long the bus may take to say whether a notification server answers
constexpr int kNotificationServerAskTimeoutMs = 5000;

// GNOME's switch for this app's notifications (DesktopNotifications.hpp):
// read only on GNOME, and only where its schema is installed, since a
// GSettings of a missing schema aborts. Unknown anywhere else.
desktop_notifications::State ReadGnomeAppNotifications() {
  using desktop_notifications::State;
  const char* currentDesktop = g_getenv("XDG_CURRENT_DESKTOP");
  if (currentDesktop == nullptr || !desktop_notifications::IsGnome(currentDesktop)) {
    return State::Unknown;
  }
  GApplication* app = g_application_get_default();
  const char* appId = app != nullptr ? g_application_get_application_id(app) : nullptr;
  if (appId == nullptr || *appId == '\0') return State::Unknown;
  GSettingsSchemaSource* source = g_settings_schema_source_get_default();
  if (source == nullptr) return State::Unknown;
  GSettingsSchema* schema =
      g_settings_schema_source_lookup(source, desktop_notifications::kGnomeAppSchema, TRUE);
  if (schema == nullptr) return State::Unknown;
  State state = State::Unknown;
  if (g_settings_schema_has_key(schema, desktop_notifications::kGnomeAppEnableKey)) {
    const std::string path = desktop_notifications::GnomeAppPath(appId);
    GSettings* settings = g_settings_new_full(schema, nullptr, path.c_str());
    state = g_settings_get_boolean(settings, desktop_notifications::kGnomeAppEnableKey)
                ? State::Allowed
                : State::Blocked;
    g_object_unref(settings);
  }
  g_settings_schema_unref(schema);
  return state;
}

// Whether a notification server answers on the session bus
// (DesktopNotifications.hpp): the desktop's own, running or one the bus
// starts on a call, or in a sandbox the portal. `done` runs on the main loop,
// with false when the bus cannot be asked.
void AskNotificationServer(std::function<void(bool)> done) {
  GApplication* app = g_application_get_default();
  GDBusConnection* bus = app != nullptr ? g_application_get_dbus_connection(app) : nullptr;
  if (bus == nullptr) {
    done(false);
    return;
  }
  struct Ask {
    std::function<void(bool)> done;
    std::string name;
    GDBusConnection* bus;
  };
  const bool sandboxed = g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS);
  auto* ask = new Ask{std::move(done),
                      sandboxed ? desktop_notifications::kPortalName
                                : desktop_notifications::kNotificationServerName,
                      G_DBUS_CONNECTION(g_object_ref(bus))};
  g_dbus_connection_call(
      bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
      "NameHasOwner", g_variant_new("(s)", ask->name.c_str()), G_VARIANT_TYPE("(b)"),
      G_DBUS_CALL_FLAGS_NONE, kNotificationServerAskTimeoutMs, nullptr,
      +[](GObject* source, GAsyncResult* result, gpointer data) {
        auto* ask = static_cast<Ask*>(data);
        GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr);
        gboolean owned = FALSE;
        if (reply != nullptr) {
          g_variant_get(reply, "(b)", &owned);
          g_variant_unref(reply);
        }
        if (owned) {
          ask->done(true);
          g_object_unref(ask->bus);
          delete ask;
          return;
        }
        // not running now: a server the bus can start answers the first post
        g_dbus_connection_call(
            ask->bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
            "ListActivatableNames", nullptr, G_VARIANT_TYPE("(as)"), G_DBUS_CALL_FLAGS_NONE,
            kNotificationServerAskTimeoutMs, nullptr,
            +[](GObject* source, GAsyncResult* result, gpointer data) {
              auto* ask = static_cast<Ask*>(data);
              GVariant* reply =
                  g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr);
              bool activatable = false;
              if (reply != nullptr) {
                GVariantIter* names = nullptr;
                g_variant_get(reply, "(as)", &names);
                const char* name = nullptr;
                while (g_variant_iter_next(names, "&s", &name)) {
                  if (ask->name == name) activatable = true;
                }
                g_variant_iter_free(names);
                g_variant_unref(reply);
              }
              ask->done(activatable);
              g_object_unref(ask->bus);
              delete ask;
            },
            ask);
      },
      ask);
}

// GNOME Settings on its Notifications panel, where the app's switch is.
void OpenNotificationSettings() {
  // in a scope of its own, never this app's (ExternalLaunch.hpp)
  gchar** argv = nullptr;
  if (!g_shell_parse_argv(desktop_notifications::kGnomeSettingsCommand, nullptr, &argv,
                          nullptr)) {
    return;
  }
  std::vector<std::string> command;
  for (gchar** at = argv; *at != nullptr; ++at) command.emplace_back(*at);
  g_strfreev(argv);
  if (!ext_launch::RunCommand(command)) {
    g_warning("hotspot proxy: the notification settings could not be opened");
  }
}

}  // namespace

HotspotProxySheet::HotspotProxySheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
  EnsureBrandCss();   // the pane-row vocabulary the switch row is built from
  EnsureDrawerCss();  // .ur-caption / .ur-error-text / .ur-mono-13 / the card
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("hotspot_proxy", "Hotspot proxy"));
  set_default_size(kSheetWidth, kSheetHeight);
  set_hide_on_close(true);
  add_css_class("ur-sheet");
  CloseOnDismiss(*this);

  // AdwToastOverlay (C API) hosts the copied-to-clipboard toasts
  AdwToastOverlay* overlay = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
  gtk_window_set_child(GTK_WINDOW(gobj()), GTK_WIDGET(overlay));
  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  adw_toast_overlay_set_child(overlay, GTK_WIDGET(scroller->gobj()));
  toastContext_ = scroller;

  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  box->set_margin(kInset);
  box->append(*MakeWrappedLabel(T_("hotspot_proxy", "Hotspot proxy"), "ur-step-heading"));

  // The owner's choice. The switch is otherwise nameless, so it takes the
  // row's label; it stays insensitive until a status says a proxy answers.
  auto shareRow = kit::MakePaneTwoLineRow(
      T_("hotspot_proxy_share", "Share with hotspot devices"), {}, kRowTall);
  share_ = Gtk::make_managed<Gtk::Switch>();
  share_->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*share_, T_("hotspot_proxy_share", "Share with hotspot devices"));
  share_->property_active().signal_changed().connect([this] {
    if (applyingShare_) return;
    // shown until the controller reads it back; the line follows the status
    // once the write settles
    shareHold_.Tap(share_->get_active());
    host_.SetHotspotProxyEnabled(share_->get_active());
  });
  shareRow.trailing->append(*share_);
  box->append(*shareRow.root);

  box->append(*MakeWrappedLabel(
      T_("hotspot_proxy_description_computer",
         "Devices on this computer's hotspot or Internet sharing can use URnetwork through an "
         "HTTP or SOCKS5 proxy on this computer. Their traffic goes only through URnetwork, so "
         "nothing is shared while you are disconnected."),
      "ur-caption"));

  // what keeps the proxy from listening; the error tone only for a failed listen
  line_ = MakeWrappedLabel({}, "ur-caption");
  line_->set_visible(false);
  box->append(*line_);

  details_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  rows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  details_->append(*rows_);

  copyDetails_ = Gtk::make_managed<Gtk::Button>(
      T_("hotspot_proxy_copy_details", "Copy connection details"));
  copyDetails_->add_css_class("ur-btn");
  copyDetails_->add_css_class("ur-btn-secondary");
  copyDetails_->signal_clicked().connect([this] {
    if (status_) Copy(hotspot_proxy::ConnectionDetails(*status_));
  });
  details_->append(*copyDetails_);

  newPassword_ = Gtk::make_managed<Gtk::Button>(T_("hotspot_proxy_new_password", "New password"));
  newPassword_->add_css_class("ur-btn");
  // the new credentials come back as the controller's next status
  newPassword_->signal_clicked().connect([this] { host_.RegenerateHotspotProxyCredentials(); });
  details_->append(*newPassword_);
  details_->append(*MakeWrappedLabel(
      T_("hotspot_proxy_new_password_note",
         "A new password disconnects the devices using the old one."),
      "ur-caption"));
  box->append(*details_);

  // ---- the devices, while the proxy is on (hotspot_proxy::DevicesScreenFor) ----
  devices_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  // Connected devices, with their count, and "N of 64 devices" once full
  devices_->append(
      *MakeSectionHead(T_("hotspot_proxy_connected_devices", "Connected devices"), count_));
  deviceRows_ = MakeCard(4);
  deviceRows_->set_visible(false);
  devices_->append(*deviceRows_);
  noDevices_ = MakeWrappedLabel(T_("hotspot_proxy_no_devices", "No devices connected"),
                                "ur-caption");
  devices_->append(*noDevices_);
  // the session's data, since the proxy was turned on
  devices_->append(*MakeSectionHead(T_("hotspot_proxy_data_usage", "Data usage"), usage_));
  // the blocked addresses, while there are any, and what a block holds
  blocked_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  Gtk::Label* blockedCount = nullptr;
  blocked_->append(
      *MakeSectionHead(T_("hotspot_proxy_blocked_devices", "Blocked devices"), blockedCount));
  blockedCount->set_visible(false);
  blockedRows_ = MakeCard(4);
  blocked_->append(*blockedRows_);
  blocked_->append(*MakeWrappedLabel(
      T_("hotspot_proxy_blocked_note",
         "A blocked device that gets a new address can connect again."),
      "ur-caption"));
  devices_->append(*blocked_);
  // The notify setting, off until the owner turns it on. The app posts the
  // notification (MainWindow::OnHotspotProxyDeviceEvent): the desktop asks no
  // permission, and its own notification settings apply.
  auto notifyRow = kit::MakePaneTwoLineRow(
      T_("hotspot_proxy_notify_on_join", "Notify when a device joins"), {}, kRowTall);
  notify_ = Gtk::make_managed<Gtk::Switch>();
  notify_->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*notify_,
                          T_("hotspot_proxy_notify_on_join", "Notify when a device joins"));
  notify_->property_active().signal_changed().connect([this] {
    if (applyingNotify_) return;
    // shown until the controller reads it back
    notifyHold_.Tap(notify_->get_active());
    host_.SetHotspotProxyNotifyOnJoin(notify_->get_active());
  });
  notifyRow.trailing->append(*notify_);
  devices_->append(*notifyRow.root);
  devices_->append(*MakeWrappedLabel(
      T_("hotspot_proxy_notify_on_join_help",
         "Get a notification when a device starts using your proxy."),
      "ur-caption"));
  // while the controller says the system blocks the notifications it would
  // post, and the desktop's settings for them where they are known; elsewhere
  // the line shows alone (DesktopNotifications.hpp)
  notifyBlocked_ = MakeWrappedLabel(
      T_("hotspot_proxy_notifications_blocked",
         "Notifications are off for URnetwork. Turn them on in Settings to be told when a "
         "device joins."),
      "ur-caption");
  notifyBlocked_->set_visible(false);
  devices_->append(*notifyBlocked_);
  notificationSettings_ = Gtk::make_managed<Gtk::Button>(
      T_("hotspot_proxy_open_notification_settings", "Open Settings"));
  notificationSettings_->set_halign(Gtk::Align::START);
  notificationSettings_->set_visible(false);
  notificationSettings_->signal_clicked().connect([] { OpenNotificationSettings(); });
  devices_->append(*notificationSettings_);
  devices_->set_visible(false);
  box->append(*devices_);

  scroller->set_child(*box);
  // the controller is open only while the sheet shows
  shownSignal_ = signal_show().connect([this] { OnShown(); });
  hiddenSignal_ = signal_hide().connect([this] { OnHidden(); });
  // back in front, as from the desktop's settings: whether the system lets
  // notifications through is reported anew
  activeSignal_ = property_is_active().signal_changed().connect([this] {
    if (is_active()) ReportSystemNotifications();
  });
  Apply(SdkHost::HotspotProxyReading{});
}

HotspotProxySheet::~HotspotProxySheet() {
  *alive_ = false;
  clockTick_.disconnect();
  // the window's destruction hides it after this sheet's members are gone; a
  // sheet going while it shows hands its controller back first
  shownSignal_.disconnect();
  hiddenSignal_.disconnect();
  activeSignal_.disconnect();
  if (get_visible()) host_.SetHotspotProxyDevicesShown(false);
  for (GtkWidget** dialog : {&deviceDialog_, &confirmDialog_}) {
    GtkWidget* open = *dialog;
    if (open == nullptr) continue;
    g_object_remove_weak_pointer(G_OBJECT(open), reinterpret_cast<gpointer*>(dialog));
    *dialog = nullptr;
    gtk_window_destroy(GTK_WINDOW(open));
  }
}

void HotspotProxySheet::Open() {
  // a tap from an earlier showing holds nothing now
  shareHold_.Release();
  notifyHold_.Release();
  Refresh();
  present();
}

void HotspotProxySheet::Refresh() {
  // a read now would answer a kept value rather than wait for the commands
  if (host_.CommandsBusy()) return;
  Apply(host_.ReadHotspotProxy());
}

void HotspotProxySheet::Apply(const SdkHost::HotspotProxyReading& reading) {
  reading_ = reading;
  const std::optional<hotspot_proxy::Status>& status = reading.status;
  status_ = status;
  const hotspot_proxy::Screen screen = hotspot_proxy::ScreenFor(status);

  // with no device there is no choice to hold
  if (!status) shareHold_.Release();
  shareHold_.Read(screen.switchOn);
  applyingShare_ = true;
  share_->set_active(shareHold_.Shown(screen.switchOn));
  applyingShare_ = false;
  share_->set_sensitive(screen.switchSensitive);

  Glib::ustring line;
  switch (screen.line) {
    case hotspot_proxy::Line::None:
      break;
    case hotspot_proxy::Line::WaitingForHotspot:
      line = T_("hotspot_proxy_waiting_for_computer_hotspot",
                "Turn on a hotspot or Internet sharing on this computer to start sharing.");
      break;
    case hotspot_proxy::Line::ConnectToShare:
      line = T_("hotspot_proxy_connect_to_share", "Connect URnetwork to start sharing.");
      break;
    case hotspot_proxy::Line::ListenFailed:
      line = T_("hotspot_proxy_listen_failed",
                "The proxy could not start on your hotspot. Another app may be using its ports.");
      break;
  }
  if (screen.line == hotspot_proxy::Line::ListenFailed) {
    line_->add_css_class("ur-error-text");
  } else {
    line_->remove_css_class("ur-error-text");
  }
  kit::SetTextOrCollapse(*line_, line);

  details_->set_visible(screen.detailsShown);
  RenderRows(screen.rows);
  copyDetails_->set_visible(screen.copyDetailsShown);
  newPassword_->set_sensitive(screen.newPasswordSensitive);

  RenderDevices();
}

// Each value under its label, with a button that copies it whole; the value
// is selectable too.
void HotspotProxySheet::RenderRows(const std::vector<hotspot_proxy::CopyRow>& rows) {
  if (rows == drawnRows_) return;
  drawnRows_ = rows;
  RemoveAllChildren(*rows_);
  for (const hotspot_proxy::CopyRow& row : rows) {
    const Glib::ustring label = FieldLabel(row.field);
    auto* field = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    field->append(*MakeWrappedLabel(label, "ur-caption"));
    auto* valueLine = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* value = Gtk::make_managed<Gtk::Label>(row.value);
    value->add_css_class("ur-mono-13");
    value->set_xalign(0);
    value->set_hexpand(true);
    value->set_wrap(true);
    value->set_wrap_mode(Pango::WrapMode::CHAR);
    value->set_selectable(true);
    valueLine->append(*value);
    auto* copy = Gtk::make_managed<Gtk::Button>();
    copy->set_icon_name("edit-copy-symbolic");
    copy->add_css_class("flat");
    copy->set_valign(Gtk::Align::CENTER);
    copy->set_tooltip_text(T_("copy", "Copy"));
    // the verb, then what it copies, as the settings rows' buttons announce
    kit::SetAccessibleLabel(*copy, Glib::ustring(T_("copy", "Copy")) + ". " + label);
    copy->signal_clicked().connect([this, text = row.value] { Copy(text); });
    valueLine->append(*copy);
    field->append(*valueLine);
    rows_->append(*field);
  }
}

void HotspotProxySheet::RenderDevices() {
  // A join notification's link named a device: the controller's focus, first
  // and marked. The controller clears it (sdk ProxyViewController: the mark
  // lasts the showing that showed it), and it closes with the sheet, so the
  // next showing is not focused; the sheet keeps no copy and clears nothing.
  const std::string focusDeviceId =
      reading_.devices ? reading_.devices->focusDeviceId : std::string();
  const hotspot_proxy::DevicesScreen screen =
      hotspot_proxy::DevicesScreenFor(reading_.status, reading_.devices, NowMillis(),
                                      focusDeviceId, canOpenNotificationSettings_);
  devices_->set_visible(screen.shown);

  count_->set_text(screen.count.full
                       ? Format(T_("hotspot_proxy_device_count_full", "{0} of {1} devices"),
                                screen.count.count, screen.count.max)
                       : std::to_string(screen.count.count));
  RenderDeviceRows(screen.rows);
  deviceRows_->set_visible(!screen.rows.empty());
  noDevices_->set_visible(screen.emptyShown);
  usage_->set_text(
      hotspot_proxy::UpDown(screen.totalBytesUp, screen.totalBytesDown, FormatByteCountCompact));

  blocked_->set_visible(screen.blockedShown);
  RenderBlocked(screen.blocked);

  notifyHold_.Read(screen.notifyOn);
  applyingNotify_ = true;
  notify_->set_active(notifyHold_.Shown(screen.notifyOn));
  applyingNotify_ = false;
  notify_->set_sensitive(screen.notifySensitive);
  notifyBlocked_->set_visible(screen.notificationsBlockedShown);
  notificationSettings_->set_visible(screen.notificationSettingsShown);

  // a dialog whose device left, or whose section went, closes
  if (flow_.Follow(screen.rows)) CloseFlowDialogs();
}

// Keyed by device, as the DNS sheet's lookups (KeyedReconcile.hpp): a device
// that joins is inserted, one that leaves is removed, and the rest are updated
// in place, with their focus.
void HotspotProxySheet::RenderDeviceRows(const std::vector<hotspot_proxy::DeviceRow>& rows) {
  deviceRowsDrawn_ = rows;
  std::vector<std::string> onScreen;
  onScreen.reserve(deviceRowViews_.size());
  for (const DeviceRowView& view : deviceRowViews_) onScreen.push_back(view.deviceId);
  std::vector<std::string> keys;
  keys.reserve(rows.size());
  for (const hotspot_proxy::DeviceRow& row : rows) keys.push_back(row.deviceId);
  for (const reconcile::Step& step : reconcile::Plan(onScreen, keys)) {
    const auto at = deviceRowViews_.begin() + static_cast<std::ptrdiff_t>(step.index);
    switch (step.kind) {
      case reconcile::StepKind::Remove:
        deviceRows_->remove(*at->root);
        deviceRowViews_.erase(at);
        break;
      case reconcile::StepKind::Update:
        UpdateDeviceRow(*at, rows[step.wantedIndex]);
        break;
      case reconcile::StepKind::Move: {
        DeviceRowView view = deviceRowViews_[step.from];
        deviceRowViews_.erase(deviceRowViews_.begin() + static_cast<std::ptrdiff_t>(step.from));
        if (step.index == 0) {
          deviceRows_->reorder_child_at_start(*view.root);
        } else {
          deviceRows_->reorder_child_after(*view.root, *deviceRowViews_[step.index - 1].root);
        }
        UpdateDeviceRow(view, rows[step.wantedIndex]);
        deviceRowViews_.insert(deviceRowViews_.begin() + static_cast<std::ptrdiff_t>(step.index),
                               view);
        break;
      }
      case reconcile::StepKind::Insert: {
        DeviceRowView view = BuildDeviceRow(keys[step.wantedIndex]);
        if (step.index == 0) {
          deviceRows_->insert_child_at_start(*view.root);
        } else {
          deviceRows_->insert_child_after(*view.root, *deviceRowViews_[step.index - 1].root);
        }
        UpdateDeviceRow(view, rows[step.wantedIndex]);
        deviceRowViews_.insert(at, view);
        break;
      }
    }
  }
}

// The device's name over its address, connected time and data, and its rate
// on the right while it moves data; a click opens its dialog.
HotspotProxySheet::DeviceRowView HotspotProxySheet::BuildDeviceRow(const std::string& deviceId) {
  DeviceRowView view;
  view.deviceId = deviceId;
  view.root = Gtk::make_managed<Gtk::Button>();
  view.root->add_css_class("flat");
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  // the mark of the device a link opened the sheet on, as the navigation's
  view.marker = Gtk::make_managed<Gtk::Box>();
  view.marker->add_css_class("ur-nav-accent");
  view.marker->set_size_request(2, -1);
  view.marker->set_opacity(0);
  kit::MarkDecorative(*view.marker);
  line->append(*view.marker);
  auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
  text->set_hexpand(true);
  view.title = Gtk::make_managed<Gtk::Label>();
  view.title->add_css_class("ur-row-title");
  view.title->set_xalign(0);
  view.title->set_ellipsize(Pango::EllipsizeMode::END);
  text->append(*view.title);
  view.detail = MakeWrappedLabel({}, "ur-caption");
  text->append(*view.detail);
  line->append(*text);
  view.rate = Gtk::make_managed<Gtk::Label>();
  view.rate->add_css_class("ur-caption");
  view.rate->set_valign(Gtk::Align::CENTER);
  view.rate->set_visible(false);
  line->append(*view.rate);
  view.root->set_child(*line);
  view.root->signal_clicked().connect([this, deviceId] { OpenDeviceDialog(deviceId); });
  return view;
}

void HotspotProxySheet::UpdateDeviceRow(DeviceRowView& view, const hotspot_proxy::DeviceRow& row) {
  const std::string detail =
      hotspot_proxy::DeviceDetail(row, FormatByteCountCompact, FormatDuration);
  const std::string rate =
      row.rateShown ? hotspot_proxy::UpDown(row.rateUp, row.rateDown, FormatByteRate)
                    : std::string();
  view.title->set_text(row.title);
  view.detail->set_text(detail);
  kit::SetTextOrCollapse(*view.rate, rate);
  view.marker->set_opacity(row.focused ? 1.0 : 0.0);
  view.root->set_sensitive(row.opens);
  // a button whose content is a box has no name of its own
  std::string accessible = row.title + ", " + detail;
  if (!rate.empty()) accessible += ", " + rate;
  if (accessible != view.accessibleLabel) {
    view.accessibleLabel = accessible;
    kit::SetAccessibleLabel(*view.root, accessible);
  }
}

// A blocked device's name over its address, and Allow; rebuilt only when the
// blocked list changes.
void HotspotProxySheet::RenderBlocked(const std::vector<hotspot_proxy::BlockedRow>& rows) {
  if (rows == blockedRowsDrawn_) return;
  blockedRowsDrawn_ = rows;
  RemoveAllChildren(*blockedRows_);
  for (const hotspot_proxy::BlockedRow& row : rows) {
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    text->set_hexpand(true);
    auto* title = Gtk::make_managed<Gtk::Label>(row.title);
    title->add_css_class("ur-row-title");
    title->set_xalign(0);
    title->set_ellipsize(Pango::EllipsizeMode::END);
    text->append(*title);
    text->append(*MakeWrappedLabel(row.address, "ur-caption"));
    line->append(*text);
    auto* allow = Gtk::make_managed<Gtk::Button>(T_("hotspot_proxy_allow", "Allow"));
    allow->set_valign(Gtk::Align::CENTER);
    allow->set_sensitive(row.allowSensitive);
    // the verb, then the device it lets back in
    kit::SetAccessibleLabel(*allow, Glib::ustring(T_("hotspot_proxy_allow", "Allow")) + ". " +
                                        row.title);
    allow->signal_clicked().connect(
        [this, deviceId = row.deviceId] { host_.AllowHotspotProxyDevice(deviceId); });
    line->append(*allow);
    blockedRows_->append(*line);
  }
}

// The device's name in a field, to rename it, and Disconnect, which asks
// first; the dialog names the device and its address. The app's
// AdwMessageDialog idiom, its deprecation warnings silenced here only.
void HotspotProxySheet::OpenDeviceDialog(const std::string& deviceId) {
  const hotspot_proxy::DeviceRow* row = nullptr;
  for (const hotspot_proxy::DeviceRow& drawn : deviceRowsDrawn_) {
    if (drawn.deviceId == deviceId) row = &drawn;
  }
  if (row == nullptr || !flow_.Open(*row)) return;
  const std::string where = !row->hostName.empty() && row->hostName != row->title
                                ? row->hostName + " · " + row->address
                                : row->address;
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(GTK_WINDOW(gobj()), row->title.c_str(), where.c_str());
  auto* field = Gtk::make_managed<Gtk::Entry>();
  field->add_css_class("ur-input");
  field->set_text(row->label);
  field->set_placeholder_text(hotspot_proxy::NamePlaceholder(*row));
  kit::SetAccessibleLabel(*field, T_("hotspot_proxy_rename_device", "Rename"));
  adw_message_dialog_set_extra_child(ADW_MESSAGE_DIALOG(dialog), GTK_WIDGET(field->gobj()));
  adw_message_dialog_add_responses(
      ADW_MESSAGE_DIALOG(dialog), "cancel", T_("cancel", "Cancel"), "disconnect",
      T_("hotspot_proxy_disconnect", "Disconnect"), "rename",
      T_("hotspot_proxy_rename_device", "Rename"), nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "disconnect",
                                             ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "rename",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "rename");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  // Enter in the field renames (the default response does not fire from an
  // extra child's activate on its own)
  field->signal_activate().connect(
      [dialog] { adw_message_dialog_response(ADW_MESSAGE_DIALOG(dialog), "rename"); });
  G_GNUC_END_IGNORE_DEPRECATIONS
  deviceDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&deviceDialog_));
  struct Ctx {
    HotspotProxySheet* self;
    std::shared_ptr<bool> alive;
    Gtk::Entry* field;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (!*ctx->alive) return;
        HotspotProxySheet* self = ctx->self;
        if (g_strcmp0(response, "rename") == 0) {
          // the sdk trims the name and cuts it; empty removes the label
          if (const auto rename = self->flow_.RenameTo(ctx->field->get_text())) {
            self->host_.SetHotspotProxyDeviceLabel(rename->deviceId, rename->label);
          }
        } else if (g_strcmp0(response, "disconnect") == 0) {
          // asks: nothing is disconnected before the confirmation's answer
          if (self->flow_.AskDisconnect()) self->OpenDisconnectConfirm();
        } else {
          self->flow_.CancelDialog();
        }
      }),
      new Ctx{this, alive_, field}, +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); },
      G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

// hotspot_proxy_disconnect_confirm with the name the device's dialog showed;
// only its Disconnect disconnects, and Cancel is the default.
void HotspotProxySheet::OpenDisconnectConfirm() {
  const std::string text =
      Format(T_("hotspot_proxy_disconnect_confirm",
                "Disconnect {}? It can't reconnect until you allow it."),
             flow_.name());
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(GTK_WINDOW(gobj()), nullptr, text.c_str());
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "cancel", T_("cancel", "Cancel"),
                                   "disconnect", T_("hotspot_proxy_disconnect", "Disconnect"),
                                   nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "disconnect",
                                             ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  G_GNUC_END_IGNORE_DEPRECATIONS
  confirmDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&confirmDialog_));
  struct Ctx {
    HotspotProxySheet* self;
    std::shared_ptr<bool> alive;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (!*ctx->alive) return;
        HotspotProxySheet* self = ctx->self;
        if (g_strcmp0(response, "disconnect") == 0) {
          // the device the dialog opened on, once
          if (const auto deviceId = self->flow_.Confirm()) {
            self->host_.DisconnectHotspotProxyDevice(*deviceId);
          }
        } else {
          self->flow_.CancelConfirm();
        }
      }),
      new Ctx{this, alive_}, +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); },
      G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

void HotspotProxySheet::CloseFlowDialogs() {
  // the flow ends first, so the dialogs' Cancel answers find nothing to do
  flow_.Cancel();
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  if (confirmDialog_ != nullptr) {
    adw_message_dialog_response(ADW_MESSAGE_DIALOG(confirmDialog_), "cancel");
  }
  if (deviceDialog_ != nullptr) {
    adw_message_dialog_response(ADW_MESSAGE_DIALOG(deviceDialog_), "cancel");
  }
  G_GNUC_END_IGNORE_DEPRECATIONS
}

void HotspotProxySheet::ReportSystemNotifications() {
  // GNOME's own switch for the app, a GSettings read, and where its settings
  // open; then whether a notification server answers, which the bus says
  const desktop_notifications::State gnomeApp = ReadGnomeAppNotifications();
  const char* currentDesktop = g_getenv("XDG_CURRENT_DESKTOP");
  canOpenNotificationSettings_ = desktop_notifications::CanOpenSettings(
      currentDesktop != nullptr && desktop_notifications::IsGnome(currentDesktop),
      !Glib::find_program_in_path(desktop_notifications::kGnomeSettingsProgram).empty());
  AskNotificationServer([this, alive = alive_, gnomeApp](bool answers) {
    if (!*alive) return;
    host_.SetHotspotProxySystemNotificationsAllowed(
        desktop_notifications::Allowed(answers, gnomeApp));
  });
}

void HotspotProxySheet::OnShown() {
  host_.SetHotspotProxyDevicesShown(true);
  // as the sheet opens, after the controller's open it queued
  ReportSystemNotifications();
  // how long each device has been connected moves with the clock, and an
  // idle device's controller tells nothing
  clockTick_.disconnect();
  clockTick_ = Glib::signal_timeout().connect_seconds(
      [this] {
        RenderDevices();
        return true;
      },
      1);
}

void HotspotProxySheet::OnHidden() {
  clockTick_.disconnect();
  host_.SetHotspotProxyDevicesShown(false);
  CloseFlowDialogs();
  // no device stays on a hidden sheet, where it would outlive the window, nor
  // a link's focus, which was the closed controller's
  reading_.devices.reset();
  RenderDevices();
}

void HotspotProxySheet::Copy(const std::string& text) {
  if (text.empty()) return;
  get_clipboard()->set_text(text);
  toasts_.Show(*toastContext_, T_("copied", "Copied!"));
}

}  // namespace urnw
