// SPDX-License-Identifier: MPL-2.0
#include "AdvancedSheet.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include <gtk/gtk.h>

#include "AdvancedPresentation.hpp"
#include "ConnectionRegionSheet.hpp"  // LocationDisplayName: the location list's name
#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ProgressRing.hpp"
#include "ProviderLocationRow.hpp"  // PlaceLabel: the provider list's name
#include "ThemeHost.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

// The editor's own pieces (design1207 AdvancedEditor.dc.html), in both
// schemes: the stepper's pill and its buttons, the Pro badge (the Pro gold
// with its dark ink in both), the pink text actions, the footer's rule, and
// the speed check's rows: the metrics line in tabular figures (its tone a
// role class: dim-label, ur-label-faint or ur-danger-text) and the spinner in
// the action blue at the progress ring's size (the ring draws its own,
// ThemePalette.hpp kUrProgressArc).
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
.ur-speed-metrics { font-size: 13px; font-feature-settings: "tnum"; }
.ur-speed-progress { color: $blue; min-width: 20px; min-height: 20px; }
)CSS";

// The speed row's indicator box, always there at the row's right edge, and
// the spinner and the ring in it.
constexpr int kSpeedIndicatorPx = 20;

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
    // Test, or Stop testing while a test runs (RefreshSpeedCheck): the
    // secondary style either way, the card's width, so it never moves
    testButton_->signal_clicked().connect([this] {
      if (speedTestStops_) {
        host_.StopSpeedCheckTest();
      } else {
        host_.TestConnectedProviders();
      }
    });
    card->append(*testButton_);
    // in place of the list while there is none: connect first, or the
    // providers are still being found (RefreshSpeedCheck)
    speedEmpty_ = MakeFooterLine({});
    card->append(*speedEmpty_);
    // the rows, each the place over its figures with one indicator at the
    // right edge (MakeSpeedRow); no column header, the figures carry units
    speedRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 10);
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
    backupNote_ = MakeFooterLine("");
    card->append(*backupNote_);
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
  // the Fixed IP switch's reading, as the connect options read it (a nil
  // profile is the sdk's default): the backup row picks only with it on
  std::optional<urnet::PerformanceProfile> profile = host_.GetPerformanceProfile();
  if (!profile) profile = urnet::defaultPerformanceProfile();
  fixedIp_ = SdkHost::IsFixedIpProfile(profile);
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
  // so their rows grey out with it, each with the note under it; the backup
  // row greys out with Fixed IP off as well, its section still there with
  // the backup or None and "Works with Fixed IP on." (owner 2026-12-08)
  const bool usable = !settings_.uniqueIp;
  const bool backupEnabled = advanced::BackupRowEnabled(fixedIp_, settings_.uniqueIp);
  if (carrierRow_) carrierRow_->set_sensitive(usable);
  if (backupRow_) backupRow_->set_sensitive(backupEnabled);
  if (carrierUnused_) carrierUnused_->set_visible(!usable);
  if (backupNote_) {
    if (!usable) {
      backupNote_->set_text(T_("advanced_unused_with_unique_ip", "Not used while Unique IP is on."));
    } else if (!backupEnabled) {
      backupNote_->set_text(T_("advanced_works_with_fixed_ip_on", "Works with Fixed IP on."));
    } else {
      backupNote_->set_text(T_("advanced_fixed_ip_backup_note",
                               "Used only if the fixed exit goes offline. Works with Fixed IP on."));
    }
  }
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
  const advanced::SpeedCheckView view =
      advanced::SpeedCheckViewFor(check.connected, check.running, check.results.size());
  // Test, or Stop testing while a test runs, which a click then stops
  speedTestStops_ = view.action == advanced::SpeedTestAction::Stop;
  testButton_->set_label(speedTestStops_
                             ? Glib::ustring(T_("advanced_speed_stop", "Stop testing"))
                             : Glib::ustring(T_("advanced_test_providers",
                                                "Test connected providers")));
  testButton_->set_sensitive(view.actionEnabled);
  // The rows in the sdk's order (a row for every connected provider, as soon
  // as the controller opens): each one the sdk still lists is kept and read
  // again in place, a new one goes in after the row before it, and one it no
  // longer lists leaves. Nothing is rebuilt, so a live change never moves a
  // row or the keyboard focus.
  std::vector<SpeedRow> next;
  next.reserve(check.results.size());
  Gtk::Widget* previous = nullptr;
  for (size_t index = 0; index < check.results.size(); ++index) {
    const urnet::ProviderSpeedResult& result = check.results[index];
    const std::string clientId = result.ClientId.value_or(std::string());
    const std::string key = clientId.empty() ? "#" + std::to_string(index) : clientId;
    const auto kept = std::find_if(speedRowList_.begin(), speedRowList_.end(),
                                   [&key](const SpeedRow& row) { return row.root && row.key == key; });
    SpeedRow row;
    if (kept != speedRowList_.end()) {
      row = *kept;
      kept->root = nullptr;  // taken: it stays
      if (previous) {
        speedRows_->reorder_child_after(*row.root, *previous);
      } else {
        speedRows_->reorder_child_at_start(*row.root);
      }
    } else {
      row = MakeSpeedRow(key, clientId);
      if (previous) {
        speedRows_->insert_child_after(*row.root, *previous);
      } else {
        speedRows_->prepend(*row.root);
      }
    }
    ApplySpeedRow(row, result, check.running);
    previous = row.root;
    next.push_back(row);
  }
  for (const SpeedRow& gone : speedRowList_) {
    if (gone.root) speedRows_->remove(*gone.root);
  }
  speedRowList_ = std::move(next);
  speedRows_->set_visible(view.showList);
  switch (view.empty) {
    case advanced::SpeedCheckEmpty::None:
      speedEmpty_->set_text({});
      break;
    case advanced::SpeedCheckEmpty::ConnectFirst:
      speedEmpty_->set_text(T_("advanced_speed_connect_first", "Connect to test your providers."));
      break;
    case advanced::SpeedCheckEmpty::FindingProviders:
      speedEmpty_->set_text(T_("conn_finding_providers", "Finding providers…"));
      break;
  }
  speedEmpty_->set_visible(view.empty != advanced::SpeedCheckEmpty::None);
  removeSlow_->set_sensitive(check.connected && check.hasSlowProviders && !check.running);
}

AdvancedSheet::SpeedRow AdvancedSheet::MakeSpeedRow(const std::string& key,
                                                    const std::string& clientId) {
  SpeedRow row;
  row.key = key;
  row.clientId = clientId;
  // one component for both figures (owner 2026-12-08): the place over the
  // metrics line, one indicator at the right edge, then the remove icon. A
  // group to assistive tech, named by what it shows (ApplySpeedRow); the
  // role is construct-only, so the box comes from the C constructor.
  row.root = Gtk::manage(Glib::wrap(GTK_BOX(g_object_new(
      GTK_TYPE_BOX, "orientation", GTK_ORIENTATION_HORIZONTAL, "spacing", 12, "accessible-role",
      GTK_ACCESSIBLE_ROLE_GROUP, nullptr))));
  auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
  lines->set_hexpand(true);
  lines->set_valign(Gtk::Align::CENTER);
  // line 1: the place, primary text on one line
  row.place = Gtk::make_managed<Gtk::Label>();
  row.place->set_xalign(0);
  row.place->set_ellipsize(Pango::EllipsizeMode::END);
  lines->append(*row.place);
  // line 2: both figures, secondary text in tabular figures
  row.metrics = Gtk::make_managed<Gtk::Label>();
  row.metrics->add_css_class("ur-speed-metrics");
  row.metrics->set_xalign(0);
  row.metrics->set_ellipsize(Pango::EllipsizeMode::END);
  lines->append(*row.metrics);
  row.root->append(*lines);
  // the indicator, vertically centred in a box that is always there, so
  // nothing moves as it comes and goes
  auto* indicator = Gtk::make_managed<Gtk::Box>();
  indicator->set_size_request(kSpeedIndicatorPx, kSpeedIndicatorPx);
  indicator->set_valign(Gtk::Align::CENTER);
  row.queued = Gtk::make_managed<Gtk::Spinner>();
  row.queued->add_css_class("ur-speed-progress");
  row.queued->set_size_request(kSpeedIndicatorPx, kSpeedIndicatorPx);
  row.queued->set_halign(Gtk::Align::CENTER);
  row.queued->set_valign(Gtk::Align::CENTER);
  row.queued->set_visible(false);
  kit::SetAccessibleLabel(*row.queued, T_("advanced_speed_waiting", "Waiting"));
  indicator->append(*row.queued);
  row.ring = Gtk::make_managed<ProgressRing>(kSpeedIndicatorPx);
  row.ring->set_halign(Gtk::Align::CENTER);
  row.ring->set_visible(false);
  indicator->append(*row.ring);
  row.root->append(*indicator);
  // the remove icon, trailing-most, as the provider list's: a flat button the
  // keyboard reaches in the row's order
  row.remove = Gtk::make_managed<Gtk::Button>();
  row.remove->set_icon_name("window-close-symbolic");
  row.remove->add_css_class("flat");
  row.remove->add_css_class("destructive-action");
  row.remove->set_valign(Gtk::Align::CENTER);
  row.remove->set_focusable(true);
  row.remove->set_tooltip_text(T_("advanced_remove_provider", "Remove provider"));
  row.remove->set_visible(!clientId.empty());
  row.remove->signal_clicked().connect([this, clientId] { RemoveSpeedRow(clientId); });
  row.root->append(*row.remove);
  return row;
}

void AdvancedSheet::ApplySpeedRow(SpeedRow& row, const urnet::ProviderSpeedResult& result,
                                  bool running) {
  // named as the provider list names it: "City, Region, Country", or
  // "Location unknown"
  ProviderLocationRow location;
  location.city = result.City;
  location.region = result.Region;
  location.country = result.Country;
  const std::string place = PlaceLabel(location);
  const Glib::ustring name =
      place.empty() ? Glib::ustring(T_("provider_location_unknown", "Location unknown"))
                    : Glib::ustring(SanitizeExternalDisplayText(place));
  row.place->set_text(name);
  const advanced::SpeedRowState state = advanced::SpeedRowStateFor(result.State);
  const advanced::SpeedRowView view =
      advanced::SpeedRowViewFor(state, running, result.HasLatency, result.HasSpeed, result.Slow);
  // the app's existing words and formatting, a dash with its unit kept for a
  // value not in
  const std::string dash = T_("adv_na", "—");
  advanced::SpeedRowWords words;
  words.latency = Format(T_("dns_lookup_latency", "{} ms"), advanced::LatencyMs(result.LatencyMillis));
  words.latencyNone = Format(T_("dns_lookup_latency", "{} ms"), dash);
  words.speed = Format(T_("provide_share_speed_mbps", "{} Mbps"),
                       advanced::SpeedMbps(result.SpeedBytesPerSecond));
  words.speedNone = Format(T_("provide_share_speed_mbps", "{} Mbps"), dash);
  words.dash = dash;
  words.latencyHeading = T_("advanced_latency", "Latency");
  words.speedHeading = T_("advanced_speed", "Speed");
  words.slow = T_("advanced_speed_slow", "Slow");
  words.noAnswer = T_("advanced_speed_no_answer", "No answer");
  words.waiting = T_("advanced_speed_waiting", "Waiting");
  words.testingLatency = T_("advanced_speed_testing_latency", "Testing latency…");
  words.testingSpeed = T_("advanced_speed_testing_speed", "Testing speed…");
  // line 2, in one tone at a time: secondary, the faint role never tested,
  // the danger tone done and slow
  row.metrics->set_text(advanced::SpeedMetricsLine(view, words));
  const auto tone = [&row](const char* cssClass, bool on) {
    if (on) {
      row.metrics->add_css_class(cssClass);
    } else {
      row.metrics->remove_css_class(cssClass);
    }
  };
  tone("dim-label", view.tone == advanced::SpeedLineTone::Secondary);
  tone("ur-label-faint", view.tone == advanced::SpeedLineTone::Faint);
  tone("ur-danger-text", view.tone == advanced::SpeedLineTone::Slow);
  // the indicator: the spinner, spinning only while it shows, or the ring at
  // the measurement's progress, named by the testing word and the percent
  // done
  const bool spinner = view.indicator == advanced::SpeedIndicator::Spinner;
  row.queued->set_visible(spinner);
  row.queued->set_spinning(spinner);
  const bool latencyRing = view.indicator == advanced::SpeedIndicator::LatencyRing;
  const bool speedRing = view.indicator == advanced::SpeedIndicator::SpeedRing;
  if (latencyRing) {
    row.ring->SetProgress(result.LatencyProgress,
                          advanced::SpeedRingName(words.testingLatency, result.LatencyProgress));
  } else if (speedRing) {
    row.ring->SetProgress(result.SpeedProgress,
                          advanced::SpeedRingName(words.testingSpeed, result.SpeedProgress));
  }
  row.ring->set_visible(latencyRing || speedRing);
  // the row reads the place, then its values or its state; the remove icon's
  // name says which provider it removes
  kit::SetAccessibleLabel(*row.root, advanced::SpeedRowName(name, view, words));
  kit::SetAccessibleLabel(*row.remove,
                          T_("advanced_remove_provider", "Remove provider") + Glib::ustring(", ") + name);
  row.root->set_visible(true);
}

void AdvancedSheet::RemoveSpeedRow(const std::string& clientId) {
  if (clientId.empty()) return;
  const auto at = std::find_if(speedRowList_.begin(), speedRowList_.end(),
                               [&clientId](const SpeedRow& row) { return row.clientId == clientId; });
  if (at != speedRowList_.end()) {
    // the keyboard goes on to the next row's icon (else the one before, else
    // Test) before this row goes, which the sdk does at once
    Gtk::Widget* focus = testButton_;
    for (auto it = std::next(at); it != speedRowList_.end(); ++it) {
      if (it->remove && it->remove->get_visible()) {
        focus = it->remove;
        break;
      }
    }
    if (focus == testButton_) {
      for (auto it = at; it != speedRowList_.begin();) {
        --it;
        if (it->remove && it->remove->get_visible()) {
          focus = it->remove;
          break;
        }
      }
    }
    if (at->remove && at->remove->has_focus() && focus) focus->grab_focus();
    at->root->set_visible(false);
  }
  host_.RemoveSpeedCheckProvider(clientId);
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
