// SPDX-License-Identifier: MPL-2.0
#include "AdvancedSheet.hpp"

#include <algorithm>
#include <utility>

#include <gtk/gtk.h>

#include "AdvancedPresentation.hpp"
#include "ConnectionRegionSheet.hpp"  // LocationDisplayName: the location list's name
#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

// The editor's own pieces (design1207 AdvancedEditor.dc.html), in both
// schemes: the stepper's pill and its buttons, the Pro badge (the Pro gold
// with its dark ink in both), the pink text actions and the footer's rule.
constexpr const char* kSheetCss = R"CSS(
.ur-advanced-stepper { border: 1px solid alpha($line, .35); border-radius: 18px; }
button.ur-advanced-step {
  background: none; background-image: none; border: none; box-shadow: none;
  min-width: 40px; min-height: 34px; padding: 0; font-size: 18px; color: $text;
}
button.ur-advanced-step:hover { background-color: alpha($line, .06); }
button.ur-advanced-step:disabled { opacity: 0.38; }
.ur-advanced-step-value { min-width: 28px; font-size: 15px; color: $text; }
.ur-advanced-pro {
  font-size: 11px; font-weight: 600; padding: 2px 7px; border-radius: 8px;
  background-color: #FFC400; color: #241A05;
}
button.ur-advanced-link {
  background: none; background-image: none; border: none; box-shadow: none;
  padding: 0; min-height: 0; font-weight: 600; color: $pink;
}
button.ur-advanced-link:disabled { opacity: 0.38; }
button.ur-advanced-open {
  background: none; background-image: none; border: none; box-shadow: none;
  padding: 0; min-height: 40px; font-weight: normal;
}
.ur-advanced-footer { border-top: 1px solid alpha($line, .10); }
)CSS";

void EnsureSheetCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  theme::AddStylesheet(kSheetCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
}

Gtk::Label* MakeFooterLine(const Glib::ustring& text) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class("ur-caption");
  label->set_xalign(0);
  label->set_wrap(true);
  return label;
}

// A location as the location list names it, as external text.
std::string PlaceName(const urnet::ConnectLocation& location) {
  return SanitizeExternalDisplayText(LocationDisplayName(location));
}

}  // namespace

AdvancedSheet::AdvancedSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
  EnsureBrandCss();
  EnsureDrawerCss();
  EnsureSheetCss();
  add_css_class("ur-sheet");
  set_title(T_("advanced", "Advanced"));
  set_transient_for(parent);
  set_modal(true);
  set_default_size(480, 680);
  set_hide_on_close(true);
  AddEscapeToClose(*this);
  BuildUi();
  // the speed check's controller is open while the sheet shows
  signal_hide().connect([this] { host_.SetSpeedCheckShown(false); });
}

AdvancedSheet::~AdvancedSheet() {
  *alive_ = false;
  // the carrier list is parented by hand, so it is unparented by hand
  if (carrierPopover_) carrierPopover_->unparent();
}

void AdvancedSheet::Open() {
  host_.SetSpeedCheckShown(true);
  RefreshSettings();
  RefreshStatus();
  RefreshSpeedCheck();
  present();
}

Gtk::Box* AdvancedSheet::MakeSection(Gtk::Box& form, const Glib::ustring& caption,
                                     bool proBadge) {
  auto* section = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  header->append(*MakeCaption(caption));
  if (proBadge) {
    auto* badge = Gtk::make_managed<Gtk::Label>(T_("supporter", "Pro"));
    badge->add_css_class("ur-advanced-pro");
    badge->set_valign(Gtk::Align::CENTER);
    header->append(*badge);
  }
  section->append(*header);
  auto* card = MakeCard(12);
  section->append(*card);
  form.append(*section);
  return card;
}

AdvancedSheet::Stepper AdvancedSheet::MakeStepperRow(Gtk::Box& card, const Glib::ustring& label,
                                                     std::function<void(int delta)> step) {
  Stepper out;
  auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  auto* title = Gtk::make_managed<Gtk::Label>(label);
  title->set_xalign(0);
  title->set_hexpand(true);
  title->set_wrap(true);
  row->append(*title);
  auto* pill = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
  pill->add_css_class("ur-advanced-stepper");
  pill->set_valign(Gtk::Align::CENTER);
  out.fewer = Gtk::make_managed<Gtk::Button>("−");
  out.fewer->add_css_class("ur-advanced-step");
  kit::SetAccessibleLabel(*out.fewer, T_("advanced_fewer", "Fewer") + Glib::ustring(", ") + label);
  out.fewer->set_tooltip_text(T_("advanced_fewer", "Fewer"));
  out.value = Gtk::make_managed<Gtk::Label>();
  out.value->add_css_class("ur-advanced-step-value");
  out.value->set_width_chars(2);
  out.more = Gtk::make_managed<Gtk::Button>("+");
  out.more->add_css_class("ur-advanced-step");
  kit::SetAccessibleLabel(*out.more, T_("advanced_more", "More") + Glib::ustring(", ") + label);
  out.more->set_tooltip_text(T_("advanced_more", "More"));
  out.fewer->signal_clicked().connect([step] { step(-1); });
  out.more->signal_clicked().connect([step] { step(1); });
  pill->append(*out.fewer);
  pill->append(*out.value);
  pill->append(*out.more);
  row->append(*pill);
  card.append(*row);
  return out;
}

Gtk::Switch* AdvancedSheet::MakeSwitchRow(Gtk::Box& card, const Glib::ustring& title,
                                          const Glib::ustring& note) {
  auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 3);
  text->set_hexpand(true);
  auto* label = Gtk::make_managed<Gtk::Label>(title);
  label->set_xalign(0);
  label->set_wrap(true);
  text->append(*label);
  text->append(*MakeFooterLine(note));
  row->append(*text);
  auto* toggle = Gtk::make_managed<Gtk::Switch>();
  toggle->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*toggle, title);
  row->append(*toggle);
  card.append(*row);
  return toggle;
}

Gtk::Button* AdvancedSheet::MakeOpenRow(Gtk::Box& card, const Glib::ustring& title,
                                        Gtk::Label*& value) {
  auto* button = Gtk::make_managed<Gtk::Button>();
  button->add_css_class("ur-advanced-open");
  auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  auto* label = Gtk::make_managed<Gtk::Label>(title);
  label->set_xalign(0);
  label->set_hexpand(true);
  row->append(*label);
  value = Gtk::make_managed<Gtk::Label>();
  value->add_css_class("dim-label");
  value->set_ellipsize(Pango::EllipsizeMode::END);
  value->set_max_width_chars(24);
  row->append(*value);
  auto* chevron = Gtk::make_managed<Gtk::Image>();
  chevron->set_from_icon_name("go-next-symbolic");
  chevron->set_pixel_size(11);
  chevron->add_css_class("ur-label-faint");
  kit::MarkDecorative(*chevron);
  row->append(*chevron);
  button->set_child(*row);
  kit::SetAccessibleLabel(*button, title);
  SetPointerCursor(*button);
  card.append(*button);
  return button;
}

void AdvancedSheet::BuildUi() {
  auto* root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
  set_child(*root);

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_vexpand(true);
  root->append(*scroller);
  auto* form = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
  form->set_margin(16);
  scroller->set_child(*form);

  // Providers: the fewest and the most, within the sdk's bounds
  {
    auto* card = MakeSection(*form, T_("site_app_providers", "Providers"));
    min_ = MakeStepperRow(*card, T_("advanced_min_providers", "Fewest providers"),
                          [this](int delta) { StepMin(delta); });
    max_ = MakeStepperRow(*card, T_("advanced_max_providers", "Most providers"),
                          [this](int delta) { StepMax(delta); });
    card->append(*MakeFooterLine(
        T_("advanced_providers_note", "Web and Streaming use both. Auto uses only the most.")));
  }

  // Exit type (Pro): the two switches, and the exit filter's status under them
  {
    auto* card = MakeSection(*form, T_("advanced_exit_type", "Exit type"), /*proBadge=*/true);
    residential_ = MakeSwitchRow(
        *card, T_("advanced_residential_only", "Residential exits only"),
        T_("advanced_residential_only_note",
           "Home internet connections, checked in the last day. Same rule as hosted proxies."));
    residential_->property_active().signal_changed().connect(
        [this] { OnExitTypeToggled(*residential_, /*residential=*/true); });
    uniqueIp_ = MakeSwitchRow(*card, T_("advanced_unique_ip", "Unique IP"),
                              T_("advanced_unique_ip_note",
                                 "An exit no other device in your network uses."));
    uniqueIp_->property_active().signal_changed().connect(
        [this] { OnExitTypeToggled(*uniqueIp_, /*residential=*/false); });
    statusLine_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    statusText_ = MakeFooterLine({});
    statusText_->set_hexpand(true);
    statusLine_->append(*statusText_);
    statusGetPro_ = Gtk::make_managed<Gtk::Button>(T_("get_pro", "Get Pro"));
    statusGetPro_->add_css_class("ur-advanced-link");
    statusGetPro_->set_valign(Gtk::Align::CENTER);
    statusGetPro_->signal_clicked().connect([this] {
      if (on_upgrade) on_upgrade();
    });
    statusLine_->append(*statusGetPro_);
    statusLine_->set_visible(false);
    card->append(*statusLine_);
  }

  // Speed check: test the connected providers, a row for each, drop the slow
  {
    auto* card = MakeSection(*form, T_("advanced_speed_check", "Speed check"));
    card->append(*MakeFooterLine(T_("advanced_speed_check_note",
                                    "Measure latency and speed through each connected provider, "
                                    "then drop the slow ones.")));
    testButton_ = Gtk::make_managed<Gtk::Button>(
        T_("advanced_test_providers", "Test connected providers"));
    testButton_->add_css_class("ur-pane-secondary");
    testButton_->set_margin(0);
    testButton_->signal_clicked().connect([this] { host_.TestConnectedProviders(); });
    card->append(*testButton_);
    auto* header = Gtk::make_managed<Gtk::Grid>();
    header->set_column_homogeneous(true);
    const Glib::ustring titles[] = {T_("widget_provider", "Provider"),
                                    T_("advanced_latency", "Latency"),
                                    T_("advanced_speed", "Speed")};
    for (int column = 0; column < 3; ++column) {
      auto* title = Gtk::make_managed<Gtk::Label>(titles[column]);
      title->add_css_class("ur-caption");
      title->set_xalign(0);
      header->attach(*title, column, 0);
    }
    card->append(*header);
    speedEmpty_ = MakeFooterLine(
        T_("advanced_speed_check_empty", "Run a test to see each provider here."));
    card->append(*speedEmpty_);
    speedRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 6);
    card->append(*speedRows_);
    removeSlow_ = Gtk::make_managed<Gtk::Button>(
        T_("advanced_remove_slow_providers", "Remove slow providers"));
    removeSlow_->add_css_class("ur-advanced-link");
    removeSlow_->set_halign(Gtk::Align::START);
    removeSlow_->signal_clicked().connect([this] { host_.RemoveSlowProviders(); });
    card->append(*removeSlow_);
  }

  // Mobile carrier: Any, or one carrier with providers at the selected location
  {
    auto* card = MakeSection(*form, T_("advanced_mobile_carrier", "Mobile carrier"));
    carrierRow_ = MakeOpenRow(*card, T_("advanced_carrier", "Carrier"), carrierValue_);
    carrierRow_->signal_clicked().connect([this] { OpenCarrierPicker(); });
    carrierPopover_ = Gtk::make_managed<Gtk::Popover>();
    carrierPopover_->set_parent(*carrierRow_);
    auto* scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroll->set_max_content_height(320);
    scroll->set_propagate_natural_height(true);
    carrierList_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    scroll->set_child(*carrierList_);
    carrierPopover_->set_child(*scroll);
    // while Unique IP is on, under the greyed row (ApplyUniqueIpRows)
    carrierUnused_ = MakeFooterLine(
        T_("advanced_unused_with_unique_ip", "Not used while Unique IP is on."));
    carrierUnused_->set_visible(false);
    card->append(*carrierUnused_);
    card->append(*MakeFooterLine(
        T_("advanced_carrier_note", "Needs carrier data on each provider first.")));
  }

  // Excluded locations: the same list as Settings'
  {
    auto* card = MakeSection(*form, T_("advanced_excluded_locations", "Excluded locations"));
    auto* row = MakeOpenRow(*card, T_("excluded_exit_locations", "Excluded exit locations"),
                            excludedValue_);
    row->signal_clicked().connect([this] {
      if (on_open_excluded_locations) on_open_excluded_locations();
    });
    card->append(*MakeFooterLine(T_("advanced_excluded_locations_note",
                                    "The same list as Settings → Excluded exit locations.")));
  }

  // Fixed IP backup: None, or a location the chooser picks
  {
    auto* card = MakeSection(*form, T_("advanced_fixed_ip_backup", "Fixed IP backup"));
    backupRow_ = MakeOpenRow(*card, T_("advanced_backup_exit", "Backup exit"), backupValue_);
    backupRow_->signal_clicked().connect([this] {
      if (on_pick_backup) on_pick_backup();
    });
    backupUnused_ = MakeFooterLine(
        T_("advanced_unused_with_unique_ip", "Not used while Unique IP is on."));
    backupUnused_->set_visible(false);
    card->append(*backupUnused_);
    card->append(*MakeFooterLine(T_("advanced_fixed_ip_backup_note",
                                    "Used only if the fixed exit goes offline. Works with Fixed IP "
                                    "on.")));
  }

  // Reset to defaults, and Done
  auto* footer = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  footer->add_css_class("ur-advanced-footer");
  auto* reset = Gtk::make_managed<Gtk::Button>(T_("advanced_reset_defaults", "Reset to defaults"));
  reset->add_css_class("ur-advanced-link");
  reset->set_hexpand(true);
  reset->set_halign(Gtk::Align::START);
  reset->set_margin_start(16);
  reset->signal_clicked().connect([this] { host_.ResetAdvancedToDefaults(); });
  footer->append(*reset);
  auto* done = Gtk::make_managed<Gtk::Button>(T_("done", "Done"));
  done->add_css_class("ur-pane-primary");
  done->signal_clicked().connect([this] { set_visible(false); });
  footer->append(*done);
  root->append(*footer);
}

void AdvancedSheet::RefreshSettings() {
  settings_ = host_.CurrentAdvancedSettings();
  syncing_ = true;
  const auto applyStepper = [](Stepper& stepper, int64_t value, int64_t lower, int64_t upper) {
    if (!stepper.value) return;
    stepper.value->set_text(std::to_string(value));
    stepper.fewer->set_sensitive(lower < value);
    stepper.more->set_sensitive(value < upper);
  };
  applyStepper(min_, settings_.minProviders, settings_.minProvidersLower,
               settings_.minProvidersUpper);
  applyStepper(max_, settings_.maxProviders, settings_.maxProvidersLower,
               settings_.maxProvidersUpper);
  if (residential_) residential_->set_active(settings_.residentialOnly);
  if (uniqueIp_) uniqueIp_->set_active(settings_.uniqueIp);
  ApplyUniqueIpRows();
  if (carrierValue_) {
    carrierValue_->set_text(settings_.carrierId.empty()
                                ? Glib::ustring(T_("advanced_carrier_any", "Any"))
                                : Glib::ustring(SanitizeExternalDisplayText(settings_.carrierName)));
  }
  if (backupValue_) {
    backupValue_->set_text(settings_.fixedIpBackup
                               ? Glib::ustring(PlaceName(*settings_.fixedIpBackup))
                               : Glib::ustring(T_("none", "None")));
  }
  if (excludedValue_) {
    // the count the row's chip shows; nothing while the list is empty
    std::string count;
    for (const urnet::AdvancedSummaryItem& item : host_.AdvancedSummary()) {
      if (item.kind == advanced::kKindExcludedLocations && item.count) {
        count = std::to_string(*item.count);
      }
    }
    excludedValue_->set_text(count);
  }
  syncing_ = false;
}

void AdvancedSheet::StepMin(int delta) {
  const int64_t next = std::clamp<int64_t>(settings_.minProviders + delta,
                                           settings_.minProvidersLower, settings_.minProvidersUpper);
  if (next == settings_.minProviders) return;
  // the step shows at once; the sdk's reading follows with its event
  settings_.minProviders = next;
  min_.value->set_text(std::to_string(next));
  min_.fewer->set_sensitive(settings_.minProvidersLower < next);
  min_.more->set_sensitive(next < settings_.minProvidersUpper);
  host_.SetMinProviders(next);
}

void AdvancedSheet::StepMax(int delta) {
  const int64_t next = std::clamp<int64_t>(settings_.maxProviders + delta,
                                           settings_.maxProvidersLower, settings_.maxProvidersUpper);
  if (next == settings_.maxProviders) return;
  settings_.maxProviders = next;
  max_.value->set_text(std::to_string(next));
  max_.fewer->set_sensitive(settings_.maxProvidersLower < next);
  max_.more->set_sensitive(next < settings_.maxProvidersUpper);
  host_.SetMaxProviders(next);
}

void AdvancedSheet::OnExitTypeToggled(Gtk::Switch& source, bool residential) {
  if (syncing_) return;
  const bool on = source.get_active();
  // Pro unlocks turning one on; off is always the user's
  if (on && !(is_pro && is_pro())) {
    syncing_ = true;
    source.set_active(residential ? settings_.residentialOnly : settings_.uniqueIp);
    syncing_ = false;
    if (on_upgrade) on_upgrade();
    return;
  }
  if (residential) {
    settings_.residentialOnly = on;
    host_.SetResidentialOnly(on);
  } else {
    settings_.uniqueIp = on;
    ApplyUniqueIpRows();
    host_.SetUniqueIp(on);
  }
}

void AdvancedSheet::ApplyUniqueIpRows() {
  // the sdk ignores the carrier and Fixed IP's backup while Unique IP is on,
  // so their rows grey out with it, each with the note under it
  const bool usable = !settings_.uniqueIp;
  if (carrierRow_) carrierRow_->set_sensitive(usable);
  if (backupRow_) backupRow_->set_sensitive(usable);
  if (carrierUnused_) carrierUnused_->set_visible(!usable);
  if (backupUnused_) backupUnused_->set_visible(!usable);
  if (!usable && carrierPopover_ && carrierPopover_->get_visible()) carrierPopover_->popdown();
}

void AdvancedSheet::RefreshStatus() {
  if (!statusLine_) return;
  const advanced::StatusLine line = advanced::StatusLineFor(host_.ExitFilterStatus());
  Glib::ustring text;
  switch (line) {
    case advanced::StatusLine::None:
      break;
    case advanced::StatusLine::ResidentialRequiresPro:
      text = T_("advanced_residential_requires_pro", "Residential exits only is part of Pro.");
      break;
    case advanced::StatusLine::NoResidentialSupply:
      text = T_("advanced_no_residential_supply",
                "No residential exits are available here right now.");
      break;
    case advanced::StatusLine::CarrierUnsupported:
      text = T_("advanced_carrier_note", "Needs carrier data on each provider first.");
      break;
    case advanced::StatusLine::NoUniqueSupply:
      text = T_("advanced_no_unique_supply", "No unique exit is available here right now.");
      break;
    case advanced::StatusLine::UniqueRateLimited:
      text = T_("advanced_unique_rate_limited", "Too many unique exit changes. Try again later.");
      break;
  }
  statusText_->set_text(text);
  statusGetPro_->set_visible(advanced::OffersGetPro(line));
  statusLine_->set_visible(!text.empty());
}

void AdvancedSheet::RefreshSpeedCheck() {
  if (!testButton_) return;
  const SdkHost::SpeedCheck check = host_.CurrentSpeedCheck();
  testButton_->set_label(check.running
                             ? Glib::ustring(T_("advanced_testing_providers", "Testing…"))
                             : Glib::ustring(T_("advanced_test_providers",
                                                "Test connected providers")));
  testButton_->set_sensitive(check.available && !check.running);
  RemoveAllChildren(*speedRows_);
  for (const urnet::ProviderSpeedResult& result : check.results) {
    auto* row = Gtk::make_managed<Gtk::Grid>();
    row->set_column_homogeneous(true);
    auto* place = Gtk::make_managed<Gtk::Label>(SanitizeExternalDisplayText(
        advanced::ResultPlace(result.Country, result.CountryCode, result.Region, result.City)));
    place->set_xalign(0);
    place->set_ellipsize(Pango::EllipsizeMode::END);
    row->attach(*place, 0, 0);
    auto* latency = Gtk::make_managed<Gtk::Label>(
        result.HasLatency
            ? Format(T_("dns_lookup_latency", "{} ms"), advanced::LatencyMs(result.LatencyMillis))
            : std::string());
    latency->set_xalign(0);
    row->attach(*latency, 1, 0);
    auto* speed = Gtk::make_managed<Gtk::Label>(
        result.HasSpeed ? Format(T_("provide_share_speed_mbps", "{} Mbps"),
                                 advanced::SpeedMbps(result.SpeedBytesPerSecond))
                        : std::string());
    speed->set_xalign(0);
    row->attach(*speed, 2, 0);
    // a slow provider's figures in the danger tone
    if (result.Slow) {
      latency->add_css_class("ur-danger-text");
      speed->add_css_class("ur-danger-text");
    }
    speedRows_->append(*row);
  }
  speedEmpty_->set_visible(!check.tested);
  speedRows_->set_visible(check.tested && !check.results.empty());
  removeSlow_->set_sensitive(check.available && check.hasSlowProviders && !check.running);
}

void AdvancedSheet::OpenCarrierPicker() {
  RemoveAllChildren(*carrierList_);
  auto* loading = Gtk::make_managed<Gtk::Label>(T_("loading", "Loading..."));
  loading->add_css_class("dim-label");
  loading->set_margin(8);
  carrierList_->append(*loading);
  carrierPopover_->popup();
  // the carriers with providers where the connection goes
  const std::weak_ptr<bool> alive = alive_;
  host_.FindProviderCarriers(host_.SelectedLocation(),
                             [this, alive](std::optional<urnet::ProviderCarrierList> carriers) {
                               if (alive.expired()) return;
                               ShowCarriers(carriers);
                             });
}

void AdvancedSheet::ShowCarriers(const std::optional<urnet::ProviderCarrierList>& carriers) {
  RemoveAllChildren(*carrierList_);
  // Any first, then the carriers as the sdk lists them; a failed read leaves Any
  const auto addRow = [this](const Glib::ustring& name, const Glib::ustring& caption,
                             const std::string& id, const std::string& carrierName) {
    auto* button = Gtk::make_managed<Gtk::Button>();
    button->add_css_class("flat");
    auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    auto* title = Gtk::make_managed<Gtk::Label>(name);
    title->set_xalign(0);
    text->append(*title);
    if (!caption.empty()) {
      auto* line = Gtk::make_managed<Gtk::Label>(caption);
      line->add_css_class("ur-caption");
      line->set_xalign(0);
      text->append(*line);
    }
    button->set_child(*text);
    kit::SetAccessibleLabel(*button, caption.empty() ? name : name + ", " + caption);
    button->signal_clicked().connect([this, id, carrierName] {
      carrierPopover_->popdown();
      host_.SetCarrier(id, carrierName);
    });
    carrierList_->append(*button);
  };
  addRow(T_("advanced_carrier_any", "Any"), {}, std::string(), std::string());
  if (!carriers) return;
  for (const urnet::ProviderCarrier& carrier : *carriers) {
    const Glib::ustring caption = Format(TN_("provider_count", "{} provider", "{} providers",
                                             static_cast<unsigned long>(carrier.provider_count)),
                                         carrier.provider_count);
    addRow(SanitizeExternalDisplayText(carrier.name), caption, carrier.carrier_id, carrier.name);
  }
}

}  // namespace urnw
