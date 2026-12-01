// SPDX-License-Identifier: MPL-2.0
#include "HotspotProxySheet.hpp"

#include <adwaita.h>

#include <string_view>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "UrTheme.hpp"

namespace urnw {

// The error ids HotspotProxyPresentation.hpp reads are the sdk's.
static_assert(std::string_view(hotspot_proxy::kErrorNoHotspot) ==
                  std::string_view(urnet::HotspotProxyErrorNoHotspot),
              "no hotspot to listen on is the sdk's error id");
static_assert(std::string_view(hotspot_proxy::kErrorListenFailed) ==
                  std::string_view(urnet::HotspotProxyErrorListenFailed),
              "a failed listen is the sdk's error id");
static_assert(std::string_view(hotspot_proxy::kErrorClosed) ==
                  std::string_view(urnet::HotspotProxyErrorClosed),
              "a proxy closed with its device is the sdk's error id");
static_assert(std::string_view(hotspot_proxy::kErrorNotRunning) ==
                  std::string_view(urnet::HotspotProxyErrorNotRunning),
              "a daemon out of reach is the sdk's error id");

namespace {

constexpr int kSheetWidth = 480;
constexpr int kSheetHeight = 560;
constexpr int kInset = 24;    // the sheets' content margin
constexpr int kRowTall = 44;  // the settings row species (SettingsPage kRowTall)

// The sdk's status as the presentation reads it; nullopt with no device.
std::optional<hotspot_proxy::Status> StatusOf(
    const std::optional<urnet::HotspotProxyStatus>& sdkStatus) {
  if (!sdkStatus) return std::nullopt;
  hotspot_proxy::Status status;
  status.available = sdkStatus->available;
  status.enabled = sdkStatus->enabled;
  status.listening = sdkStatus->listening;
  status.errorId = sdkStatus->error_id;
  status.username = sdkStatus->username;
  status.password = sdkStatus->password;
  if (sdkStatus->endpoints) {
    for (const urnet::HotspotProxyEndpoint& sdkEndpoint : *sdkStatus->endpoints) {
      hotspot_proxy::Endpoint endpoint;
      endpoint.host = sdkEndpoint.host;
      endpoint.httpPort = sdkEndpoint.http_port;
      endpoint.socksPort = sdkEndpoint.socks_port;
      endpoint.httpProxyUrl = sdkEndpoint.http_proxy_url;
      endpoint.socksProxyUrl = sdkEndpoint.socks_proxy_url;
      status.endpoints.push_back(std::move(endpoint));
    }
  }
  return status;
}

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

}  // namespace

HotspotProxySheet::HotspotProxySheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
  EnsureBrandCss();   // the pane-row vocabulary the switch row is built from
  EnsureDrawerCss();  // .ur-caption / .ur-error-text / .ur-mono-13
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("hotspot_proxy", "Hotspot proxy"));
  set_default_size(kSheetWidth, kSheetHeight);
  set_hide_on_close(true);
  add_css_class("ur-sheet");
  AddEscapeToClose(*this);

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
    host_.SetHotspotProxyEnabled(share_->get_active());
    // drawn at once: a choice the daemon cannot take yet is queued, and the
    // line says so
    Refresh();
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
  newPassword_->signal_clicked().connect([this] {
    host_.RegenerateHotspotProxyCredentials();
    Refresh();
  });
  details_->append(*newPassword_);
  details_->append(*MakeWrappedLabel(
      T_("hotspot_proxy_new_password_note",
         "A new password disconnects the devices using the old one."),
      "ur-caption"));
  box->append(*details_);

  scroller->set_child(*box);
  Apply(std::nullopt);
}

void HotspotProxySheet::Open() {
  Refresh();
  present();
}

void HotspotProxySheet::Refresh() {
  // a read now would answer a kept value rather than wait for the commands
  if (host_.CommandsBusy()) return;
  Apply(StatusOf(host_.GetHotspotProxyStatus()));
}

void HotspotProxySheet::Apply(const std::optional<hotspot_proxy::Status>& status) {
  status_ = status;
  const hotspot_proxy::Screen screen = hotspot_proxy::ScreenFor(status);

  applyingShare_ = true;
  share_->set_active(screen.switchOn);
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

void HotspotProxySheet::Copy(const std::string& text) {
  if (text.empty()) return;
  get_clipboard()->set_text(text);
  toasts_.Show(*toastContext_, T_("copied", "Copied!"));
}

}  // namespace urnw
