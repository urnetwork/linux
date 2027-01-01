// SPDX-License-Identifier: MPL-2.0
#include "SettingsPage.hpp"
#include "ExternalLaunch.hpp"

#include <glib.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "AppPrefs.hpp"
#include "AppSplitPresentation.hpp"
#include "ClientEvents.hpp"  // ClientEventLocale: the consent's language, as the events carry it
#include "CloudProxyLink.hpp"
#include "DataPlanAlerts.hpp"
#include "ConnectionRegionSheet.hpp"  // LocationDisplayName: the location list's name
#include "DisplayText.hpp"            // SanitizeExternalDisplayText
#include "AppLaunchers.hpp"
#include "HotspotProxySheet.hpp"
#include "I18n.hpp"
#include "KillSwitchCopy.hpp"
#include "LaunchAtStartup.hpp"
#include "LicensesSheet.hpp"
#include "LocationFeed.hpp"       // TrimLocationQuery
#include "LocationSelection.hpp"  // IsLocationSelected
#include "ManageDevicesPresentation.hpp"  // the Device pane's Manage devices row
#include "NetworkSpaceConfig.hpp"
#include "PaneKit.hpp"
#include "PostQuantumIdentity.hpp"  // ProviderIdentitiesSheet (reused as-is)
#include "ProductUpdatesFailure.hpp"
#include "ReleaseNotesSheet.hpp"
#include "SavedLog.hpp"
#include "SettingsFold.hpp"
#include "SlowInternet.hpp"
#include "AppSplitSheet.hpp"
#include "SupportContact.hpp"
#include "SuspendClock.hpp"
#include "TrialReminder.hpp"
#include "Ui.hpp"
#include "UpdateStatePresentation.hpp"
#include "UrTheme.hpp"
#include "VlessSheet.hpp"

// The build's compile-time stamp — meson passes it to both binaries
// (-DUR_APP_VERSION); the fallback keeps this TU self-contained the way
// SdkHost.cpp's does. "0.0.0" outside a release build is the CORRECT answer,
// not a bug: release tags, the update banner and the OS metadata all speak
// this exact string.
#ifndef UR_APP_VERSION
#define UR_APP_VERSION "0.0.0"
#endif

namespace urnw {
namespace {

// ---- key numbers (spec §11) -------------------------------------------------
constexpr int kRowTall = 44;      // the two-line row species this page is made of
constexpr int kRowSingle = 40;    // the protocol-link row
constexpr int kProsePadY = 12;    // supporting prose: padding 12,12
constexpr int kStatePadY = 8;     // a state line under a control: padding 12,8
constexpr int kSheetDeviceName = 440;
constexpr int kSheetBlocked = 440;
constexpr int kCountryScrollMax = 240;
// The two canonical destinations behind the Stay-in-touch sentences. They are
// duplicated inside the localized markdown, so keep the pair in step.
constexpr const char* kDiscordUrl = "https://discord.com/invite/RUNZXMwPRK";
constexpr const char* kDepinHubUrl = "https://depinhub.io/projects/urnetwork";
constexpr const char* kProtocolUrl = "https://ur.xyz";
// The local preference the auto-update toggle owns (windows UpdateChecker:
// key "check_updates_automatically" in app_prefs.json, default true).
constexpr const char* kAutoCheckKey = "check_updates_automatically";

// ---- tone -------------------------------------------------------------------
// A line's colour is written as a pango attribute, not as a swapped CSS class.
// WHY (keep this): the pane vocabulary's own classes (.ur-value/.ur-key/
// .ur-row-title) are declared AFTER .ur-label-faint/.ur-danger-text in the same
// provider, so a tone class added on top of a row class silently loses the
// cascade. A markup foreground beats the CSS colour for the run it covers,
// which is exactly what a state change needs — and it is the idiom the rest of
// this tree already uses for dots and the unstable-provider line.
void SetToned(Gtk::Label& line, const Rgba& color, const Glib::ustring& text) {
  line.set_markup("<span foreground='" + HexForMarkup(color) + "'>" +
                  Glib::Markup::escape_text(text) + "</span>");
}

// ---- FieldState -------------------------------------------------------------
// One writer for a value line's TEXT and its COLOUR: muted when the value is
// real, faint for the three "nothing here yet" states, danger for Failed.
void ApplyFieldState(Gtk::Label& line, SettingsFieldState state,
                     const Glib::ustring& loadedText = {}) {
  Glib::ustring text;
  Rgba tone = kUrTextMuted;
  switch (state) {
    case SettingsFieldState::Loaded:
      text = loadedText;
      break;
    case SettingsFieldState::Loading:
      text = T_("loading", "Loading...");
      tone = kUrTextFaint;
      break;
    case SettingsFieldState::Empty:
      text = T_("none", "None");
      tone = kUrTextFaint;
      break;
    case SettingsFieldState::NoSession:
      text = T_("please_login_to_urnetwork", "Please login to URnetwork");
      tone = kUrTextFaint;
      break;
    case SettingsFieldState::NoDevice:
      // signed in, service not up — never "please login"
      text = T_("site_app_device_attaching", "Attaching device controls…");
      tone = kUrTextFaint;
      break;
    case SettingsFieldState::Failed:
      text = T_("something_went_wrong", "Something went wrong.");
      tone = kUrDanger;
      break;
  }
  SetToned(line, tone, text);
}

// ---- pane-mode row species the kit does not carry ---------------------------
// `Supporting()` in pane mode: 12px muted prose that is ALLOWED to be taller
// than a row (it is the one such element), but still on the pane's grid — the
// 12px inset and the bottom hairline come from kit::MakePaneRow so it cannot
// drift from the rows above and below it.
struct ProseRow {
  Gtk::Widget* root = nullptr;
  Gtk::Label* line = nullptr;
};

ProseRow MakeProseRow(const Glib::ustring& text, int padY) {
  ProseRow out;
  auto* host = kit::MakePaneRow(0);  // height 0: the prose sets the height
  out.line = Gtk::make_managed<Gtk::Label>(text);
  out.line->add_css_class("ur-caption");  // 12px muted, the supporting voice
  out.line->set_xalign(0);
  out.line->set_wrap(true);
  out.line->set_hexpand(true);
  out.line->set_margin_top(padY);
  out.line->set_margin_bottom(padY);
  if (auto* inner = dynamic_cast<Gtk::Box*>(host->get_first_child())) {
    inner->append(*out.line);
  }
  out.root = host;
  return out;
}

// ToggleRow: the tall row with a platform switch right-aligned. The switch is
// otherwise NAMELESS (its on/off content is empty), so it takes the row label
// as its accessible name — a defect this project has shipped before. rowOut,
// when given, receives the whole row, for a row that hides.
Gtk::Switch* AddToggleRow(Gtk::Box& host, const Glib::ustring& label,
                          const Glib::ustring& note, Gtk::Widget** rowOut = nullptr) {
  auto row = kit::MakePaneTwoLineRow(label, note, kRowTall);
  auto* toggle = Gtk::make_managed<Gtk::Switch>();
  toggle->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*toggle, label);
  row.trailing->append(*toggle);
  host.append(*row.root);
  if (rowOut) *rowOut = row.root;
  return toggle;
}

// A line assistive tech reads out, hidden while empty: an alert for what kept
// a change from happening, a status for a state. The role is construct-only,
// so the label comes from the C constructor (PaymentMethodRow's group does
// the same).
Gtk::Label* MakeAnnouncedLine(GtkAccessibleRole role) {
  auto* line = Gtk::manage(Glib::wrap(GTK_LABEL(
      g_object_new(GTK_TYPE_LABEL, "accessible-role", role, nullptr))));
  line->add_css_class("ur-caption");
  line->set_xalign(0);
  line->set_wrap(true);
  // an address has no spaces to break at
  line->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  line->set_hexpand(true);
  line->set_visible(false);
  return line;
}

// Shows `text` on an announced line in `tone`, or hides the line for "". The
// line's role says what it is; a change of its words is also spoken where
// GTK can (4.14 and later), while the line is on screen.
void ShowAnnouncedLine(Gtk::Label& line, const Glib::ustring& text, const Rgba& tone) {
  if (text.empty()) {
    line.set_visible(false);
    line.set_text("");
    return;
  }
  const bool changed = !line.get_visible() || line.get_text() != text;
  SetToned(line, tone, text);
  kit::SetAccessibleLabel(line, text);
  line.set_visible(true);
#if GTK_CHECK_VERSION(4, 14, 0)
  if (changed && line.get_mapped()) {
    gtk_accessible_announce(GTK_ACCESSIBLE(line.gobj()), text.c_str(),
                            GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
  }
#else
  (void)changed;
#endif
}

// The row's error code ProductUpdatesFailure.hpp decides is the sdk's.
static_assert(std::string_view(urnet::ProductUpdatesEmailErrorFailed) ==
                      product_updates::kErrorFailed &&
                  std::string_view(urnet::ProductUpdatesEmailErrorOutcomeUnknown) ==
                      product_updates::kErrorOutcomeUnknown &&
                  std::string_view(urnet::ProductUpdatesEmailErrorNotSent) ==
                      product_updates::kErrorNotSent &&
                  std::string_view(urnet::ProductUpdatesEmailErrorRetryShortly) ==
                      product_updates::kErrorRetryShortly,
              "the product-updates failure codes are the sdk's");

// The words for why the product-updates tick stayed off or its change was
// refused (urnet::ProductUpdatesEmailError*): "" for none, and for an email
// login, which only rebuilds the row; an unknown refusal reads as a failure.
Glib::ustring ProductUpdatesErrorText(const std::string& code) {
  if (code.empty() || code == urnet::ProductUpdatesEmailErrorEmailLogin) return {};
  if (code == urnet::ProductUpdatesEmailErrorEmpty) {
    return T_("product_updates_email_empty", "Enter your email address to turn this on.");
  }
  if (code == urnet::ProductUpdatesEmailErrorInvalid) {
    return T_("email_change_invalid_email", "Enter a valid email address.");
  }
  if (code == urnet::ProductUpdatesEmailErrorRateLimited) {
    return T_("product_updates_email_rate_limited",
              "We've sent several links already. Try again later.");
  }
  // a change the read could not show: the row shows what's saved (LIN-10)
  if (code == urnet::ProductUpdatesEmailErrorOutcomeUnknown) {
    return T_("product_updates_email_outcome_unknown",
              "We couldn't confirm the change. This shows what's saved.");
  }
  if (code == urnet::ProductUpdatesEmailErrorNotSent) {
    return T_(kApiSignInAgain.key, kApiSignInAgain.english);
  }
  if (code == urnet::ProductUpdatesEmailErrorRetryShortly) {
    return T_(kApiBusy.key, kApiBusy.english);
  }
  return T_("product_updates_email_failed", "Couldn't save. Check your connection and try again.");
}

// The product-updates row for a preferences read (sdk NewProductUpdatesView,
// which holds every rule of it); nothing when the sdk could not answer, which
// the row treats as a failed read.
std::optional<urnet::ProductUpdatesView> ProductUpdatesViewOf(
    const urnet::AccountPreferencesGetResult& preferences) {
  try {
    return urnet::newProductUpdatesView(preferences);
  } catch (const std::exception& e) {
    g_warning("settings: the product-updates row could not be read: %s", e.what());
    return std::nullopt;
  }
}

// Where "Launch URnetwork on system startup" lives (LaunchAtStartup.hpp).
startup::Locations StartupLocations() {
  startup::Locations locations;
  locations.configDir = g_get_user_config_dir();
  return locations;
}

// ValueRow: the same row with a right-aligned, trimmed, muted readout. The
// value is never touched for accessibility — its text IS its name.
Gtk::Label* AddValueRow(Gtk::Box& host, const Glib::ustring& label,
                        const Glib::ustring& note = {}) {
  auto row = kit::MakePaneTwoLineRow(label, note, kRowTall);
  auto* value = Gtk::make_managed<Gtk::Label>();
  value->add_css_class("ur-value");  // family + size; the tone is a markup run
  value->set_xalign(1.f);
  value->set_valign(Gtk::Align::CENTER);
  value->set_ellipsize(Pango::EllipsizeMode::END);
  value->set_max_width_chars(30);  // windows MaxWidth 260
  row.trailing->append(*value);
  host.append(*row.root);
  return value;
}

// ButtonRow: the same row with an action verb on the right. GTK carries no
// separate FullDescription channel, so the button's name is "verb. row label"
// — the verb first, the way the windows pair announces. *noteOut, when given,
// gets the note's label, for a row whose note changes.
Gtk::Button* AddButtonRow(Gtk::Box& host, const Glib::ustring& label,
                          const Glib::ustring& note, const Glib::ustring& action,
                          Gtk::Label** noteOut = nullptr) {
  auto row = kit::MakePaneTwoLineRow(label, note, kRowTall);
  if (noteOut != nullptr) *noteOut = row.note;
  auto* button = Gtk::make_managed<Gtk::Button>(action);
  button->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*button, action + ". " + label);
  row.trailing->append(*button);
  host.append(*row.root);
  return button;
}

// A value row with Copy beside its value, as Account's client ID row: for a
// value people are asked to send. The value is set before anything can press.
Gtk::Button* AddCopyValueRow(Gtk::Box& host, const Glib::ustring& label,
                             const Glib::ustring& text) {
  auto row = kit::MakePaneTwoLineRow(label, {}, kRowTall);
  auto* value = Gtk::make_managed<Gtk::Label>();
  value->add_css_class("ur-value");  // family + size; the tone is a markup run
  value->set_xalign(1.f);
  value->set_valign(Gtk::Align::CENTER);
  value->set_ellipsize(Pango::EllipsizeMode::END);
  value->set_max_width_chars(30);  // windows MaxWidth 260
  ApplyFieldState(*value, SettingsFieldState::Loaded, text);
  row.trailing->append(*value);
  const Glib::ustring action = T_("copy", "Copy");
  auto* copy = Gtk::make_managed<Gtk::Button>(action);
  copy->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*copy, action + ". " + label);
  row.trailing->append(*copy);
  host.append(*row.root);
  return copy;
}

// Go strings.TrimSpace parity — a box of spaces is not a name and not a query.
std::string TrimSpace(const std::string& text) {
  static const char* kWs = " \t\n\v\f\r";
  const auto begin = text.find_first_not_of(kWs);
  if (begin == std::string::npos) return {};
  const auto end = text.find_last_not_of(kWs);
  return text.substr(begin, end - begin + 1);
}

}  // namespace

// =============================================================================
// §6.1 DeviceNameSheet — edit this device's name
// =============================================================================
// The sheet names the client THIS JWT was issued to: device_id is left unset
// deliberately, so the server resolves "this device" and a stale cached id can
// never rename someone else's client.
class SettingsDeviceNameSheet : public Gtk::Window {
 public:
  SettingsDeviceNameSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
    set_transient_for(parent);
    set_modal(true);
    set_title(T_("edit_device_name", "Edit device name"));
    set_default_size(kSheetDeviceName, -1);
    set_resizable(false);
    set_hide_on_close(true);
    add_css_class("ur-sheet");  // sheets sit ABOVE the page: #151515
    CloseOnDismiss(*this);

    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    box->set_margin(24);

    auto* heading =
        Gtk::make_managed<Gtk::Label>(T_("edit_device_name", "Edit device name"));
    heading->add_css_class("ur-step-heading");
    heading->set_xalign(0);
    box->append(*heading);

    auto* fieldLabel = Gtk::make_managed<Gtk::Label>(T_("device_name", "Device name"));
    fieldLabel->add_css_class("ur-input-label");
    fieldLabel->set_xalign(0);
    box->append(*fieldLabel);

    entry_ = Gtk::make_managed<Gtk::Entry>();
    entry_->add_css_class("ur-input");
    kit::SetAccessibleLabel(*entry_, T_("device_name", "Device name"));
    entry_->signal_activate().connect([this] { Submit(); });
    box->append(*entry_);

    error_ = Gtk::make_managed<Gtk::Label>();
    error_->add_css_class("ur-caption");
    error_->set_xalign(0);
    error_->set_wrap(true);
    error_->set_visible(false);
    box->append(*error_);

    auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    actions->set_halign(Gtk::Align::END);
    actions->set_margin_top(8);
    auto* cancel = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
    cancel->signal_clicked().connect([this] { set_visible(false); });
    actions->append(*cancel);
    save_ = Gtk::make_managed<Gtk::Button>(T_("save", "Save"));
    save_->add_css_class("suggested-action");  // the dialog-primary role
    save_->signal_clicked().connect([this] { Submit(); });
    actions->append(*save_);
    box->append(*actions);

    set_child(*box);
    // Enter in the field submits; Save is the DEFAULT action of this sheet
    // (the one sheet on this destination where Enter should commit).
    save_->set_receives_default(true);
    set_default_widget(*save_);
  }

  // The page updates its cached name + row from here (one writer per surface).
  std::function<void(const std::string& name)> on_saved;

  void Open(const std::string& currentName) {
    ++*epoch_;  // orphan any save still in flight from a previous presentation
    saving_ = false;
    error_->set_visible(false);
    entry_->set_text(currentName);  // display-only prefill

    const bool session = host_.IsLoggedIn();
    entry_->set_sensitive(session);
    save_->set_sensitive(session);
    if (!session) {
      // NOT a disabled field with no explanation: the sheet says which of the
      // six states it is in.
      ApplyFieldState(*error_, SettingsFieldState::NoSession);
      error_->set_visible(true);
    }
    present();
  }

 private:
  void ShowError(const Glib::ustring& message) {
    SetToned(*error_, kUrDanger, message);
    error_->set_visible(true);
  }

  void Submit() {
    if (saving_ || !host_.IsLoggedIn()) return;
    const std::string name = TrimSpace(entry_->get_text().raw());
    if (name.empty()) return;  // an empty name is a SILENT no-op, not an error

    saving_ = true;
    save_->set_sensitive(false);
    error_->set_visible(false);

    urnet::DeviceSetNameArgs args{};
    args.device_name = name;  // device_id deliberately unset: "this device"

    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    host_.api().deviceSetName(
        std::optional<urnet::DeviceSetNameArgs>(args),
        [this, epoch, seen, name](std::optional<urnet::DeviceSetNameResult> result,
                                  std::optional<std::string> err) {
          PostToMain([this, epoch, seen, name, result = std::move(result),
                      err = std::move(err)] {
            if (*epoch != seen) return;  // a newer Open() owns the sheet
            saving_ = false;
            save_->set_sensitive(true);  // on EVERY path

            // Server error first (it says WHAT was wrong), then the transport
            // error, then the store's generic line.
            std::string message;
            if (result && result->error) message = result->error->message;
            if (message.empty() && err) message = *err;
            const bool ok = !err.has_value() && result.has_value() && !result->error;
            if (!ok) {
              g_warning("settings: deviceSetName failed: %s",
                        message.empty() ? "(no error text)" : message.c_str());
              ShowError(message.empty()
                            ? Glib::ustring(T_("error_updating_device_name",
                                               "There was an error updating the device "
                                               "name."))
                            : Glib::ustring(message));
              return;
            }
            if (on_saved) on_saved(name);
            set_visible(false);
          });
        });
  }

  SdkHost& host_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  Gtk::Entry* entry_ = nullptr;
  Gtk::Label* error_ = nullptr;
  Gtk::Button* save_ = nullptr;
  bool saving_ = false;
};

// =============================================================================
// Excluded exit locations — places a connection's picks avoid
// =============================================================================
// The countries, regions (such as US states) and cities the user excludes
// (sdk exit_location_preferences.go). The list lives in the GUI's LocalState;
// the provider location search the location list asks finds places to add;
// every change applies to a connection in place
// (SdkHost::SetExcludedExitLocation). A newer query or a reopen drops an
// older answer.
class SettingsExcludedExitLocationsSheet : public Gtk::Window {
 public:
  SettingsExcludedExitLocationsSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
    set_transient_for(parent);
    set_modal(true);
    set_title(T_("excluded_exit_locations", "Excluded exit locations"));
    set_default_size(kSheetBlocked, 560);
    set_hide_on_close(true);
    add_css_class("ur-sheet");
    CloseOnDismiss(*this);

    auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    box->set_margin(24);

    auto* heading = Gtk::make_managed<Gtk::Label>(
        T_("excluded_exit_locations", "Excluded exit locations"));
    heading->add_css_class("ur-step-heading");
    heading->set_xalign(0);
    box->append(*heading);

    auto* description = Gtk::make_managed<Gtk::Label>(
        T_("excluded_exit_locations_description",
           "Connections won't use exits in these places, unless you pick one of them "
           "directly."));
    description->add_css_class("ur-caption");
    description->set_xalign(0);
    description->set_wrap(true);
    box->append(*description);

    excludedPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    box->append(*excludedPanel_);
    empty_ = Gtk::make_managed<Gtk::Label>();
    empty_->add_css_class("ur-caption");
    empty_->set_xalign(0);
    empty_->set_wrap(true);
    SetToned(*empty_, kUrTextFaint,
             T_("no_excluded_exit_locations",
                "No excluded locations yet. Search for a country, region or city to exclude "
                "it."));
    box->append(*empty_);

    box->append(*kit::MakeDivider());

    search_ = Gtk::make_managed<Gtk::SearchEntry>();
    DismissOnStopSearch(*search_);
    search_->set_placeholder_text(
        T_("search_exit_locations_placeholder", "Search countries, regions and cities"));
    // a placeholder is NOT an accessible name
    kit::SetAccessibleLabel(
        *search_, T_("search_exit_locations_placeholder", "Search countries, regions and cities"));
    search_->signal_search_changed().connect([this] { Search(); });
    box->append(*search_);

    resultsPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    box->append(*resultsPanel_);

    scroller->set_child(*box);
    set_child(*scroller);
  }

  void Open() {
    ++*epoch_;  // an answer still in flight from a previous presentation dies
    results_.clear();
    search_->set_text("");
    RenderExcluded();
    RenderResults();
    present();
  }

 private:
  void RenderExcluded() {
    RemoveAllChildren(*excludedPanel_);
    const auto excluded = host_.ExcludedExitLocations();
    empty_->set_visible(excluded.empty());
    for (const auto& location : excluded) {
      excludedPanel_->append(*MakeRow(location, T_("remove", "Remove"), false));
    }
  }

  // The search's places the sdk lets the user exclude, less the excluded ones.
  void RenderResults() {
    RemoveAllChildren(*resultsPanel_);
    const auto excluded = host_.ExcludedExitLocations();
    for (const auto& location : results_) {
      if (!urnet::canExcludeExitLocation(location)) continue;
      const bool already = std::any_of(excluded.begin(), excluded.end(), [&](const auto& kept) {
        return IsLocationSelected(std::optional<urnet::ConnectLocation>(kept), location);
      });
      if (!already) {
        resultsPanel_->append(*MakeRow(location, T_("exclude_exit_location", "Exclude"), true));
      }
    }
  }

  // The country a region or a city is in, "" for a country: there is a
  // Georgia of each kind.
  static std::string CountryLine(const urnet::ConnectLocation& location) {
    if (location.location_type && *location.location_type == urnet::LocationTypeCountry) {
      return {};
    }
    std::string country = CountryDisplayName(location.country_code.value_or(std::string()));
    if (country.empty()) country = location.country.value_or(std::string());
    return SanitizeExternalDisplayText(country);
  }

  Gtk::Widget* MakeRow(const urnet::ConnectLocation& location, const char* action, bool exclude) {
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    column->set_hexpand(true);
    column->set_valign(Gtk::Align::CENTER);
    auto* name =
        Gtk::make_managed<Gtk::Label>(SanitizeExternalDisplayText(LocationDisplayName(location)));
    name->set_xalign(0);
    name->set_ellipsize(Pango::EllipsizeMode::END);
    column->append(*name);
    if (const std::string country = CountryLine(location); !country.empty()) {
      auto* caption = Gtk::make_managed<Gtk::Label>(country);
      caption->add_css_class("ur-caption");
      caption->set_xalign(0);
      caption->set_ellipsize(Pango::EllipsizeMode::END);
      column->append(*caption);
    }
    row->append(*column);
    auto* button = Gtk::make_managed<Gtk::Button>(action);
    button->add_css_class("flat");
    const urnet::ConnectLocation locationCopy = location;
    button->signal_clicked().connect([this, locationCopy, exclude] {
      host_.SetExcludedExitLocation(locationCopy, exclude);
      RenderExcluded();
      RenderResults();
    });
    row->append(*button);
    return row;
  }

  void Search() {
    const std::string query = TrimLocationQuery(search_->get_text().raw());
    auto epoch = epoch_;
    const uint64_t seen = ++*epoch_;
    if (query.empty()) {
      results_.clear();
      RenderResults();
      return;
    }
    urnet::FindLocationsArgs args;
    args.query = query;
    host_.api().findProviderLocations(
        args, [this, epoch, seen, query](std::optional<urnet::FindLocationsResult> result,
                                         std::optional<std::string> err) {
          PostToMain([this, epoch, seen, query, result = std::move(result), err = std::move(err)] {
            if (*epoch != seen) return;
            results_.clear();
            if (result && !err) {
              if (auto filtered = urnet::getFilteredLocationsFromResult(result, query)) {
                for (const auto* list : {&filtered->BestMatches, &filtered->Countries,
                                         &filtered->Regions, &filtered->Cities}) {
                  if (*list) results_.insert(results_.end(), (*list)->begin(), (*list)->end());
                }
              }
            }
            RenderResults();
          });
        });
  }

  SdkHost& host_;
  Gtk::Box* excludedPanel_ = nullptr;
  Gtk::Label* empty_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Box* resultsPanel_ = nullptr;
  std::vector<urnet::ConnectLocation> results_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
};

// =============================================================================
// §6.2 BlockedLocationsSheet — the network's blocked countries
// =============================================================================
// Drawn from the sdk's BlockedLocationsViewController: the network's blocked
// locations, the countries a block can add (every provider country not
// blocked yet, matched by the search, whatever the location list's search or
// post-quantum filter), and the blocks and unblocks with their errors. Both
// lists say their own state, so a 401 never reads as "No blocked locations".
class SettingsBlockedLocationsSheet : public Gtk::Window {
 public:
  SettingsBlockedLocationsSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
    set_transient_for(parent);
    set_modal(true);
    set_title(T_("blocked_locations", "Blocked Locations"));
    set_default_size(kSheetBlocked, 560);
    set_hide_on_close(true);
    add_css_class("ur-sheet");
    CloseOnDismiss(*this);
    signal_hide().connect([epoch = epoch_] { ++*epoch; });

    auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    box->set_margin(24);

    auto* heading =
        Gtk::make_managed<Gtk::Label>(T_("blocked_locations", "Blocked Locations"));
    heading->add_css_class("ur-step-heading");
    heading->set_xalign(0);
    box->append(*heading);

    blockedPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    box->append(*blockedPanel_);
    blockedEmpty_ = Gtk::make_managed<Gtk::Label>();
    blockedEmpty_->add_css_class("ur-caption");
    blockedEmpty_->set_xalign(0);
    blockedEmpty_->set_wrap(true);
    SetToned(*blockedEmpty_, kUrTextFaint,
             T_("no_blocked_locations", "No blocked locations"));
    box->append(*blockedEmpty_);

    box->append(*kit::MakeDivider());  // card mode: dialogs DO draw dividers

    auto* pickerLabel = Gtk::make_managed<Gtk::Label>(
        T_("select_country_to_block", "Select country to block"));
    pickerLabel->add_css_class("ur-caption");
    pickerLabel->set_xalign(0);
    box->append(*pickerLabel);

    search_ = Gtk::make_managed<Gtk::SearchEntry>();
    DismissOnStopSearch(*search_);
    search_->set_placeholder_text(T_("search_placeholder", "Search for all locations"));
    // a placeholder is NOT an accessible name
    kit::SetAccessibleLabel(*search_,
                            T_("select_country_to_block", "Select country to block"));
    search_->signal_search_changed().connect([this] {
      if (controller_) controller_->setCandidateQuery(search_->get_text().raw());
    });
    box->append(*search_);

    auto* countryScroll = Gtk::make_managed<Gtk::ScrolledWindow>();
    countryScroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    countryScroll->set_max_content_height(kCountryScrollMax);
    countryScroll->set_propagate_natural_height(true);
    countryPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    countryScroll->set_child(*countryPanel_);
    box->append(*countryScroll);

    error_ = Gtk::make_managed<Gtk::Label>();
    error_->add_css_class("ur-caption");
    error_->set_xalign(0);
    error_->set_wrap(true);
    error_->set_visible(false);
    box->append(*error_);

    scroller->set_child(*box);
    set_child(*scroller);
  }

  ~SettingsBlockedLocationsSheet() override {
    ++*epoch_;
    CloseController();
  }

  // Opens for the session `authEpoch`, from either door (the Settings row or
  // the Network page): the lists are the sdk's BlockedLocationsViewController
  // on that session's Api, and nothing from an earlier presentation or
  // another session reaches them.
  void Open(uint64_t authEpoch) {
    ++*epoch_;  // every push from a previous presentation's controller dies
    authEpoch_ = authEpoch;
    error_->set_visible(false);
    present();
    CloseController();
    // The lists gate on the signed-in session the window shows, NOT on "the
    // api exists" (that is true from SDK init, long before a login).
    if (!SessionCurrent()) {
      noSession_ = true;
      snapshot_.reset();
      RenderBlocked();
      RenderCountries();
      return;
    }
    noSession_ = false;
    controller_ = host_.api().openBlockedLocationsViewController();
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    // on an sdk thread, or this one inside an action: read back on the main
    // loop, for this presentation in its session only. The epoch lives past
    // the window: it is checked before anything touches this.
    controllerSub_.emplace(controller_->addBlockedLocationsListener([this, epoch, seen] {
      PostToMain([this, epoch, seen] {
        if (*epoch != seen || !CanUseSession()) return;
        Publish();
      });
    }));
    controller_->setCandidateQuery(search_->get_text().raw());
    controller_->start();
    Publish();
  }

  // The session changed under the sheet: it closes with its controller, and
  // nothing asked for in the session before shows.
  void CloseForAuthChange() {
    ++*epoch_;
    set_visible(false);
    CloseController();
    noSession_ = true;
    snapshot_.reset();
    error_->set_visible(false);
    search_->set_text({});
    RenderBlocked();
    RenderCountries();
  }

 private:
  bool SessionCurrent() const { return host_.AuthEpochCurrent(authEpoch_) && host_.IsLoggedIn(); }
  bool CanUseSession() const { return get_visible() && SessionCurrent(); }

  void CloseController() {
    controllerSub_.reset();
    if (controller_) controller_->close();
    controller_.reset();
  }

  // the controller's snapshot, and its error said once
  void Publish() {
    if (!controller_) return;
    snapshot_ = controller_->getSnapshot();
    if (snapshot_ && snapshot_->Error == urnet::BlockedLocationsErrorBlockFailed) {
      ShowError(T_("blocked_location_could_not_be_added_please_try",
                   "Blocked location could not be added. Please try again later."));
      controller_->clearError();
    } else if (snapshot_ && snapshot_->Error == urnet::BlockedLocationsErrorUnblockFailed) {
      ShowError(T_("blocked_location_could_not_be_removed_please_try",
                   "Blocked location could not be removed. Please try again later."));
      controller_->clearError();
    }
    RenderBlocked();
    RenderCountries();
  }

  void RenderBlocked() {
    RemoveAllChildren(*blockedPanel_);
    std::vector<urnet::BlockedLocation> blocked;
    if (snapshot_ && snapshot_->BlockedLocations) blocked = *snapshot_->BlockedLocations;
    SettingsFieldState state = SettingsFieldState::Loading;
    if (noSession_) {
      state = SettingsFieldState::NoSession;
    } else if (snapshot_ && snapshot_->BlockedState == urnet::BlockedLocationsStateFailed) {
      state = SettingsFieldState::Failed;
    } else if (snapshot_ && snapshot_->BlockedState == urnet::BlockedLocationsStateLoaded) {
      state = blocked.empty() ? SettingsFieldState::Empty : SettingsFieldState::Loaded;
    }
    if (state != SettingsFieldState::Loaded || blocked.empty()) {
      // The genuine-empty case gets the SPECIFIC line; every other state gets
      // its own words, so a 401 never reads as "nothing is blocked".
      if (state == SettingsFieldState::Empty) {
        // the SPECIFIC line beats the generic "None"
        SetToned(*blockedEmpty_, kUrTextFaint,
                 T_("no_blocked_locations", "No blocked locations"));
      } else {
        ApplyFieldState(*blockedEmpty_, state);
      }
      blockedEmpty_->set_visible(true);
      if (blocked.empty()) return;
    } else {
      blockedEmpty_->set_visible(false);
    }
    // a row drawn for an earlier presentation, or in another session, does nothing
    const auto epoch = epoch_;
    const uint64_t seen = *epoch;
    for (const auto& location : blocked) {
      auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
      auto* name = Gtk::make_managed<Gtk::Label>(location.location_name);
      name->add_css_class("ur-body");
      name->set_xalign(0);
      name->set_hexpand(true);
      name->set_ellipsize(Pango::EllipsizeMode::END);
      row->append(*name);
      auto* remove = Gtk::make_managed<Gtk::Button>(T_("remove", "Remove"));
      remove->add_css_class("flat");
      remove->add_css_class("ur-danger-text");
      remove->set_valign(Gtk::Align::CENTER);
      kit::SetAccessibleLabel(*remove, Glib::ustring(T_("remove", "Remove")) + ". " +
                                           location.location_name);
      // an entry the server gave no id for cannot be unblocked — say so by
      // disabling, never by a click that silently does nothing
      remove->set_sensitive(location.location_id.has_value() && !snapshot_->Processing);
      remove->signal_clicked().connect([this, epoch, seen, location] {
        if (*epoch != seen || !controller_ || !CanUseSession()) return;
        error_->set_visible(false);
        controller_->unblock(location);
      });
      row->append(*remove);
      blockedPanel_->append(*row);
    }
  }

  void RenderCountries() {
    RemoveAllChildren(*countryPanel_);
    const auto epoch = epoch_;
    const uint64_t seen = *epoch;
    if (snapshot_ && snapshot_->Candidates) {
      for (const auto& country : *snapshot_->Candidates) {
        const std::string name = country.name.value_or(std::string());
        auto* button = Gtk::make_managed<Gtk::Button>();
        button->add_css_class("flat");
        auto* label = Gtk::make_managed<Gtk::Label>(name);
        label->set_xalign(0);
        label->set_hexpand(true);
        label->set_ellipsize(Pango::EllipsizeMode::END);
        button->set_child(*label);
        kit::SetAccessibleLabel(*button, name);
        button->set_sensitive(!snapshot_->Processing);
        button->signal_clicked().connect([this, epoch, seen, country] {
          if (*epoch != seen || !controller_ || !CanUseSession()) return;
          error_->set_visible(false);
          controller_->block(country);
        });
        countryPanel_->append(*button);
      }
    }
    // What the candidate list says, the sdk's: loading, failed, or no country
    // matching the search. "No session" is this sheet's own.
    auto* line = Gtk::make_managed<Gtk::Label>();
    line->add_css_class("ur-caption");
    line->set_xalign(0);
    line->set_wrap(true);
    if (noSession_) {
      ApplyFieldState(*line, SettingsFieldState::NoSession);
    } else if (!snapshot_ || snapshot_->CandidatesNotice == urnet::LocationsFeedNoticeLoading) {
      ApplyFieldState(*line, SettingsFieldState::Loading);
    } else if (snapshot_->CandidatesNotice == urnet::LocationsFeedNoticeFailed) {
      ApplyFieldState(*line, SettingsFieldState::Failed);
    } else if (snapshot_->CandidatesNotice == urnet::LocationsFeedNoticeNoResults) {
      SetToned(*line, kUrTextFaint, T_("no_locations_found", "No locations found"));
    } else {
      return;
    }
    countryPanel_->append(*line);
  }

  void ShowError(const Glib::ustring& message) {
    error_->set_text(message);
    error_->set_visible(true);
  }

  SdkHost& host_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  uint64_t authEpoch_ = 0;

  Gtk::Box* blockedPanel_ = nullptr;
  Gtk::Label* blockedEmpty_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Box* countryPanel_ = nullptr;
  Gtk::Label* error_ = nullptr;

  std::optional<urnet::BlockedLocationsViewController> controller_;
  std::optional<urnet::Sub> controllerSub_;
  // the controller's last snapshot; with no session there is none
  std::optional<urnet::BlockedLocationsSnapshot> snapshot_;
  bool noSession_ = false;
};

// =============================================================================
// SettingsPage
// =============================================================================

SettingsPage::SettingsPage(SdkHost& host)
    : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0), host_(host) {
  EnsureBrandCss();   // the pane-shell vocabulary
  EnsureDrawerCss();  // .ur-caption / .ur-label-faint / the card styles
  set_hexpand(true);
  set_vexpand(true);

  // THREE EQUAL COLUMNS. A size group pins the three pane roots to one
  // request; hexpand then splits the remainder evenly, so the panes stay equal
  // whatever their content measures. (At the 2062dip reference window each is
  // ~660dip — the "constrained settings column" measure the row metrics were
  // chosen for.)
  paneSizes_ = Gtk::SizeGroup::create(Gtk::SizeGroup::Mode::HORIZONTAL);

  paneA_ = kit::MakePane(T_("general", "General"));
  paneA_.root->set_hexpand(true);
  kit::SetAccessibleLabel(*paneA_.root, T_("general", "General"));
  BuildGeneralSection(*paneA_.content);
  BuildAppearanceSection(*paneA_.content);
  BuildConnectionsSection(*paneA_.content);
  sidecarRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  paneA_.content->append(*sidecarRows_);
  // The second doors at the foot of pane A (SettingsFold.hpp, see
  // ApplyBreakpoint), each in its own group so it never reads as a
  // Connections row: the About pane while About is folded (the version rows,
  // Licenses and Stay in touch, whose DePIN Hub and protocol links have no
  // other door), then the Advanced mode toggle while Device is. All three
  // panes show until the first fold.
  aboutFoldHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  aboutFoldHost_->append(*kit::MakePaneGroupHeader(T_("about", "About")).root);
  BuildVersionSection(*aboutFoldHost_);
  AddLicensesRow(*aboutFoldHost_);
  BuildStayInTouchSection(*aboutFoldHost_);
  aboutFoldHost_->set_visible(false);
  paneA_.content->append(*aboutFoldHost_);
  deviceFoldHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  BuildAdvancedFoldSection(*deviceFoldHost_);
  deviceFoldHost_->set_visible(false);
  paneA_.content->append(*deviceFoldHost_);
  paneSizes_->add_widget(*paneA_.root);
  append(*paneA_.root);

  ruleB_ = kit::MakePaneVRule();
  append(*ruleB_);

  paneB_ = kit::MakePane(T_("device", "Device"));
  paneB_.root->set_hexpand(true);
  kit::SetAccessibleLabel(*paneB_.root, T_("device", "Device"));
  BuildDeviceSection(*paneB_.content);
  BuildIdentitySection(*paneB_.content);
  BuildAdvancedSection(*paneB_.content);
  paneSizes_->add_widget(*paneB_.root);
  append(*paneB_.root);

  ruleC_ = kit::MakePaneVRule();
  append(*ruleC_);

  paneC_ = kit::MakePane(T_("about", "About"));
  paneC_.root->set_hexpand(true);
  kit::SetAccessibleLabel(*paneC_.root, T_("about", "About"));
  BuildVersionSection(*paneC_.content);
  AddLicensesRow(*paneC_.content);  // closes the About group, above Stay in touch
  BuildStayInTouchSection(*paneC_.content);
  paneSizes_->add_widget(*paneC_.root);
  append(*paneC_.root);

  // Build-time state: no round trips, no session required. The advanced-mode
  // toggle seeds from the STANDING value (valid at any time, restored from
  // disk before any view exists) rather than waiting for a change that is
  // never coming.
  ApplyLocalDeviceState();
}

SettingsPage::~SettingsPage() {
  // Retire the page's pending replies before destroying its widgets.
  ++*epoch_;
  ++*productUpdatesEpoch_;
  holdEnd_.disconnect();
  blockedSheetVisibility_.disconnect();
}

// ---- load pipeline (§9) -----------------------------------------------------

void SettingsPage::Load() {
  ++*epoch_;  // drop every completion armed for the previous session
  // A new visit: the product-updates row as the server has it, and a tick
  // turned on in it was turned on in Settings, unless the prompt opened it
  // (ShowProductUpdatesFromPrompt, after this).
  productUpdatesSurface_ = urnet::ProductUpdatesSurfaceSettings;
  focusProductUpdatesEmail_ = false;
  productUpdatesEmailEdited_ = false;
  ShowProductUpdatesError({});

  // 1. Local state first: no round trips, correct with no session at all.
  ApplyLocalDeviceState();
  ApplyLaunchAtStartup();
  ApplyReminders();

  // 2. No session: EVERY server-backed field lands on NoSession and we return.
  //    Nothing may sit on a dash or an unresolving spinner. This branch is the
  //    Settings-owned half of windows ResetForSignOut — the account-subject
  //    fields it also clears live on the ACCOUNT destination.
  if (!host_.IsLoggedIn()) {
    deviceName_.clear();
    preferencesLoaded_ = false;
    ApplyFieldState(*deviceNameRow_.value, SettingsFieldState::NoSession);
    ApplyFieldState(*deviceSpecValue_, SettingsFieldState::NoSession);
    applyingPreference_ = true;  // echo guard: this write is not a user edit
    productUpdates_->set_active(false);
    applyingPreference_ = false;
    productUpdates_->set_sensitive(false);
    ApplyFieldState(*productUpdatesState_, SettingsFieldState::NoSession);
    productUpdatesStateRow_->set_visible(true);
    // ...and the email row of the account that left, with the answer of a
    // change of it still in flight
    ++*productUpdatesEpoch_;
    productUpdatesUpdating_ = false;
    FillProductUpdatesEmail({});
    ApplyProductUpdatesView(urnet::ProductUpdatesView{});
    // ...and the earnings email row, which nothing draws signed out
    ApplyEarningsEmail();
    return;
  }

  // 3. Signed in: the two server reads this destination owns.
  LoadDeviceInfo();
  LoadPreferences();
  // ...and the earnings email row as its controller has it, read again
  ApplyEarningsEmail();
  host_.RefreshEarningsEmail();
}

void SettingsPage::ApplyLocalDeviceState() {
  // client id: "" with no device. Everything device-scoped keys off it.
  clientId_ = host_.ClientId();

  // Kill switch: readable with no session and no tunnel — the preference lives
  // in the app's LocalState. kill switch == !routeLocal; the inversion lives
  // in SdkHost, never here.
  applyingKillSwitch_ = true;
  killSwitch_->set_active(host_.CurrentKillSwitch());
  applyingKillSwitch_ = false;
  ApplyKillSwitchState();
  // ...and ask the daemon what is REALLY installed. The preference is local
  // and instant; the enforcement leg is a control-socket round trip, so it
  // lands through the completion below rather than blocking this build path.
  {
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    host_.RefreshKillSwitchStatus([this, epoch, seen](KillSwitchStatus) {
      if (*epoch != seen) return;  // a newer presentation owns the page
      ApplyKillSwitchState();
    });
  }

  // Advanced mode: the standing value, replayed into both toggles. They only
  // write; this is the read side (and MainWindow's handler calls
  // SetAdvancedMode).
  SetAdvancedMode(host_.CurrentAdvancedMode());
}

void SettingsPage::LoadPreferences(bool quiet) {
  if (!quiet) {
    ApplyFieldState(*productUpdatesState_, SettingsFieldState::Loading);
    productUpdatesStateRow_->set_visible(true);
  }

  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  host_.api().accountPreferencesGet(
      [this, epoch, seen, quiet](std::optional<urnet::AccountPreferencesGetResult> result,
                                 std::optional<std::string> err) {
        PostToMain([this, epoch, seen, quiet, result = std::move(result),
                    err = std::move(err)] {
          if (*epoch != seen) return;  // a newer Load() owns the page
          std::optional<urnet::ProductUpdatesView> view;
          if (result && !err) view = ProductUpdatesViewOf(*result);
          if (!view) {
            g_warning("settings: accountPreferencesGet failed: %s",
                      err ? err->c_str() : "(no result)");
            // a quiet re-read leaves the row of an earlier read as it is
            if (quiet && preferencesLoaded_) return;
            // The toggle STAYS DISABLED: we do not know what the server holds,
            // and an enabled switch over an unknown value invites a write that
            // silently disagrees with the account.
            ApplyFieldState(*productUpdatesState_, SettingsFieldState::Failed);
            productUpdatesStateRow_->set_visible(true);
            return;
          }
          preferencesLoaded_ = true;
          // The toggle itself is the state now — the line has nothing to add.
          productUpdatesState_->set_text("");
          productUpdatesStateRow_->set_visible(false);
          // a change of the email row in flight answers with the row it made
          if (productUpdatesUpdating_) return;
          ApplyProductUpdatesView(*view);
        });
      });
}

void SettingsPage::RefreshPreferences() {
  // nothing to read with no session
  if (!host_.IsLoggedIn()) return;
  // the earnings email too, which its unsubscribe link stops outside the app
  host_.RefreshEarningsEmail();
  // a change in flight brings the row
  if (productUpdatesUpdating_) return;
  LoadPreferences(/*quiet=*/true);
}

void SettingsPage::ShowProductUpdatesFromPrompt() {
  productUpdatesSurface_ = urnet::ProductUpdatesSurfacePrompt;
  // the row opens the General pane
  if (paneA_.scroller) paneA_.scroller->get_vadjustment()->set_value(0);
  // the read Load started shows the field (ApplyProductUpdatesView)
  focusProductUpdatesEmail_ = true;
}

namespace {
// This device's name in the network as it was read or set last, for a start without the
// account's sign-in.
constexpr const char* kDeviceNameKey = "device_name";
void KeepDeviceName(const std::string& clientId, const std::string& name) {
  prefs::Set(kDeviceNameKey, nlohmann::json{{"client_id", clientId}, {"name", name}});
}
}  // namespace

void SettingsPage::LoadDeviceInfo() {
  if (clientId_.empty()) {
    // Signed in but the service is not up yet: "Attaching device controls…",
    // never "please login".
    const auto state = host_.IsLoggedIn() ? SettingsFieldState::NoDevice
                                          : SettingsFieldState::NoSession;
    ApplyFieldState(*deviceNameRow_.value, state);
    ApplyFieldState(*deviceSpecValue_, state);
    return;
  }
  const std::string clientId = clientId_;
  if (!host_.HasAccountSignIn()) {
    // the network's list needs the account's sign-in, which this page doesn't ask for
    // (AccountSignIn.hpp): the name read last, or the one this device was added with
    const auto kept = prefs::Get<nlohmann::json>(kDeviceNameKey, {});
    deviceName_ = kept.is_object() && kept.value("client_id", std::string()) == clientId
                      ? kept.value("name", std::string())
                      : UrDeviceDescription();
    ApplyFieldState(*deviceNameRow_.value,
                    deviceName_.empty() ? SettingsFieldState::Empty : SettingsFieldState::Loaded,
                    deviceName_);
    ApplyFieldState(*deviceSpecValue_, SettingsFieldState::Loaded, UrDeviceSpec());
    return;
  }
  ApplyFieldState(*deviceNameRow_.value, SettingsFieldState::Loading);
  ApplyFieldState(*deviceSpecValue_, SettingsFieldState::Loading);

  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  host_.api().getNetworkClients(
      [this, epoch, seen, clientId](std::optional<urnet::NetworkClientsResult> result,
                                    std::optional<std::string> err) {
        PostToMain([this, epoch, seen, clientId, result = std::move(result),
                    err = std::move(err)] {
          if (*epoch != seen) return;
          const urnet::NetworkClientInfo* self = nullptr;
          if (result && !err && result->clients) {
            for (const auto& info : *result->clients) {
              if (info.client_id && *info.client_id == clientId) {
                self = &info;
                break;
              }
            }
          }
          if (!self) {
            // Two failures, one render: transport failure, and "the call
            // worked but this client is not in its OWN network's list" — the
            // second is not empty, it means something is wrong.
            g_warning("settings: getNetworkClients failed or this client is absent: %s",
                      err ? err->c_str() : "(client not in its own network list)");
            ApplyFieldState(*deviceNameRow_.value, SettingsFieldState::Failed);
            ApplyFieldState(*deviceSpecValue_, SettingsFieldState::Failed);
            return;
          }
          // device_name falls back to description (the client may never have
          // been named); an empty result is Empty ("None"), not blank.
          std::string name = self->device_name;
          if (name.empty()) name = self->description;
          deviceName_ = name;
          KeepDeviceName(clientId, name);
          ApplyFieldState(*deviceNameRow_.value,
                          name.empty() ? SettingsFieldState::Empty
                                       : SettingsFieldState::Loaded,
                          name);
          ApplyFieldState(*deviceSpecValue_,
                          self->device_spec.empty() ? SettingsFieldState::Empty
                                                    : SettingsFieldState::Loaded,
                          self->device_spec);
        });
      });
}

// ---- D5 advanced mode (§8) --------------------------------------------------

void SettingsPage::SetAdvancedMode(bool on) {
  // The APPLY path: MainWindow's handler replays the standing value here — the
  // same path a disk-restored value takes. It writes both toggles, pane B's
  // and its fold copy on pane A, so the two can never read differently, and
  // under the one guard so neither write echoes back out through SdkHost as a
  // user edit (assigning `active` raises the property-changed signal).
  if (!advancedMode_ || !advancedModeFold_) return;
  applyingAdvancedMode_ = true;
  if (advancedMode_->get_active() != on) advancedMode_->set_active(on);
  if (advancedModeFold_->get_active() != on) advancedModeFold_->set_active(on);
  applyingAdvancedMode_ = false;
}

void SettingsPage::OnAdvancedModeToggled(Gtk::Switch& source) {
  if (applyingAdvancedMode_) return;  // re-entrancy / echo guard
  // The one writer, and it only writes, from either door. SetAdvancedMode
  // persists first and publishes second; the publish comes back through the
  // host's handler into SetAdvancedMode(bool) above, so toggle-now and
  // on-at-launch cannot render differently.
  host_.SetAdvancedMode(source.get_active());
}

// ---- breakpoint (§1.1) ------------------------------------------------------

void SettingsPage::ApplyBreakpoint(int widthDip) {
  const int panes = settings_fold::PaneCount(widthDip);
  if (lastFold_ == panes) return;  // no-op unless the fold actually changes
  lastFold_ = panes;
  // A folded pane hides WITH its rule — a rule with nothing on its far side
  // reads as a broken layout.
  paneC_.root->set_visible(panes >= 3);
  ruleC_->set_visible(panes >= 3);
  paneB_.root->set_visible(panes >= 2);
  ruleB_->set_visible(panes >= 2);
  // The second doors follow their panes: exactly one copy of each shows.
  aboutFoldHost_->set_visible(settings_fold::AboutDoorsShown(panes));
  deviceFoldHost_->set_visible(settings_fold::DeviceDoorsShown(panes));
}

// ---- Pane A: General (§3.1) -------------------------------------------------

void SettingsPage::BuildGeneralSection(Gtk::Box& host) {
  // NO group header: the pane title already says "General"; a 28px strip
  // repeating it reads as a stutter.

  // Row 1 — the ACCOUNT preference. Disabled until the current value is read:
  // a switch you can flip before anyone knows what it holds is a lie.
  productUpdates_ =
      AddToggleRow(host, T_("send_product_updates", "Send me product updates"), {});
  productUpdates_->set_sensitive(false);
  productUpdates_->property_active().signal_changed().connect(
      [this] { OnProductUpdatesToggled(); });

  auto state = MakeProseRow({}, kStatePadY);
  productUpdatesState_ = state.line;
  productUpdatesStateRow_ = state.root;
  ApplyFieldState(*productUpdatesState_, SettingsFieldState::NoSession);
  host.append(*state.root);

  // Row 1b -- the tick's email field, for a network with no email login (a
  // seed phrase, a wallet, a guest), whose product updates have nowhere to go
  // without an address (sdk product_updates_email.go). Under the field, the
  // consent line; then why the tick stayed off, and the confirmation's state
  // with its resend. Hidden until a read says the network has no email login
  // (ApplyProductUpdatesView); the sdk holds every rule, this row only shows.
  {
    auto* row = kit::MakePaneRow(0);  // height 0: the block sets the height
    auto* block = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    block->set_hexpand(true);
    block->set_margin_top(kStatePadY);
    block->set_margin_bottom(kStatePadY);

    productUpdatesEmail_ = Gtk::make_managed<Gtk::Entry>();
    productUpdatesEmail_->add_css_class("ur-input");
    productUpdatesEmail_->set_hexpand(true);
    productUpdatesEmail_->set_placeholder_text(T_("site_app_email", "Email"));
    kit::SetAccessibleLabel(*productUpdatesEmail_, T_("site_app_email", "Email"));
    // an address: the email keyboard and autofill, and nothing that changes
    // what is typed
    productUpdatesEmail_->set_input_purpose(Gtk::InputPurpose::EMAIL);
    productUpdatesEmail_->set_input_hints(Gtk::InputHints::NO_SPELLCHECK |
                                          Gtk::InputHints::NO_EMOJI);
    productUpdatesEmail_->signal_changed().connect([this] {
      if (applyingProductUpdatesEmail_) return;
      // typing: a re-read keeps it, and the last refusal no longer applies
      productUpdatesEmailEdited_ = true;
      ShowProductUpdatesError({});
    });
    block->append(*productUpdatesEmail_);

    productUpdatesConsent_ = Gtk::make_managed<Gtk::Label>(
        T_("product_updates_email_consent",
           "We'll email product news and tips to this address once you confirm it from the "
           "link we send. Unsubscribe anytime."));
    productUpdatesConsent_->add_css_class("ur-caption");
    productUpdatesConsent_->set_xalign(0);
    productUpdatesConsent_->set_wrap(true);  // never trimmed: it is consent text
    productUpdatesConsent_->set_hexpand(true);
    block->append(*productUpdatesConsent_);

    productUpdatesError_ = MakeAnnouncedLine(GTK_ACCESSIBLE_ROLE_ALERT);
    block->append(*productUpdatesError_);
    productUpdatesStatus_ = MakeAnnouncedLine(GTK_ACCESSIBLE_ROLE_STATUS);
    block->append(*productUpdatesStatus_);

    productUpdatesResend_ = Gtk::make_managed<Gtk::Button>(
        T_("product_updates_email_resend", "Send the link again"));
    productUpdatesResend_->add_css_class("flat");
    productUpdatesResend_->set_halign(Gtk::Align::START);
    productUpdatesResend_->set_visible(false);
    productUpdatesResend_->signal_clicked().connect([this] {
      // the same change again: the server sends the confirmation again, as
      // often as it allows (a refusal shows the rate-limited line)
      if (productUpdatesView_.PendingConfirmation) {
        SendProductUpdates(true, productUpdatesView_.Email);
      }
    });
    block->append(*productUpdatesResend_);

    if (auto* inner = dynamic_cast<Gtk::Box*>(row->get_first_child())) {
      inner->append(*block);
    }
    productUpdatesEmailRow_ = row;
    productUpdatesEmailRow_->set_visible(false);
    host.append(*row);
  }

  // The earnings email, beside product updates (owner 2026-12-09: "Keep it,
  // add a toggle (Recommended)"): the email after each epoch the network
  // earned in, which its unsubscribe link stops. The sdk's account
  // preferences controller holds every rule (sdk earnings_email.go) and the
  // row only draws it (ApplyEarningsEmail): shown for a network that signs in
  // with an email, on a server that serves the setting.
  earningsEmail_ = AddToggleRow(host, T_("earnings_emails_setting", "Send me earnings emails"), {},
                                &earningsEmailRow_);
  earningsEmail_->property_active().signal_changed().connect([this] { OnEarningsEmailToggled(); });
  {
    // the line under it for a change that did not reach the server, the
    // product-updates row's alert
    auto* row = kit::MakePaneRow(0);  // height 0: the line sets the height
    earningsEmailError_ = MakeAnnouncedLine(GTK_ACCESSIBLE_ROLE_ALERT);
    earningsEmailError_->set_margin_top(kStatePadY);
    earningsEmailError_->set_margin_bottom(kStatePadY);
    if (auto* inner = dynamic_cast<Gtk::Box*>(row->get_first_child())) {
      inner->append(*earningsEmailError_);
    }
    earningsEmailErrorRow_ = row;
    host.append(*row);
  }
  ApplyEarningsEmail();

  // Row 1c — the trial reminder (owner 2026-11-30), on by default: a local
  // preference with this toggle its only writer, like the rows below. The
  // window applies the sdk's reminder plan when it changes
  // (MainWindow::ApplyTrialReminder): off cancels a reminder still to come.
  trialReminder_ = AddToggleRow(
      host, T_("settings_trial_reminder", "Trial reminder"),
      T_("settings_trial_reminder_description", "Notify me 2 days before my free trial ends"));
  trialReminder_->set_active(
      prefs::Get<bool>(trial_reminder::kEnabledPrefKey, trial_reminder::kEnabledByDefault));
  trialReminder_->property_active().signal_changed().connect([this] {
    const bool on = trialReminder_->get_active();
    prefs::Set(trial_reminder::kEnabledPrefKey, on);
    if (on_trial_reminder) on_trial_reminder(on);
  });

  // Row 1d — Data and plan alerts (owner 2026-12-15), on by default: a local
  // preference like the row above. It governs the desktop notifications for
  // low data and for a Pro year about to end, never the alerts in the window
  // (DataPlanAlerts.hpp); off withdraws one showing now.
  dataPlanAlerts_ = AddToggleRow(
      host, T_("settings_data_plan_alerts", "Data and plan alerts"),
      T_("settings_data_plan_alerts_description",
         "Notify me when today's free data is nearly used, or when a year of Pro is about to end."));
  dataPlanAlerts_->set_active(
      prefs::Get<bool>(plan_alerts::kAlertsPrefKey, plan_alerts::kAlertsByDefault));
  dataPlanAlerts_->property_active().signal_changed().connect([this] {
    const bool on = dataPlanAlerts_->get_active();
    prefs::Set(plan_alerts::kAlertsPrefKey, on);
    if (on_data_plan_alerts) on_data_plan_alerts(on);
  });

  // Row 2 — a LOCAL preference: no session gate, no FieldState, no echo guard
  // (this toggle is the only writer; nothing ever writes its state back).
  autoCheckUpdates_ = AddToggleRow(
      host, T_("upd_auto_check", "Check for updates automatically"),
      T_("upd_auto_check_note",
         "Look for new releases shortly after launch and every six hours. Nothing is "
         "ever installed without a click."));
  autoCheckUpdates_->set_active(prefs::Get<bool>(kAutoCheckKey, true));
  autoCheckUpdates_->property_active().signal_changed().connect([this] {
    const bool on = autoCheckUpdates_->get_active();
    if (updates_) {
      // The checker persists the key (whole-file read-modify-write, so it
      // cannot clobber advanced_mode beside it) and, when turned ON, checks
      // right away -- "in six hours" would be a strange answer to a user who
      // just asked for updates.
      updates_->SetAutoCheckEnabled(on);
    } else {
      prefs::Set(kAutoCheckKey, on);
    }
  });

  // Row 2b -- launch on system startup, as on macOS and Windows (owner
  // decision, 2026-10-05). The user's own autostart entry, so it needs no
  // session: off until the user turns it on, and a login then starts the app
  // in the tray (LaunchAtStartup.hpp). Read again on every Load(), since the
  // desktop's startup settings can switch it off too; hidden where the daemon
  // package's template is missing.
  launchAtStartup_ = AddToggleRow(
      host, T_("launch_urnetwork_on_system_startup", "Launch URnetwork on system startup"), {},
      &launchAtStartupRow_);
  startupLineRow_ =
      MakeProseRow(T_("settings_startup_sidecar_line",
                      "Mail arrives and Bot works on this computer only while URnetwork is "
                      "running."),
                   kStatePadY)
          .root;
  host.append(*startupLineRow_);
  ApplyLaunchAtStartup();
  launchAtStartup_->property_active().signal_changed().connect(
      [this] { OnLaunchAtStartupToggled(); });

  // Row 2c -- a check now, and the last check's outcome on the state line
  // under it, as the Windows Settings version section has them: whether this
  // build is current had no answer in Settings until a newer release came
  // along, and the only manual check was on the Advanced-only developer page.
  // CheckNow coalesces with a queued or running check. The line is written by
  // ApplyUpdateState (UpdateStatePresentation.hpp).
  checkNow_ = AddButtonRow(host, T_("dev_check_updates", "Check for updates"), {},
                           T_("upd_check_now", "Check now"));
  checkNow_->set_sensitive(false);  // until the window binds the checker
  checkNow_->signal_clicked().connect([this] {
    if (updates_) updates_->CheckNow();
  });
  {
    auto state = MakeProseRow({}, kStatePadY);
    updateState_ = state.line;
    updateStateRow_ = state.root;
    updateStateRow_->set_visible(false);
    host.append(*updateStateRow_);
  }

  // Row 3 -- the update notice. Hidden until a newer stable release is known
  // (UpdateChecker -> ApplyUpdate). The verb on the right follows the phase:
  // Install (the AppImage downloads, verifies and swaps itself), Relaunch,
  // Try again, Show file -- or Release page for the installs the app does
  // not replace, with the command for their package manager in the prose row
  // beneath, where it can be selected and copied.
  {
    auto row = kit::MakePaneTwoLineRow({}, {}, kRowTall);
    updateRow_ = row.root;
    updateTitle_ = row.title;
    updateNote_ = row.note;
    updateButton_ = Gtk::make_managed<Gtk::Button>();
    updateButton_->set_valign(Gtk::Align::CENTER);
    updateButton_->signal_clicked().connect([this] { OnUpdateButton(); });
    row.trailing->append(*updateButton_);
    updateRow_->set_visible(false);
    host.append(*updateRow_);

    auto command = MakeProseRow({}, kStatePadY);
    updateCommandRow_ = command.root;
    updateCommand_ = command.line;
    updateCommand_->set_selectable(true);
    updateCommand_->add_css_class("ur-mono-13");  // a command reads as one
    updateCommandRow_->set_visible(false);
    host.append(*updateCommandRow_);
  }
}

// Appearance (owner 2026-12-07; design1207 Appearance.dc.html): Dark, Light
// and Auto, the default, in the app's segmented control (the linked toggles of
// the Connect page's modes), over the line that says what Auto does. The
// toggles only write; the value in force comes back through SetAppearance.
void SettingsPage::BuildAppearanceSection(Gtk::Box& host) {
  host.append(*kit::MakePaneGroupHeader(T_("appearance", "Appearance")).root);
  auto* row = kit::MakePaneRow(0);  // height 0: the control sets the height
  auto* segmented = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
  segmented->add_css_class("linked");
  segmented->set_hexpand(true);
  segmented->set_margin_top(8);
  segmented->set_margin_bottom(8);
  kit::SetAccessibleLabel(*segmented, T_("appearance", "Appearance"));
  appearanceDark_ = Gtk::make_managed<Gtk::ToggleButton>(T_("appearance_dark", "Dark"));
  appearanceLight_ = Gtk::make_managed<Gtk::ToggleButton>(T_("appearance_light", "Light"));
  appearanceAuto_ = Gtk::make_managed<Gtk::ToggleButton>(T_("appearance_auto", "Auto"));
  appearanceLight_->set_group(*appearanceDark_);
  appearanceAuto_->set_group(*appearanceDark_);
  const std::pair<Gtk::ToggleButton*, theme::Appearance> choices[] = {
      {appearanceDark_, theme::Appearance::Dark},
      {appearanceLight_, theme::Appearance::Light},
      {appearanceAuto_, theme::Appearance::Auto},
  };
  for (const auto& choice : choices) {
    Gtk::ToggleButton* button = choice.first;
    const theme::Appearance appearance = choice.second;
    button->set_hexpand(true);
    segmented->append(*button);
    button->signal_toggled().connect([this, button, appearance] {
      // one write per selection, never the member toggling off, and never
      // SetAppearance's own write
      if (applyingAppearance_ || !button->get_active()) return;
      host_.SetAppearance(appearance);
    });
  }
  if (auto* inner = dynamic_cast<Gtk::Box*>(row->get_first_child())) inner->append(*segmented);
  host.append(*row);
  auto note = MakeProseRow(
      T_("appearance_auto_note", "Auto follows your device's light or dark setting."), kStatePadY);
  host.append(*note.root);
  SetAppearance(host_.CurrentAppearance());
}

void SettingsPage::SetAppearance(theme::Appearance appearance) {
  if (!appearanceDark_) return;
  applyingAppearance_ = true;
  switch (appearance) {
    case theme::Appearance::Dark:
      appearanceDark_->set_active(true);
      break;
    case theme::Appearance::Light:
      appearanceLight_->set_active(true);
      break;
    case theme::Appearance::Auto:
      appearanceAuto_->set_active(true);
      break;
  }
  applyingAppearance_ = false;
}

void SettingsPage::SetUpdateChecker(UpdateChecker* checker) {
  updates_ = checker;
  if (checkNow_) checkNow_->set_sensitive(updates_ != nullptr);
}

// The entry as the filesystem has it, written under the echo guard.
void SettingsPage::ApplyLaunchAtStartup() {
  if (!launchAtStartup_) return;
  const startup::Files files = startup::PosixFiles();
  const startup::Locations locations = StartupLocations();
  launchAtStartupRow_->set_visible(startup::Available(files, locations));
  startupLineRow_->set_visible(runsHere_ && launchAtStartupRow_->get_visible());
  applyingLaunchAtStartup_ = true;
  launchAtStartup_->set_active(startup::Enabled(files, locations));
  applyingLaunchAtStartup_ = false;
}

// The user's switch: the entry is linked or removed, and the toggle then shows
// what the filesystem says, also when that failed.
void SettingsPage::OnLaunchAtStartupToggled() {
  if (applyingLaunchAtStartup_) return;
  const bool enabled = launchAtStartup_->get_active();
  if (!startup::Set(startup::PosixFiles(), StartupLocations(), enabled)) {
    g_warning("settings: launch on system startup could not be turned %s",
              enabled ? "on" : "off");
  }
  ApplyLaunchAtStartup();
}

bool SettingsPage::LaunchAtStartupAvailable() {
  return startup::Available(startup::PosixFiles(), StartupLocations());
}

bool SettingsPage::AutoConnectOn() {
  return startup::Enabled(startup::PosixFiles(), StartupLocations()) &&
         prefs::Get<bool>(prefs::kConnectOnLaunchKey, false);
}

void SettingsPage::TurnOnAutoConnect() {
  // as the launch at startup switch links the entry, and the row then shows
  // what the filesystem says
  if (!startup::Set(startup::PosixFiles(), StartupLocations(), true)) {
    g_warning("settings: launch on system startup could not be turned on from the offer");
  }
  ApplyLaunchAtStartup();
  // as the connect on launch switch saves it, for the next launch only:
  // nothing connects now
  prefs::Set(prefs::kConnectOnLaunchKey, true);
  ApplyConnectOnLaunch();
}

// The switch as the prefs have it, written under the echo guard.
void SettingsPage::ApplyConnectOnLaunch() {
  if (!connectOnLaunch_) return;
  applyingConnectOnLaunch_ = true;
  connectOnLaunch_->set_active(prefs::Get<bool>(prefs::kConnectOnLaunchKey, false));
  applyingConnectOnLaunch_ = false;
}

// The switch as the sdk has it, written under the echo guard; at its default
// (on) and insensitive when the sdk made no rules for the space.
void SettingsPage::ApplyReminders() {
  if (!reminders_) return;
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  applyingReminders_ = true;
  reminders_->set_active(reengage ? reengage->getRemindersEnabled() : true);
  applyingReminders_ = false;
  reminders_->set_sensitive(reengage != nullptr);
}

// The user's switch: the sdk keeps it, and the window plans the reminders
// again from it.
void SettingsPage::OnRemindersToggled() {
  if (applyingReminders_) return;
  const bool on = reminders_->get_active();
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  reengage->setRemindersEnabled(on);
  if (on_reminders_changed) on_reminders_changed(on);
}

void SettingsPage::ApplyUpdate(const UpdateChecker::Snapshot& snap) {
  if (!updateRow_) return;
  updateSnapshot_ = snap;
  // The check's outcome first: it is true whether or not anything is offered.
  ApplyUpdateState(snap);
  using Phase = UpdateChecker::Phase;
  if (snap.phase == Phase::None) {
    updateRow_->set_visible(false);
    updateCommandRow_->set_visible(false);
    return;
  }

  const bool appimage = snap.kind == update::InstallKind::AppImage;
  Glib::ustring title = Format(T_("upd_available_title_version", "Update available: v{}"),
                               snap.version);
  Glib::ustring note;
  Glib::ustring command;
  Glib::ustring action;
  bool enabled = true;
  switch (snap.phase) {
    case Phase::None:
      break;
    case Phase::Available:
      if (appimage) {
        note = T_("upd_available_appimage_message",
                  "One click downloads the release, verifies it against the release's "
                  "checksum and replaces this AppImage. The VPN service updates separately.");
        action = T_("upd_install", "Install");
      } else {
        note = Format(T_("upd_available_package_message",
                         "Download {} from the release page, then run the command below."),
                      snap.assetName);
        command = snap.command;
        action = T_("upd_release_page", "Release page");
      }
      break;
    case Phase::Downloading:
      note = T_("upd_stage_downloading", "Downloading the update…");
      action = T_("upd_install", "Install");
      enabled = false;
      break;
    case Phase::Verifying:
      note = T_("upd_stage_verifying", "Verifying the download…");
      action = T_("upd_install", "Install");
      enabled = false;
      break;
    case Phase::Installing:
      note = T_("upd_stage_replacing", "Replacing the AppImage…");
      action = T_("upd_install", "Install");
      enabled = false;
      break;
    case Phase::Ready:
      title = Format(T_("upd_ready_title", "Ready to relaunch: v{}"), snap.version);
      note = T_("upd_ready_message",
                "The new AppImage is in place and verified. Relaunch to start using it; "
                "the previous file is kept beside it until then.");
      action = T_("upd_relaunch", "Relaunch");
      break;
    case Phase::Downloaded:
      note = T_("upd_downloaded_message",
                "This AppImage's folder is not writable, so the verified download was saved "
                "below. Replace the AppImage with it by hand.");
      command = snap.installedPath;
      action = T_("upd_show_file", "Show file");
      break;
    case Phase::Failed:
      switch (snap.failure) {
        case UpdateChecker::Failure::Checksum:
          note = T_("upd_failed_checksum",
                    "The download didn't match the release's checksums, so it was "
                    "discarded. Click to try again.");
          break;
        case UpdateChecker::Failure::Install:
          note = T_("upd_failed_install",
                    "The AppImage couldn't be replaced. Check the folder's permissions "
                    "and click to try again.");
          break;
        case UpdateChecker::Failure::Download:
        case UpdateChecker::Failure::None:
          note = T_("upd_failed_download",
                    "The download didn't finish. Check the connection and click to try "
                    "again.");
          break;
      }
      action = T_("try_again", "Try again");
      break;
  }
  updateTitle_->set_text(title);
  kit::SetTextOrCollapse(*updateNote_, note);
  updateButton_->set_label(action);
  updateButton_->set_sensitive(enabled);
  kit::SetAccessibleLabel(*updateButton_, action + ". " + title);
  kit::SetTextOrCollapse(*updateCommand_, command);
  updateCommandRow_->set_visible(!command.empty());
  updateRow_->set_visible(true);
}

void SettingsPage::ApplyUpdateState(const UpdateChecker::Snapshot& snap) {
  update::UpdateStateInputs in;
  in.outcome = snap.lastCheck;
  in.newestKnown = !snap.newestVersion.empty();
  in.newestOutranksOwn = snap.newestCode > update::ParseReleaseCode(UR_APP_VERSION);
  in.stale = snap.checkStale;
  // Whether GitHub's hold lasts is read off the boot clock, as the checker
  // reads it, so neither a system clock set back nor a suspend can stretch it;
  // holdUntilUnix is only the time the line names.
  const BootClock::duration holdLeft = snap.holdUntil - BootClock::now();
  in.held = holdLeft > BootClock::duration::zero();
  const update::UpdateStateLine line = update::UpdateStateLineFor(in);
  // The hold ends without a snapshot to say so: read the line again then, so
  // Check now does not wait for the next check. The timeout stops while the
  // machine sleeps and the hold does not, so it is also read again every
  // minute.
  holdEnd_.disconnect();
  if (in.held) {
    const std::chrono::seconds wait =
        std::min(std::chrono::ceil<std::chrono::seconds>(holdLeft), std::chrono::seconds(60));
    holdEnd_ = Glib::signal_timeout().connect_seconds(
        [this] {
          ApplyUpdateState(updateSnapshot_);
          return false;
        },
        static_cast<unsigned int>(wait.count()));
  }
  // The store's sentence with its {} filled in: a version is data (release
  // grammar), a date or time is this machine's locale's.
  const auto fill = [&snap](const char* pattern, update::StateArgument argument) {
    switch (argument) {
      case update::StateArgument::None:
        return std::string(pattern);
      case update::StateArgument::NewestVersion:
        return Format(pattern, snap.newestVersion);
      case update::StateArgument::LastSuccessDate:
        return Format(pattern, UpdateChecker::LocalDate(snap.lastSuccessUnix));
      case update::StateArgument::HoldEndTime:
        return Format(pattern, UpdateChecker::LocalDateTime(snap.holdUntilUnix));
    }
    return std::string(pattern);
  };
  const std::string text =
      line.textKey[0] != '\0' ? fill(T_(line.textKey, line.textEnglish), line.argument) : "";
  const std::string detail =
      line.detailKey[0] != '\0'
          ? fill(T_(line.detailKey, line.detailEnglish), line.detailArgument)
          : "";
  kit::SetTextOrCollapse(*updateState_, detail.empty() ? text : text + "\n" + detail);
  if (!text.empty() && line.tone != update::StateTone::Muted) {
    // the first sentence in its tone, the second in the line's own
    const Rgba& tone = line.tone == update::StateTone::Danger ? kUrDanger : kUrAmber;
    Glib::ustring markup = "<span foreground='" + HexForMarkup(tone) + "'>" +
                           Glib::Markup::escape_text(text) + "</span>";
    if (!detail.empty()) markup += "\n" + Glib::Markup::escape_text(detail);
    updateState_->set_markup(markup);
  }
  updateStateRow_->set_visible(!text.empty());
  checkNow_->set_sensitive(updates_ != nullptr && line.canCheck);
}

void SettingsPage::OnUpdateButton() {
  using Phase = UpdateChecker::Phase;
  const UpdateChecker::Snapshot& snap = updateSnapshot_;
  switch (snap.phase) {
    case Phase::Available:
    case Phase::Failed:
      if (snap.kind == update::InstallKind::AppImage && updates_) {
        updates_->BeginInstall();
      } else {
        OpenLink(snap.releasePage.empty() ? update::ReleasePageUrl({}) : snap.releasePage);
      }
      break;
    case Phase::Ready:
      if (updates_) updates_->Relaunch();  // returns only on failure
      break;
    case Phase::Downloaded: {
      // The folder, not the file: launching the file would RUN the AppImage.
      // Escaped as a URI, so a space in the path opens the folder.
      char* dir = g_path_get_dirname(snap.installedPath.c_str());
      char* uri = g_filename_to_uri(dir, nullptr, nullptr);
      // without systemd-run the portal alone can, and it takes the file
      if (uri != nullptr && !ext_launch::OpenUri(uri) &&
          !ext_launch::OpenFolderOf(snap.installedPath)) {
        Snack(T_("something_went_wrong", "Something went wrong."), true);
      }
      g_free(uri);
      g_free(dir);
      break;
    }
    case Phase::None:
    case Phase::Downloading:
    case Phase::Verifying:
    case Phase::Installing:
      break;
  }
}

void SettingsPage::OpenLink(const std::string& url) {
  // outside the app's own scope (ExternalLaunch.hpp), which logs why not
  if (!ext_launch::OpenUri(url)) {
    Snack(T_("something_went_wrong", "Something went wrong."), true);
  }
}

void SettingsPage::SetHostedProxiesEntry(pro_features::Entry entry) {
  hostedProxiesEntry_ = entry;
  const pro_features::Text note = pro_features::EntryNote(entry);
  const Glib::ustring text = T_(note.key, note.english);
  cloudProxiesRow_.note->set_text(text);
  // the row's name is its title and its note (kit::MakePaneTwoLineRowButton)
  kit::SetAccessibleLabel(*cloudProxiesRow_.root, cloudProxiesRow_.title->get_text() + ". " + text);
}

// ---- Pane A: Connections (§3.2) --------------------------------------------

void SettingsPage::BuildConnectionsSection(Gtk::Box& host) {
  host.append(*kit::MakePaneGroupHeader(T_("site_app_connections", "Connections")).root);

  // Launch behaviour, before the numbered rows: what happens when the app opens
  // precedes what happens when a connection drops.
  //
  // A LOCAL preference, exactly like the updates auto-check row — no session
  // gate, no FieldState. Its other writer is the auto-connect offer's Turn on
  // (TurnOnAutoConnect), which shows the saved value here again under the
  // echo guard. Read once by MainWindow's constructor; see
  // prefs::kConnectOnLaunchKey.
  connectOnLaunch_ = AddToggleRow(
      host, T_("conn_connect_on_launch", "Connect automatically when the app starts"),
      T_("conn_connect_on_launch_note",
         "Off by default. When on, URnetwork connects to your selected provider as "
         "soon as you open the app. This changes the next launch - it does not "
         "connect now."));
  ApplyConnectOnLaunch();
  connectOnLaunch_->property_active().signal_changed().connect([this] {
    if (applyingConnectOnLaunch_) return;
    // Persisted immediately (whole-file read-modify-write, so it cannot clobber
    // the keys beside it). DELIBERATELY nothing else: turning this ON must not
    // start a tunnel — it records a launch preference, and connecting now would
    // be a second, unasked-for action. It is also unrelated to the tray
    // autostart and the .desktop autostart template, which decide whether the
    // app RUNS, not what it does once it has.
    prefs::Set(prefs::kConnectOnLaunchKey, connectOnLaunch_->get_active());
  });

  // The slow-internet notification (SlowInternet.hpp), on by default: a LOCAL
  // preference like the row above, with this toggle its only writer. Off
  // withdraws a notification showing now and posts none; the Connect page's
  // pill and the tray's icon stay, being no notification.
  {
    const slow_internet::Copy copy = slow_internet::NotifyToggleCopy();
    slowInternetNotify_ = AddToggleRow(host, T_(copy.key, copy.english), {});
  }
  slowInternetNotify_->set_active(prefs::Get<bool>(slow_internet::kNotifyPrefKey, true));
  slowInternetNotify_->property_active().signal_changed().connect([this] {
    const bool on = slowInternetNotify_->get_active();
    prefs::Set(slow_internet::kNotifyPrefKey, on);
    if (on_slow_internet_notify) on_slow_internet_notify(on);
  });

  // Connection reminders (ReengageHost), on by default: a notification after
  // 14 and 30 days without a connection, posted while the app runs. No
  // session gate: the sdk keeps the switch with the network space's settings,
  // signed in or not.
  reminders_ = AddToggleRow(
      host, T_("reengage_reminders_setting_title", "Connection reminders"),
      T_("reengage_reminders_setting_description",
         "A notification after 14 and 30 days without a connection, then nothing until you "
         "connect again."));
  ApplyReminders();
  reminders_->property_active().signal_changed().connect([this] { OnRemindersToggled(); });

  // Row 1 — the kill switch. The shipped store key site_app_kill_switch_note
  // is DELIBERATELY not used: it is wrong twice (this is not browser-only, and
  // "when disconnected" describes a bug as a feature — the switch guards only
  // UNEXPECTED loss).
  killSwitch_ = AddToggleRow(
      host, T_("kill_switch", "Kill switch"),
      T_("adv_kill_switch_note",
         "If the tunnel drops unexpectedly, block this device's traffic instead of "
         "letting it out unprotected."));
  killSwitch_->property_active().signal_changed().connect(
      [this] { OnKillSwitchToggled(); });

  // Row 1b — WHAT IS ACTUALLY IN FORCE, as opposed to what the switch asks
  // for. The two are different facts: the daemon can refuse to install the
  // nftables floor, can be absent altogether, or can deliberately hold off
  // while nothing is connected. Collapsing them into the switch position is
  // exactly the defect this pane used to ship — a toggle reading "on" over a
  // machine with no ruleset installed anywhere.
  auto killState = MakeProseRow({}, kStatePadY);
  killSwitchState_ = killState.line;
  killSwitchStateRow_ = killState.root;
  killSwitchStateRow_->set_visible(false);  // nothing to say while it is off
  host.append(*killState.root);

  // Rows 2-3 — the two honesty disclosures. They are prose, not notes: a
  // trimmed 11px line could not carry either sentence.
  host.append(*MakeProseRow(
                   T_("adv_kill_switch_deliberate",
                      "Pressing Disconnect always restores your internet straight away. "
                      "The kill switch only applies to drops you did not ask for - a "
                      "tunnel that stops carrying traffic, a network change, or the "
                      "URnetwork service stopping."),
                   kProsePadY)
                   .root);
  host.append(*MakeProseRow(
                   T_("adv_kill_switch_dns_window",
                      "While it is on and nothing is connecting, traffic is held, name lookups "
                      "included. Only apps and sites you chose to bypass can still connect. "
                      "During a connection attempt, name lookups from any app on this device can "
                      "leave in the clear so URnetwork can reach its servers; everything else "
                      "stays held."),
                   kProsePadY)
                   .root);
  // Rows 3b-3c — the kill switch exceptions, the two texts Windows shows
  // behind "Show kill switch exception". The tunnel captures ::/0 minus the
  // local scopes (CaptureV6Prefixes), so SMTP on TCP port 25 is the one
  // public-route exception, even with the switch on.
  host.append(*MakeProseRow(
                   T_("kill_switch_exception_smtp_detail",
                      "While the VPN is connected, IPv6 is routed through URnetwork like IPv4. "
                      "Outbound SMTP on TCP port 25 bypasses the VPN, even when the kill switch "
                      "is on, which may expose your local public IP to those mail servers. SMTP "
                      "on ports 465 and 587 stays in the VPN and must establish TLS."),
                   kProsePadY)
                   .root);
  // Some of what the safety rules keep off the providers leaves from this
  // device's own address while the switch is off, and all of it is blocked
  // while it is on.
  host.append(*MakeProseRow(
                   T_("kill_switch_exception_unrecognized_encrypted",
                      "When the kill switch is off, some traffic that URnetwork safety rules keep "
                      "off the network, such as SSH, FTP and unrecognized encrypted protocols, "
                      "bypasses the VPN and uses your local public IP. Other traffic these rules "
                      "refuse is blocked while you're connected. With the kill switch on, all of "
                      "it is blocked."),
                   kProsePadY)
                   .root);

  // Row 4 — blocked locations (the Network destination is a second door).
  auto blockedRow =
      kit::MakePaneTwoLineRowButton(T_("blocked_locations_2", "Blocked locations"), {},
                                    kRowTall);
  blockedRow.root->signal_clicked().connect([this] { ShowBlockedLocationsSheet(); });
  host.append(*blockedRow.root);

  // Row 4a — excluded exit locations: the places a connection's picks avoid.
  auto excludedRow = kit::MakePaneTwoLineRowButton(
      T_("excluded_exit_locations", "Excluded exit locations"), {}, kRowTall);
  excludedRow.root->signal_clicked().connect([this] { ShowExcludedExitLocationsSheet(); });
  host.append(*excludedRow.root);

  // Row 4b — VLESS: a server of the user's own for the client strategy to dial
  // through when direct connections are blocked. A local edit of the network
  // space, readable and writable with no session (the login screen's network
  // sheet edits the same space before sign-in).
  auto vlessRow = kit::MakePaneTwoLineRowButton(T_("vless", "VLESS"), {}, kRowTall);
  vlessRow.root->signal_clicked().connect([this] { ShowVlessSheet(); });
  host.append(*vlessRow.root);

  // Row 5 — app split rules: the sdk's app rules screen (AppSplitSheet.hpp),
  // whose rules take effect through launchers that start an app in or out of
  // the tunnel (AppLaunchers.hpp). Hidden where the daemon cannot honor any:
  // not the cgroup v2 unified hierarchy alone (its own check), or no
  // urnetwork-exclude installed. Its note says what the rules do, or that
  // urnetworkd reports they cannot take effect here (SetAppSplit).
  if (launchers::HostCanExcludeApps()) {
    auto* manage = AddButtonRow(host, T_("app_split_rules", "App split rules"),
                                T_("app_split_active_none", "No app split — all apps use the VPN"),
                                T_("manage_apps", "Manage apps"), &appSplitNote_);
    manage->signal_clicked().connect([this] { ShowAppSplitRulesSheet(); });
    DrawAppSplitNote();
  }

  // Row 5b — cloud proxies, for a TV, a console or a router (owner
  // 2026-12-15). The app has no protocol switch, so WireGuard, OpenVPN, SOCKS
  // and HTTPS proxies are created on ur.io, and this row opens that page in
  // the browser (CloudProxyLink.hpp). For an account that needs Pro for one, the
  // row opens the window's Get Pro instead (SetHostedProxiesEntry).
  const pro_features::Text proxiesNote = pro_features::EntryNote(hostedProxiesEntry_);
  cloudProxiesRow_ = kit::MakePaneTwoLineRowButton(
      T_("use_on_tv_console_router", "Use on a TV, console or router"),
      T_(proxiesNote.key, proxiesNote.english), kRowTall);
  cloudProxiesRow_.root->signal_clicked().connect([this] {
    if (hostedProxiesEntry_ == pro_features::Entry::Upgrade) {
      if (on_hosted_proxies_upgrade) on_hosted_proxies_upgrade();
      return;
    }
    OpenLink(cloudproxy::kProxiesUrl);
  });
  host.append(*cloudProxiesRow_.root);

  // Row 5c — the hotspot proxy, as the android app's Settings > Hotspot proxy:
  // this computer's connection shared with the devices on its hotspot or
  // shared connection, through the tunnel only (HotspotProxySheet.hpp). The
  // sheet says itself when no device is bound to reach the proxy through.
  auto hotspotRow = kit::MakePaneTwoLineRowButton(
      T_("hotspot_proxy", "Hotspot proxy"),
      T_("hotspot_proxy_row_note", "Share URnetwork with the devices on your hotspot."), kRowTall);
  hotspotRow.root->signal_clicked().connect([this] { ShowHotspotProxySheet(); });
  host.append(*hotspotRow.root);

  // Row 6 — the VPN service row, wrapped in its own host so VISIBILITY moves
  // the WHOLE row: ButtonRow hands back only the button, and hiding the button
  // alone leaves a caption pointing at nothing.
  serviceRowHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  serviceUninstall_ =
      AddButtonRow(*serviceRowHost_, T_("svc_service_label", "VPN service"),
                   // reworded for the systemd unit (the windows string says
                   // "the Windows service")
                   T_("svc_uninstall_note",
                      "Remove the systemd service URnetwork uses to carry traffic."),
                   T_("svc_uninstall_action", "Uninstall"));
  serviceUninstall_->signal_clicked().connect([this] { ConfirmUninstallService(); });
  // TODO(sdk-wiring): ServiceSetup::Classify / AwaitState — the systemd twin of
  // the windows service classifier {Running, Stopped, VersionMismatch,
  // NotInstalled, ConsoleMode, Unknown} + busy. It is the ONE writer of this
  // row's visibility (visible iff the unit is registered in any form; HIDDEN,
  // not disabled, otherwise — an affordance for removing what is not there is
  // noise) and of the button's sensitivity while an elevated verb runs. With
  // no classifier the row renders unconditionally rather than guessing.
  host.append(*serviceRowHost_);
}

// ---- Pane B: Device (§4.1) --------------------------------------------------

void SettingsPage::BuildDeviceSection(Gtk::Box& host) {
  // NO group header — the pane title already says "Device".
  deviceNameRow_ =
      kit::MakePaneTwoLineRowButton(T_("device_name_label", "Name"), {}, kRowTall);
  deviceNameRow_.root->signal_clicked().connect([this] { ShowDeviceNameSheet(); });
  host.append(*deviceNameRow_.root);

  // Server-assigned, read-only: a spec is reported, never chosen.
  deviceSpecValue_ = AddValueRow(host, T_("device_spec_label", "Spec"));

  // The network's devices and hosted proxies, each a slot of the concurrent
  // client limit: the window's device list (ManageDevicesSheet), where a
  // removal frees one. It says itself when there is no sign-in to list with.
  auto manageDevicesRow = kit::MakePaneTwoLineRowButton(
      T_(manage_devices::kTitleText.key, manage_devices::kTitleText.english), {}, kRowTall);
  manageDevicesRow.root->signal_clicked().connect([this] {
    if (on_open_manage_devices) on_open_manage_devices();
  });
  host.append(*manageDevicesRow.root);

  // Both start at NoSession — the state the app OPENS in.
  ApplyFieldState(*deviceNameRow_.value, SettingsFieldState::NoSession);
  ApplyFieldState(*deviceSpecValue_, SettingsFieldState::NoSession);
}

// ---- Pane B: Post Quantum Identity (§4.2) -----------------------------------

void SettingsPage::BuildIdentitySection(Gtk::Box& host) {
  host.append(
      *kit::MakePaneGroupHeader(T_("post_quantum_identity", "Identity key")).root);

  auto row = kit::MakePaneTwoLineRowButton(T_("provider_identities", "Provider Identities"),
                                           {}, kRowTall);
  row.root->signal_clicked().connect([this] { ShowIdentitySheet(); });
  host.append(*row.root);

  host.append(
      *MakeProseRow(
           T_("post_quantum_identity_explanation",
              "Your provider identity key is stored locally on this device. If any peer's key "
              "appears different than their locally stored key, it means the network "
              "operator cannot be trusted."),
           kProsePadY)
           .root);
}

// ---- Pane B: Advanced (§4.3) ------------------------------------------------

void SettingsPage::BuildAdvancedSection(Gtk::Box& host) {
  host.append(*kit::MakePaneGroupHeader(T_("advanced", "Advanced")).root);

  // FIRST in the group: the D5 drop point.
  advancedMode_ = AddAdvancedModeToggle(host);

  auto* save = AddButtonRow(host, T_("save_logs", "Save logs"),
                            T_("export_logs", "Export Logs"), T_("save", "Save"));
  save->signal_clicked().connect([this] { SaveLogsToFile(); });

  // There is deliberately NO "share/upload logs" row here: log upload happens
  // ONLY inside the feedback flow (Support destination), keyed by the SERVER's
  // feedback id — a client-minted id correlates with nothing.
}

// The Advanced mode toggle, seeded from the standing value and wired to the
// one writer. Built twice: in pane B, and in pane A's fold copy.
Gtk::Switch* SettingsPage::AddAdvancedModeToggle(Gtk::Box& host) {
  Gtk::Switch* toggle = AddToggleRow(
      host, T_("adv_advanced_mode", "Advanced mode"),
      T_("adv_advanced_mode_note",
         "Show raw values, identifiers and the connection inspector across the app."));
  toggle->set_active(host_.CurrentAdvancedMode());
  toggle->property_active().signal_changed().connect(
      [this, toggle] { OnAdvancedModeToggled(*toggle); });
  return toggle;
}

// Pane A's door to Advanced mode while Device is folded: with Advanced off
// at a narrow window there was no way to turn it on. Save logs stays in pane
// B, as on Windows: a fold hides a convenience there, not a capability.
void SettingsPage::BuildAdvancedFoldSection(Gtk::Box& host) {
  host.append(*kit::MakePaneGroupHeader(T_("advanced", "Advanced")).root);
  advancedModeFold_ = AddAdvancedModeToggle(host);
}

// ---- Pane C: Version (§5.1) -------------------------------------------------

void SettingsPage::BuildVersionSection(Gtk::Box& host) {
  // No header: the pane title already says "About", and pane A's fold copy
  // opens with its own About group. Built for both, so it keeps no state.
  std::string sdkVersion;
  try {
    sdkVersion = urnet::version();
  } catch (const std::exception& e) {
    g_warning("settings: urnet::version threw: %s", e.what());
  }
  if (sdkVersion.empty()) {
    // TODO(sdk-wiring): SdkHost::appVersion — the constant this app reports to
    // the SDK/server, which windows falls back to when urnet::version() is
    // empty (it IS empty in the current SDK build). No such accessor exists on
    // this host, so the build stamp stands in rather than a blank or a dash.
    sdkVersion = UR_APP_VERSION;
  }
  // what a report of a problem has to name, so it can be copied
  AddCopyValueRow(host, T_("version_info", "Version and build info"), sdkVersion)
      ->signal_clicked()
      .connect([this, sdkVersion] {
        get_clipboard()->set_text(sdkVersion);
        Snack(T_("copied", "Copied!"), false);
      });

  // The value is a compile-time constant — no round trip, and "0.0.0"
  // outside a release build is the correct answer, not a bug. With the bundled
  // release note readable the row opens it (ReleaseNotesSheet.hpp); without
  // one it stays the plain value row, so a missing or broken file never offers
  // a sheet with nothing in it.
  if (!BundledReleaseNotes()) {
    auto* appValue = AddValueRow(host, T_("app_version", "App version"));
    ApplyFieldState(*appValue, SettingsFieldState::Loaded, UR_APP_VERSION);
    return;
  }
  auto appRow = kit::MakePaneTwoLineRowButton(T_("app_version", "App version"), {}, kRowTall);
  ApplyFieldState(*appRow.value, SettingsFieldState::Loaded, UR_APP_VERSION);
  // The version is the row's fact and the release notes what it opens: the
  // store's accessibility hint for this row, which is the pointer's tooltip
  // too (the click-to-copy texts' idiom, Ui.cpp MakeCopyTextButton).
  const Glib::ustring hint = T_("release_notes", "Release notes");
  kit::SetAccessibleLabel(*appRow.root,
                          Glib::ustring(T_("app_version", "App version")) + ", " + UR_APP_VERSION);
  gtk_accessible_update_property(GTK_ACCESSIBLE(appRow.root->gobj()),
                                 GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, hint.c_str(), -1);
  appRow.root->set_tooltip_text(hint);
  appRow.root->signal_clicked().connect([this] { ShowReleaseNotesSheet(); });
  host.append(*appRow.root);
}

// ---- Pane C: Licenses -------------------------------------------------------

void SettingsPage::AddLicensesRow(Gtk::Box& host) {
  // A local read of the SDK's embedded list: no session gate, no FieldState.
  auto row = kit::MakePaneTwoLineRowButton(T_("licenses", "Licenses"), {}, kRowTall);
  row.root->signal_clicked().connect([this] { ShowLicensesSheet(); });
  host.append(*row.root);
}

void SettingsPage::ShowStartupLine(bool runsHere) {
  runsHere_ = runsHere;
  if (startupLineRow_) startupLineRow_->set_visible(runsHere && launchAtStartupRow_->get_visible());
}

void SettingsPage::ShowSurveyRow(bool shown) {
  for (Gtk::Widget* row : surveyRows_) row->set_visible(shown);
}

void SettingsPage::ShowSidecarRows(std::vector<sidecar::SettingsGroup> groups) {
  if (sidecarGroups_ == groups) return;
  sidecarGroups_ = std::move(groups);
  while (auto* child = sidecarRows_->get_first_child()) sidecarRows_->remove(*child);
  for (const sidecar::SettingsGroup& group : sidecarGroups_) {
    sidecarRows_->append(*kit::MakePaneGroupHeader(group.title).root);
    for (const sidecar::SettingsRow& row : group.rows) {
      auto button = kit::MakePaneTwoLineRowButton(row.title, {}, kRowTall);
      button.root->signal_clicked().connect([this, route = row.route] {
        if (on_open_sidecar_row) on_open_sidecar_row(route);
      });
      sidecarRows_->append(*button.root);
    }
  }
}

// ---- Pane C: Stay in touch (§5.2) -------------------------------------------

void SettingsPage::BuildStayInTouchSection(Gtk::Box& host) {
  // Built for pane C and for pane A's About copy.
  host.append(*kit::MakePaneGroupHeader(T_("stay_in_touch", "Stay in touch")).root);

  auto survey =
      kit::MakePaneTwoLineRowButton(T_("settings_rate_urnetwork", "Rate URnetwork"), {}, kRowTall);
  survey.root->signal_clicked().connect([this] {
    if (on_open_survey) on_open_survey();
  });
  survey.root->set_visible(false);
  surveyRows_.push_back(survey.root);
  host.append(*survey.root);

  // The store's own markdown sentence, rendered with the link INLINE and
  // clickable (never a label beside a button): the sentence IS the affordance.
  // `canonical` is what the row must still open if a translation loses the
  // [text](url) span — a community line that stops being clickable is a dead
  // row, so the whole sentence becomes the link instead.
  auto link = [&host](const std::string& markdown, const char* canonical) {
    auto row = MakeProseRow({}, kProsePadY);
    row.line->remove_css_class("ur-caption");
    row.line->add_css_class("ur-row-title");  // 13px, the row voice
    const std::string pango = MarkdownLinksToPango(markdown);
    if (pango.find("<a ") != std::string::npos) {
      row.line->set_markup(pango);
    } else {
      row.line->set_markup(Glib::ustring("<a href=\"") + canonical + "\">" +
                           Glib::Markup::escape_text(markdown) + "</a>");
    }
    host.append(*row.root);
  };
  // The Discord invite is unreachable in some regions, so the support address
  // is offered beside it (support::kStayInTouchLinks).
  for (const auto row : support::kStayInTouchLinks) {
    switch (row) {
      case support::StayInTouchLink::Discord:
        link(T_("join_the_community_on_discord_https_discord_com",
                "Join the community on [Discord](https://discord.com/invite/RUNZXMwPRK)"),
             kDiscordUrl);
        break;
      case support::StayInTouchLink::SupportEmail:
        link(support::SupportEmailMarkdown(T_("email_support_at", "Email support at")),
             support::kSupportEmailUrl);
        break;
      case support::StayInTouchLink::DepinHub:
        link(T_("verified_project_on_depin_hub_https_depinhub_io",
                "Verified project on [DePIN Hub](https://depinhub.io/projects/urnetwork)"),
             kDepinHubUrl);
        break;
    }
  }

  // The protocol link rides a fixed 40px row (the single-line pane species).
  auto* protocolRow = kit::MakePaneRow(kRowSingle);
  auto* protocol = Gtk::make_managed<Gtk::Label>();
  protocol->add_css_class("ur-row-title");
  protocol->set_xalign(0);
  protocol->set_halign(Gtk::Align::START);
  protocol->set_valign(Gtk::Align::CENTER);
  protocol->set_markup(
      Glib::ustring("<a href=\"") + kProtocolUrl + "\">" +
      Glib::Markup::escape_text(T_("uses_ur_protocol", "Uses the UR Protocol")) + "</a>");
  if (auto* inner = dynamic_cast<Gtk::Box*>(protocolRow->get_first_child())) {
    inner->append(*protocol);
  }
  host.append(*protocolRow);
}

// ---- handlers ---------------------------------------------------------------

void SettingsPage::OnProductUpdatesToggled() {
  // echo guard + not-yet-loaded guard: a load writes this switch, and a switch
  // nobody has read the value for must not push one.
  if (applyingPreference_ || !preferencesLoaded_) return;
  // a network with no email login: the tick goes with an address and its
  // consent. Below, the plain tick of a network that signs in with an email.
  if (productUpdatesView_.ShowsEmail) {
    OnProductUpdatesEmailToggled();
    return;
  }

  const bool allow = productUpdates_->get_active();
  productUpdates_->set_sensitive(false);  // in-flight: no second write

  urnet::AccountPreferencesSetArgs args{};
  args.product_updates = allow;

  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  host_.api().accountPreferencesUpdate(
      std::optional<urnet::AccountPreferencesSetArgs>(args),
      [this, epoch, seen, allow](std::optional<urnet::AccountPreferencesSetResult> result,
                                 std::optional<std::string> err) {
        // the kind of the very error this callback was handed
        const std::string callKind = ApiFailureOf(err).kind;
        PostToMain([this, epoch, seen, allow, callKind, result = std::move(result),
                    err = std::move(err)] {
          if (*epoch != seen) return;
          // AccountPreferencesSetResult carries no error field: success is a
          // result AND no transport error. Never report success blindly.
          if (result.has_value() && !err.has_value()) {
            productUpdates_->set_sensitive(true);
            return;
          }
          g_warning("settings: accountPreferencesUpdate failed (%s)", callKind.c_str());
          const product_updates::AfterSetFailure after =
              product_updates::AfterSetFailureFor(callKind);
          if (after.rereadRow) {
            // the change may have taken effect: the switch shows what the
            // server holds, and says so only when that is not the change
            RereadProductUpdates([this, allow](std::optional<urnet::ProductUpdatesView> view) {
              productUpdates_->set_sensitive(true);
              const bool held = view ? view->Checked : !allow;
              applyingPreference_ = true;
              productUpdates_->set_active(held);
              applyingPreference_ = false;
              const std::string code = view ? product_updates::AfterReread(allow, held)
                                            : std::string(product_updates::kErrorOutcomeUnknown);
              if (!code.empty()) Snack(ProductUpdatesErrorText(code), true);
            });
            return;
          }
          productUpdates_->set_sensitive(true);  // on EVERY path
          // Snap the switch back to what the server still holds.
          applyingPreference_ = true;
          productUpdates_->set_active(!allow);
          applyingPreference_ = false;
          Snack(after.errorCode == product_updates::kErrorFailed
                    ? Glib::ustring(T_("couldnt_update_preferences",
                                       "Couldn't update your preferences. Please try again."))
                    : ProductUpdatesErrorText(after.errorCode),
                true);
        });
      });
}

void SettingsPage::OnProductUpdatesEmailToggled() {
  if (productUpdatesUpdating_) return;
  if (!productUpdates_->get_active()) {
    SendProductUpdates(false, {});
    return;
  }
  const std::string email = productUpdatesEmail_->get_text().raw();
  std::string problem;
  try {
    problem = urnet::productUpdatesEmailProblem(email);
  } catch (const std::exception& e) {
    g_warning("settings: the product-updates address could not be checked: %s", e.what());
    problem = urnet::ProductUpdatesEmailErrorFailed;
  }
  if (!problem.empty()) {
    // the tick stays off until the field holds an address
    applyingPreference_ = true;
    productUpdates_->set_active(false);
    applyingPreference_ = false;
    ShowProductUpdatesError(problem);
    productUpdatesEmail_->grab_focus();
    return;
  }
  SendProductUpdates(true, email);
}

void SettingsPage::SendProductUpdates(bool checked, const std::string& email) {
  if (productUpdatesUpdating_) return;
  // The consent's context besides its words: this platform, and the version
  // and language the app's client event queue was made with
  // (SdkHost::Initialize).
  std::optional<urnet::AccountPreferencesSetArgs> args;
  try {
    args = urnet::newProductUpdatesSetArgs(checked, email, productUpdatesSurface_,
                                           urnet::EventPlatformLinux, UR_APP_VERSION,
                                           ClientEventLocale());
  } catch (const std::exception& e) {
    g_warning("settings: the product-updates change could not be made: %s", e.what());
  }
  if (!args) {
    // nothing was sent: the tick back where it was
    ApplyProductUpdatesView(productUpdatesView_);
    ShowProductUpdatesError(urnet::ProductUpdatesEmailErrorFailed);
    return;
  }

  productUpdatesUpdating_ = true;  // in flight: no second change
  ShowProductUpdatesError({});
  ApplyProductUpdatesSensitivity();

  auto epoch = productUpdatesEpoch_;
  const uint64_t seen = *epoch;
  host_.api().accountPreferencesUpdate(
      args, [this, epoch, seen, checked](std::optional<urnet::AccountPreferencesSetResult> result,
                                         std::optional<std::string> err) {
        // the kind of the very error this callback was handed
        const std::string callKind = ApiFailureOf(err).kind;
        PostToMain([this, epoch, seen, checked, callKind, result = std::move(result),
                    err = std::move(err)] {
          if (*epoch != seen) return;  // signed out, or the page is gone
          productUpdatesUpdating_ = false;
          std::string code;
          if (err || !result) {
            g_warning("settings: accountPreferencesUpdate failed (%s)", callKind.c_str());
            const product_updates::AfterSetFailure after =
                product_updates::AfterSetFailureFor(callKind);
            if (after.rereadRow) {
              // the change may have taken effect: the row as the server holds
              // it, and the unknown outcome only when it is not the change
              const bool requested = checked;
              productUpdatesUpdating_ = true;
              RereadProductUpdates([this, epoch, seen, requested](
                                       std::optional<urnet::ProductUpdatesView> view) {
                if (*epoch != seen) return;
                productUpdatesUpdating_ = false;
                if (view) ApplyProductUpdatesView(*view);
                else ApplyProductUpdatesView(productUpdatesView_);
                ShowProductUpdatesError(
                    view ? product_updates::AfterReread(requested, view->Checked)
                         : std::string(product_updates::kErrorOutcomeUnknown));
              });
              return;
            }
            code = after.errorCode;
          } else {
            try {
              code = urnet::productUpdatesSetResultError(result);
            } catch (const std::exception& e) {
              g_warning("settings: the product-updates answer could not be read: %s", e.what());
              code = urnet::ProductUpdatesEmailErrorFailed;
            }
          }
          std::optional<urnet::ProductUpdatesView> view;
          if (result && result->preferences) view = ProductUpdatesViewOf(*result->preferences);
          if (view) {
            // the row after the change, as the server has it
            ApplyProductUpdatesView(*view);
          } else if (code.empty()) {
            // done, with no row in the answer (a server before the email
            // opt-in): the row is read back
            ApplyProductUpdatesSensitivity();
            LoadPreferences(/*quiet=*/true);
          } else {
            // refused with no row: the tick back where it was
            ApplyProductUpdatesView(productUpdatesView_);
          }
          ShowProductUpdatesError(code);
        });
      });
}

// Reads the product-updates row again after a change whose outcome is
// unknown (LIN-10): the row as the server holds it, or none when the read
// failed. Main loop.
void SettingsPage::RereadProductUpdates(
    std::function<void(std::optional<urnet::ProductUpdatesView>)> done) {
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  host_.api().accountPreferencesGet(
      [this, epoch, seen, done](std::optional<urnet::AccountPreferencesGetResult> result,
                                std::optional<std::string> err) {
        PostToMain([this, epoch, seen, done, result = std::move(result), err = std::move(err)] {
          if (*epoch != seen) return;
          std::optional<urnet::ProductUpdatesView> view;
          if (result && !err) view = ProductUpdatesViewOf(*result);
          done(view);
        });
      });
}

void SettingsPage::ApplyProductUpdatesView(const urnet::ProductUpdatesView& view) {
  productUpdatesView_ = view;
  applyingPreference_ = true;  // echo guard around the programmatic write
  productUpdates_->set_active(view.Checked);
  applyingPreference_ = false;

  productUpdatesEmailRow_->set_visible(view.ShowsEmail);
  if (view.ShowsEmail) {
    // on: the address on file; off: what the user typed since the last fill
    // stays, else the address on file
    if (view.Checked || !productUpdatesEmailEdited_) FillProductUpdatesEmail(view.Email);
    Glib::ustring status;
    if (view.PendingConfirmation) {
      status = Format(T_("product_updates_email_pending",
                         "Check {} and tap the link to confirm. Nothing is sent until you do."),
                      view.Email);
    } else if (view.Confirmed) {
      status = Format(T_("product_updates_email_confirmed", "Product updates go to {}."),
                      view.Email);
    }
    ShowAnnouncedLine(*productUpdatesStatus_, status, kUrTextMuted);
    productUpdatesResend_->set_visible(view.PendingConfirmation);
    // the consent is the tick's label with the line under the field: the
    // line's words describe the tick to assistive tech while they show
    gtk_accessible_update_property(GTK_ACCESSIBLE(productUpdates_->gobj()),
                                   GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                   productUpdatesConsent_->get_text().c_str(), -1);
  } else {
    gtk_accessible_reset_property(GTK_ACCESSIBLE(productUpdates_->gobj()),
                                  GTK_ACCESSIBLE_PROPERTY_DESCRIPTION);
  }
  ApplyProductUpdatesSensitivity();

  if (focusProductUpdatesEmail_) {
    // the prompt's visit, once a read shows the row: to the field while it
    // takes an address
    focusProductUpdatesEmail_ = false;
    if (view.ShowsEmail && !view.Checked) productUpdatesEmail_->grab_focus();
  }
}

void SettingsPage::ApplyProductUpdatesSensitivity() {
  const bool idle = preferencesLoaded_ && !productUpdatesUpdating_;
  productUpdates_->set_sensitive(idle);
  // to change the address: off, edit, on
  productUpdatesEmail_->set_editable(idle && !productUpdatesView_.Checked);
  productUpdatesResend_->set_sensitive(idle);
}

void SettingsPage::ShowProductUpdatesError(const std::string& code) {
  ShowAnnouncedLine(*productUpdatesError_, ProductUpdatesErrorText(code), kUrDanger);
}

void SettingsPage::FillProductUpdatesEmail(const std::string& email) {
  applyingProductUpdatesEmail_ = true;
  if (productUpdatesEmail_->get_text().raw() != email) productUpdatesEmail_->set_text(email);
  applyingProductUpdatesEmail_ = false;
  productUpdatesEmailEdited_ = false;
}

// The one writer of the earnings email row, from the sdk's row as its
// controller has it now: never a value of the page's own.
void SettingsPage::ApplyEarningsEmail() {
  const SdkHost::EarningsEmailRow row = host_.CurrentEarningsEmail();
  const bool shown = row.view && row.view->Shown;
  earningsEmailRow_->set_visible(shown);
  applyingEarningsEmail_ = true;  // echo guard around the programmatic write
  earningsEmail_->set_active(shown && row.view->Checked);
  applyingEarningsEmail_ = false;
  // a change on its way: the switch waits for the server's answer
  earningsEmail_->set_sensitive(shown && !row.view->Updating);
  // no words for none, nor for no email login, which hides the row; an
  // unknown refusal reads as a failure, as the product-updates row's does
  Glib::ustring error;
  if (shown && !row.error.empty() && row.error != urnet::EarningsEmailErrorNoEmailLogin) {
    error = T_("product_updates_email_failed", "Couldn't save. Check your connection and try again.");
  }
  // the row first, so the line is on screen when it is announced
  if (!error.empty()) earningsEmailErrorRow_->set_visible(true);
  ShowAnnouncedLine(*earningsEmailError_, error, kUrDanger);
  if (error.empty()) earningsEmailErrorRow_->set_visible(false);
}

// The user's switch: the controller takes the change, and the row is drawn
// again at once, so the switch waits at the server's setting until the
// answer moves it.
void SettingsPage::OnEarningsEmailToggled() {
  if (applyingEarningsEmail_) return;  // echo guard: a redraw is no tap
  host_.UpdateEarningsEmail(earningsEmail_->get_active());
  ApplyEarningsEmail();
}

// ONE writer for the state line under the switch. It never touches the switch
// itself — the switch is the REQUEST, this line is what is in force, and the
// whole point of the pair is that they can legitimately disagree.
void SettingsPage::ApplyKillSwitchState() {
  if (killSwitchState_ == nullptr || killSwitchStateRow_ == nullptr) return;
  const KillSwitchCopy copy = KillSwitchStateLine(host_.CurrentKillSwitchStatus());
  killSwitchStateRow_->set_visible(!copy.line.empty());
  if (copy.line.empty()) return;
  SetToned(*killSwitchState_, copy.attention ? kUrDanger : kUrTextMuted, copy.line);
}

void SettingsPage::OnKillSwitchToggled() {
  if (applyingKillSwitch_) return;  // echo guard

  const bool wanted = killSwitch_->get_active();
  if (wanted && on_require_service && !on_require_service()) {
    // the service blocks the traffic: without it the switch would only look on
    applyingKillSwitch_ = true;
    killSwitch_->set_active(false);
    applyingKillSwitch_ = false;
    return;
  }
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  // THREE legs now, not one. SdkHost writes LocalState and the device
  // synchronously and then drives urnetworkd's nftables ruleset — the leg that
  // makes this a kill switch rather than a preference — on a worker, because
  // it is a control-socket round trip and this handler runs on the GTK loop.
  host_.SetKillSwitch(wanted, [this, epoch, seen, wanted](KillSwitchStatus status) {
    if (*epoch != seen) return;  // a newer presentation owns the page
    // READ BACK rather than trust the write, on every leg. The soft legs are
    // already reflected in CurrentKillSwitch(); `status` carries what the
    // daemon says it really installed.
    const bool actual = host_.CurrentKillSwitch();
    if (actual != wanted) {
      // Even the local preference did not take. THAT is the case where the
      // switch must snap back — it is showing a request that does not exist.
      g_warning("settings: kill switch preference did not take (wanted %d, actual %d)",
                static_cast<int>(wanted), static_cast<int>(actual));
      applyingKillSwitch_ = true;
      killSwitch_->set_active(actual);
      applyingKillSwitch_ = false;
    }
    ApplyKillSwitchState();
    // A FAILED enforcement leg is made VISIBLE, not reverted. Flipping the
    // switch back would hide the failure and would also be a lie in the other
    // direction: the preference IS recorded and will be re-attempted at the
    // next connection. The state line above says what is in force; the snack
    // makes sure a user who is looking elsewhere still finds out.
    const KillSwitchCopy copy = KillSwitchStateLine(status);
    if (copy.attention) Snack(copy.line, true);
  });
  // Say something immediately — the round trip can take a moment and a control
  // that appears to do nothing is how the old wiring read.
  ApplyKillSwitchState();
}

void SettingsPage::SaveLogsToFile() {
  // TODO(sdk-wiring): urnw::LogFilePath — the app's own log file (windows
  // LogFilePath). The SDK exposes only the DIRECTORY (urnet::getLogDir), so
  // the newest regular file in it stands in; a real path accessor removes this
  // guess.
  std::string logDir;
  try {
    logDir = urnet::getLogDir();
  } catch (const std::exception& e) {
    g_warning("settings: urnet::getLogDir threw: %s", e.what());
  }
  std::string source;
  if (!logDir.empty()) {
    GDir* dir = g_dir_open(logDir.c_str(), 0, nullptr);
    if (dir != nullptr) {
      gint64 newest = -1;
      while (const char* name = g_dir_read_name(dir)) {
        const std::string candidate = logDir + "/" + name;
        if (!g_file_test(candidate.c_str(), G_FILE_TEST_IS_REGULAR)) continue;
        GStatBuf info{};
        if (g_stat(candidate.c_str(), &info) != 0) continue;
        if (static_cast<gint64>(info.st_mtime) > newest) {
          newest = static_cast<gint64>(info.st_mtime);
          source = candidate;
        }
      }
      g_dir_close(dir);
    }
  }
  if (source.empty()) {
    // Warning severity: it persists (the user asked for a file and there is
    // none — that is a diagnostic, not a status).
    Snack(T_("no_log_files_found", "No log file found"), true);
    return;
  }

  Gtk::Window* root = RootWindow();
  if (root == nullptr) {
    g_warning("settings: save logs dropped (page has no window yet)");
    return;
  }
  // The suggested name is the log file's STEM plus the .log extension — the
  // user saves the file they were shown, not a renamed copy.
  gchar* base = g_path_get_basename(source.c_str());
  std::string suggested = base ? base : "urnetwork.log";
  g_free(base);
  const auto dot = suggested.find_last_of('.');
  if (dot != std::string::npos) suggested = suggested.substr(0, dot);
  suggested += ".log";

  GtkFileDialog* dialog = gtk_file_dialog_new();
  gtk_file_dialog_set_title(dialog, T_("export_logs", "Export Logs"));
  gtk_file_dialog_set_initial_name(dialog, suggested.c_str());
  // The completion carries the epoch (a shared_ptr, so it outlives the page)
  // and is dropped when a newer Load() or the destructor has bumped it — the
  // same stale-async guard every SDK completion on this page uses.
  struct SavePayload {
    SettingsPage* page;
    std::shared_ptr<uint64_t> epoch;
    uint64_t seen;
    std::string source;
  };
  auto* payload = new SavePayload{this, epoch_, *epoch_, source};
  gtk_file_dialog_save(
      dialog, GTK_WINDOW(root->gobj()), nullptr,
      +[](GObject* dialogSource, GAsyncResult* result, gpointer data) {
        std::unique_ptr<SavePayload> owned(static_cast<SavePayload*>(data));
        GFile* target =
            gtk_file_dialog_save_finish(GTK_FILE_DIALOG(dialogSource), result, nullptr);
        if (target == nullptr) return;  // dismissed: a cancel is never a failure
        if (*owned->epoch != owned->seen) {  // the page moved on (or is gone)
          g_object_unref(target);
          return;
        }
        GFile* from = g_file_new_for_path(owned->source.c_str());
        GError* error = nullptr;
        // masked before anything is written: a mask that fails leaves the target as it was
        gchar* bytes = nullptr;
        gsize length = 0;
        bool ok = g_file_load_contents(from, nullptr, &bytes, &length, nullptr, &error) != FALSE;
        std::optional<std::string> masked;
        if (ok) {
          masked = LogToSave(std::string_view(bytes, length));
          g_free(bytes);
        }
        ok = masked && g_file_replace_contents(target, masked->data(), masked->size(), nullptr, FALSE,
                                           G_FILE_CREATE_NONE, nullptr, nullptr, &error) != FALSE;
        if (!ok) {
          g_warning("settings: save logs failed: %s",
                    error ? error->message : "(no error text)");
          owned->page->Snack(T_("something_went_wrong", "Something went wrong."), true);
        } else {
          owned->page->Snack(T_("save_logs", "Save logs"), false);
        }
        g_clear_error(&error);
        g_object_unref(from);
        g_object_unref(target);
      },
      payload);
  g_object_unref(dialog);
}

void SettingsPage::ConfirmUninstallService() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (confirmDialog_ && confirmDialog_->get_visible()) return;  // one sheet at a time

  confirmDialog_ = std::make_unique<Gtk::Window>();
  confirmDialog_->set_transient_for(*root);
  confirmDialog_->set_modal(true);
  confirmDialog_->set_title(T_("svc_service_label", "VPN service"));
  confirmDialog_->set_resizable(false);
  confirmDialog_->add_css_class("ur-sheet");
  CloseOnDismiss(*confirmDialog_);

  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  box->set_margin(24);
  box->set_size_request(320, -1);

  auto* heading =
      Gtk::make_managed<Gtk::Label>(T_("svc_service_label", "VPN service"));
  heading->add_css_class("ur-step-heading");
  heading->set_xalign(0);
  box->append(*heading);

  // The body says the two costs up front, so the elevation prompt is expected
  // (reworded from the windows string for systemd/polkit).
  auto* body = Gtk::make_managed<Gtk::Label>(
      T_("svc_uninstall_confirm",
         "This stops the URnetwork service and removes its systemd unit. The app can't "
         "connect until it is set up again. You will be asked for administrator "
         "permission."));
  body->add_css_class("ur-body");
  body->set_xalign(0);
  body->set_wrap(true);
  box->append(*body);

  auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  actions->set_halign(Gtk::Align::END);
  auto* cancel = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
  cancel->signal_clicked().connect([this] { confirmDialog_->set_visible(false); });
  actions->append(*cancel);
  auto* uninstall =
      Gtk::make_managed<Gtk::Button>(T_("svc_uninstall_action", "Uninstall"));
  uninstall->add_css_class("destructive-action");
  uninstall->signal_clicked().connect([this] {
    confirmDialog_->set_visible(false);
    // TODO(sdk-wiring): ServiceSetup::RunElevatedVerb("uninstall", 30000) —
    // the Linux analogue is a privileged unit removal (pkexec urnetworkd
    // uninstall -> systemctl stop/disable + unit file removal), followed by
    // AwaitState(NotInstalled, 5000) and a fresh Classify() to republish the
    // snapshot. A DECLINED elevation must stay SILENT (the user changed their
    // mind); every other outcome is a failure. Nothing can launch the verb in
    // this tree yet, which is exactly the spec's `!launched` branch — log it
    // and say so rather than pretend the service went away.
    g_warning("settings: service uninstall unavailable (no elevated verb wired)");
    Snack(T_("something_went_wrong", "Something went wrong."), true);
  });
  actions->append(*uninstall);
  box->append(*actions);

  confirmDialog_->set_child(*box);
  // DEFAULT IS CANCEL: Enter must never remove the service.
  cancel->set_receives_default(true);
  confirmDialog_->set_default_widget(*cancel);
  confirmDialog_->present();
}

// ---- feed slots -------------------------------------------------------------

void SettingsPage::OnRouteLocalEvent() {
  // The kill switch changed elsewhere — the connect surface owns a second
  // switch, and SdkHost also fires this after every enforcement-leg round
  // trip. Re-read BOTH halves under the echo guard: the switch shows the
  // request that IS, the line under it shows what is in force.
  if (killSwitch_ == nullptr) return;
  applyingKillSwitch_ = true;
  killSwitch_->set_active(host_.CurrentKillSwitch());
  applyingKillSwitch_ = false;
  ApplyKillSwitchState();
}

void SettingsPage::OnProviderIdentitiesEvent() {
  if (identitiesSheet_ && identitiesSheet_->get_visible()) identitiesSheet_->Refresh();
}

void SettingsPage::OnHotspotProxyEvent() {
  if (hotspotProxySheet_ && hotspotProxySheet_->get_visible()) hotspotProxySheet_->Refresh();
}

// ---- sheets -----------------------------------------------------------------

Gtk::Window* SettingsPage::RootWindow() {
  return dynamic_cast<Gtk::Window*>(get_root());
}

void SettingsPage::ShowDeviceNameSheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (!deviceNameSheet_) {
    deviceNameSheet_ = std::make_unique<SettingsDeviceNameSheet>(*root, host_);
    deviceNameSheet_->on_saved = [this](const std::string& name) {
      // One writer per surface: the page owns the cached name and the row.
      deviceName_ = name;
      KeepDeviceName(clientId_, name);
      ApplyFieldState(*deviceNameRow_.value, SettingsFieldState::Loaded, name);
      Snack(T_("device_name_updated", "Device name updated"), false);
    };
  }
  deviceNameSheet_->Open(deviceName_);
}

void SettingsPage::ShowBlockedLocationsSheet() {
  if (with_account_sign_in) {
    with_account_sign_in([this] { OpenBlockedLocationsSheet(); });
  } else {
    OpenBlockedLocationsSheet();
  }
}

void SettingsPage::OpenBlockedLocationsSheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr || !host_.AuthEpochCurrent(blockedLocationsAuthEpoch_) ||
      (sheet_open && sheet_open()) ||
      (blockedSheet_ && blockedSheet_->get_visible())) {
    return;
  }
  if (!blockedSheet_) {
    blockedSheet_ = std::make_unique<SettingsBlockedLocationsSheet>(*root, host_);
    blockedSheetVisibility_ = blockedSheet_->property_visible().signal_changed().connect([this] {
      if (on_sheet_open_changed) on_sheet_open_changed(blockedSheet_->get_visible());
    });
  }
  blockedSheet_->Open(blockedLocationsAuthEpoch_);
}

void SettingsPage::SetBlockedLocationsAuthEpoch(uint64_t epoch) {
  if (blockedLocationsAuthEpoch_ == epoch) return;
  blockedLocationsAuthEpoch_ = epoch;
  if (blockedSheet_) blockedSheet_->CloseForAuthChange();
}

void SettingsPage::ShowExcludedExitLocationsSheet(Gtk::Window* over) {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (!excludedExitSheet_) {
    excludedExitSheet_ = std::make_unique<SettingsExcludedExitLocationsSheet>(*root, host_);
  }
  // over the sheet that opened it (the Advanced editor), else the window
  excludedExitSheet_->set_transient_for(over ? *over : *root);
  excludedExitSheet_->Open();
}

void SettingsPage::ShowAppSplitRulesSheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (!appSplitSheet_) appSplitSheet_ = std::make_unique<AppSplitSheet>(*root, host_);
  appSplitSheet_->Open();
}

void SettingsPage::SetAppSplit(const appsplit::State& state) {
  if (state == appSplit_) return;  // every health poll hands it on
  appSplit_ = state;
  DrawAppSplitNote();
}

void SettingsPage::OnAppSplitEvent() {
  DrawAppSplitNote();
  if (appSplitSheet_) appSplitSheet_->Refresh();
}

void SettingsPage::DrawAppSplitNote() {
  if (appSplitNote_ == nullptr) return;  // the row is hidden on this host
  if (appsplit::ShowsUnavailableNotice(appSplit_)) {
    kit::SetTextOrCollapse(*appSplitNote_, T_("app_split_unavailable", "Not available on this PC"));
    return;
  }
  const std::string appMode = host_.AppSplit().AppMode;
  kit::SetTextOrCollapse(
      *appSplitNote_,
      appMode == urnet::SplitAppModeAllowlist
          ? T_("app_split_active_include", "Include active — only included apps use the VPN")
      : appMode == urnet::SplitAppModeDenylist
          ? T_("app_split_active_exclude", "Exclude active — excluded apps bypass the VPN")
          : T_("app_split_active_none", "No app split — all apps use the VPN"));
}

void SettingsPage::ShowHotspotProxySheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (!hotspotProxySheet_) hotspotProxySheet_ = std::make_unique<HotspotProxySheet>(*root, host_);
  hotspotProxySheet_->Open();
}

void SettingsPage::ShowIdentitySheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  // REUSED AS-IS (linux-reuse §2.9): the provider-identities list, identicons
  // and share sheet are already the canonical SDK rasters.
  if (!identitiesSheet_) {
    identitiesSheet_ = std::make_unique<ProviderIdentitiesSheet>(*root, host_);
  }
  identitiesSheet_->Open();
}

void SettingsPage::ShowLicensesSheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (!licensesSheet_) licensesSheet_ = std::make_unique<LicensesSheet>(*root);
  licensesSheet_->Open();
}

void SettingsPage::ShowReleaseNotesSheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (!releaseNotesSheet_) {
    auto notes = BundledReleaseNotes();
    if (!notes) return;  // the row is a plain value then, so nothing asks
    releaseNotesSheet_ = std::make_unique<ReleaseNotesSheet>(*root, std::move(notes));
  }
  releaseNotesSheet_->Open();
}

void SettingsPage::ShowVlessSheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) return;
  if (!vlessSheet_) vlessSheet_ = std::make_unique<VlessSheet>(*root, host_);
  vlessSheet_->Open();
}

// ---- snackbar ---------------------------------------------------------------

void SettingsPage::Snack(const Glib::ustring& message, bool error) {
  if (on_snackbar) {
    on_snackbar(message, error);
  } else {
    g_warning("settings: snackbar unbound; dropping message: %s", message.c_str());
  }
}

}  // namespace urnw
