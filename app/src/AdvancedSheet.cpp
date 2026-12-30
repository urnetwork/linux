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
#include "ThemeHost.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

// The editor's own pieces (design1207 AdvancedEditor.dc.html), in both
// schemes: the stepper's pill and its buttons, the Pro badge (the Pro gold
// with its dark ink in both), the link-blue text actions, the footer's rule, and
// the speed check's rows: the metrics line in tabular figures (its tone a
// role class: dim-label, ur-label-faint or ur-danger-text) and the spinner in
// the action blue at the progress ring's size (the ring draws its own,
// ThemePalette.hpp kUrProgressArc). The line under New address keeps the room
// of its two lines, so the rows below stay where they are as it changes.
constexpr const char* kSheetCss = R"CSS(
.ur-advanced-stepper { border: 1px solid alpha($line, .35); border-radius: 12px; }
button.ur-advanced-step {
  background: none; background-image: none; border: none; box-shadow: none;
  min-width: 40px; min-height: 34px; padding: 0; font-size: 15pt; line-height: 21pt; color: $text;
}
button.ur-advanced-step:hover { background-color: alpha($line, .06); }
button.ur-advanced-step:disabled { opacity: 0.38; }
.ur-advanced-step-value { min-width: 28px; font-size: 10.5pt; line-height: 15pt; color: $text; }
.ur-advanced-pro {
  font-size: 8.25pt; line-height: 12pt; font-weight: bold; padding: 4px 8px; border-radius: 8px;
  background-color: $gold; color: $onFill;
}
button.ur-advanced-link {
  background: none; background-image: none; border: none; box-shadow: none;
  padding: 0; min-height: 0; font-weight: bold; color: $blueText;
}
button.ur-advanced-link:disabled { opacity: 0.38; }
button.ur-advanced-open {
  background: none; background-image: none; border: none; box-shadow: none;
  padding: 0; min-height: 34px; font-weight: normal;
}
.ur-advanced-new-address-note { min-height: 32px; }
.ur-caption.ur-advanced-warning { color: $amber; }
.ur-advanced-footer { border-top: 1px solid alpha($line, .10); }
.ur-speed-metrics { font-size: 10.5pt; line-height: 15pt; font-feature-settings: "tnum"; }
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
  set_default_size(440, 680);
  set_hide_on_close(true);
  CloseOnDismiss(*this);
  BuildUi();
}

AdvancedSheet::~AdvancedSheet() {
  // the carrier list is parented by hand, so it is unparented by hand
  if (carrierPopover_) carrierPopover_->unparent();
}

void AdvancedSheet::Open() {
  // the controller is open with the presentation: its GetSnapshot, at once
  Refresh();
  present();
}

void AdvancedSheet::Refresh() {
  if (!testButton_) return;
  // The controller's GetSnapshot, drawn at once as the sheet opens and again
  // at each change. With no controller every field is zero: what shows stays,
  // greyed, so a count never reads 0 nor a control acts on nothing.
  const urnet::AdvancedSettingsSnapshot snapshot = host_.AdvancedPanel();
  if (!snapshot.Loaded) {
    form_->set_sensitive(false);
    return;
  }
  snapshot_ = snapshot;
  form_->set_sensitive(true);
  ApplySettings();
  ApplyNewAddress();
  ApplyStatus();
  ApplySpeedCheck();
  if (carrierPopover_ && carrierPopover_->get_visible()) ShowCarriers();
}

std::optional<urnet::ConnectLocation> AdvancedSheet::FixedIpBackup() const {
  return snapshot_.FixedIpBackup;
}

void AdvancedSheet::SetFixedIpBackup(const std::optional<urnet::ConnectLocation>& location) {
  host_.AdvancedPanelAction([location](const urnet::AdvancedSettingsViewController& vc) {
    vc.setFixedIpBackup(location);
  });
}

Gtk::Box* AdvancedSheet::MakeSection(Gtk::Box& form, const Glib::ustring& caption,
                                     bool proBadge) {
  auto* section = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  if (!caption.empty()) {
    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    header->append(*MakeCaption(caption));
    if (proBadge) {
      auto* badge = Gtk::make_managed<Gtk::Label>(T_("supporter", "Pro"));
      badge->add_css_class("ur-advanced-pro");
      badge->set_valign(Gtk::Align::CENTER);
      header->append(*badge);
    }
    section->append(*header);
  }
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
  auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  text->set_hexpand(true);
  auto* label = Gtk::make_managed<Gtk::Label>(title);
  label->set_xalign(0);
  label->set_wrap(true);
  text->append(*label);
  if (!note.empty()) text->append(*MakeFooterLine(note));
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
  // greyed until the controller has read its sources (Refresh)
  form->set_sensitive(false);
  form_ = form;
  scroller->set_child(*form);

  // Providers: the fewest and the most, within the sdk's bounds
  {
    auto* card = MakeSection(*form, T_("site_app_providers", "Providers"));
    // a step is the controller's, within its bounds; the snapshot shows it
    min_ = MakeStepperRow(*card, T_("advanced_min_providers", "Fewest providers"), [this](int delta) {
      host_.AdvancedPanelAction(
          [delta](const urnet::AdvancedSettingsViewController& vc) { vc.stepMinProviders(delta); });
    });
    max_ = MakeStepperRow(*card, T_("advanced_max_providers", "Most providers"), [this](int delta) {
      host_.AdvancedPanelAction(
          [delta](const urnet::AdvancedSettingsViewController& vc) { vc.stepMaxProviders(delta); });
    });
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
    newAddress_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    newAddressButton_ =
        Gtk::make_managed<Gtk::Button>(T_("advanced_new_address", "New address"));
    newAddressButton_->add_css_class("ur-pane-secondary");
    newAddressButton_->set_margin(0);
    newAddressButton_->signal_clicked().connect([this] {
      host_.AdvancedPanelAction(
          [](const urnet::AdvancedSettingsViewController& vc) { vc.requestNewAddress(); });
    });
    newAddress_->append(*newAddressButton_);
    newAddressNote_ = MakeFooterLine({});
    newAddressNote_->add_css_class("ur-advanced-new-address-note");
    newAddressNote_->set_yalign(0);
    newAddress_->append(*newAddressNote_);
    newAddress_->set_visible(false);
    card->append(*newAddress_);
    statusLine_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    statusText_ = MakeFooterLine({});
    statusText_->set_hexpand(true);
    statusLine_->append(*statusText_);
    statusGetPro_ = Gtk::make_managed<Gtk::Button>(T_("get_pro", "Get Pro"));
    statusGetPro_->add_css_class("ur-advanced-link");
    statusGetPro_->set_valign(Gtk::Align::CENTER);
    // only the residential gate offers it (advanced::OffersGetPro)
    statusGetPro_->signal_clicked().connect([this] {
      if (on_upgrade) on_upgrade(false);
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
    // Test, or Stop testing while a test runs (the snapshot's SpeedButton):
    // the secondary style either way, the card's width, so it never moves
    testButton_->signal_clicked().connect([this] {
      const bool stops = speedTestStops_;
      host_.AdvancedPanelAction([stops](const urnet::AdvancedSettingsViewController& vc) {
        if (stops) {
          vc.stopTest();
        } else {
          vc.testConnectedProviders();
        }
      });
    });
    card->append(*testButton_);
    // in place of the list while there is none: connect first, or the
    // providers are still being found (ApplySpeedCheck)
    speedEmpty_ = MakeFooterLine({});
    card->append(*speedEmpty_);
    // the rows, each the place over its figures with one indicator at the
    // right edge (MakeSpeedRow); no column header, the figures carry units
    speedRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    card->append(*speedRows_);
    // the slow and the legacy providers (owner, 2026-12-09: "Call it remove
    // slow and legacy providers"), as the sdk decides
    removeSlow_ = Gtk::make_managed<Gtk::Button>(
        T_("advanced_remove_slow_legacy_providers", "Remove slow and legacy providers"));
    removeSlow_->add_css_class("ur-advanced-link");
    removeSlow_->set_halign(Gtk::Align::START);
    removeSlow_->signal_clicked().connect([this] {
      host_.AdvancedPanelAction(
          [](const urnet::AdvancedSettingsViewController& vc) { vc.removeSlowProviders(); });
    });
    card->append(*removeSlow_);
  }

  // Mobile carrier: Any, or one carrier with providers at the selected location
  {
    auto* card = MakeSection(*form, T_("advanced_mobile_carrier", "Mobile carrier"));
    carrierRow_ = MakeOpenRow(*card, T_("advanced_carrier", "Carrier"), carrierValue_);
    carrierRow_->signal_clicked().connect([this] { OpenCarrierPicker(); });
    carrierPopover_ = Gtk::make_managed<Gtk::Popover>();
    carrierPopover_->set_parent(*carrierRow_);
    // the carriers are asked for only while the picker shows
    carrierPopover_->signal_closed().connect([this] {
      host_.AdvancedPanelAction(
          [](const urnet::AdvancedSettingsViewController& vc) { vc.setCarriersWanted(false); });
    });
    auto* scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroll->set_max_content_height(320);
    scroll->set_propagate_natural_height(true);
    carrierList_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    scroll->set_child(*carrierList_);
    carrierPopover_->set_child(*scroll);
    // why the row is greyed, under it, as the sdk says (ApplyRowReasons)
    carrierReason_ = MakeFooterLine({});
    carrierReason_->set_visible(false);
    card->append(*carrierReason_);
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
    // one note under the row (ApplyRowReasons): why it is greyed, as the sdk
    // says, else what the backup is for
    backupNote_ = MakeFooterLine({});
    card->append(*backupNote_);
  }

  // Nearby locations: its switch alone, with no heading, in every mode (owner,
  // 2026-12-29)
  {
    auto* card = MakeSection(*form, {});
    nearbyLocations_ = MakeSwitchRow(
        *card, T_("use_nearby_locations", "Use nearby locations"),
        T_("use_nearby_locations_note",
           "If no provider is available in the place you chose, connect through one in the same "
           "region or country."));
    nearbyLocations_->property_active().signal_changed().connect([this] {
      if (syncing_) return;
      const bool on = nearbyLocations_->get_active();
      host_.AdvancedPanelAction(
          [on](const urnet::AdvancedSettingsViewController& vc) { vc.setUseNearbyLocations(on); });
    });
    // off, and the chosen place has no provider (ApplyStatus)
    nearbyStatus_ = MakeFooterLine(
        T_("advanced_no_location_supply", "No provider is available here right now."));
    nearbyStatus_->add_css_class("ur-advanced-warning");
    nearbyStatus_->set_visible(false);
    card->append(*nearbyStatus_);
  }

  // Post-quantum encryption: its switch alone, with no heading, wherever the
  // sdk says the row is (ApplySettings)
  {
    postQuantumCard_ = MakeSection(*form, {});
    postQuantum_ = MakeSwitchRow(*postQuantumCard_,
                                 T_("post_quantum_encryption", "Post Quantum Encryption"), {});
    postQuantum_->property_active().signal_changed().connect([this] {
      if (syncing_) return;
      const bool on = postQuantum_->get_active();
      host_.AdvancedPanelAction(
          [on](const urnet::AdvancedSettingsViewController& vc) { vc.setPostQuantumEncryption(on); });
    });
  }

  // Reset to defaults, and Done
  auto* footer = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  footer->add_css_class("ur-advanced-footer");
  auto* reset = Gtk::make_managed<Gtk::Button>(T_("advanced_reset_defaults", "Reset to defaults"));
  reset->add_css_class("ur-advanced-link");
  reset->set_hexpand(true);
  reset->set_halign(Gtk::Align::START);
  reset->set_margin_start(16);
  reset->signal_clicked().connect([this] {
    host_.AdvancedPanelAction([](const urnet::AdvancedSettingsViewController& vc) { vc.resetToDefaults(); });
  });
  footer->append(*reset);
  auto* done = Gtk::make_managed<Gtk::Button>(T_("done", "Done"));
  done->add_css_class("ur-pane-primary");
  done->signal_clicked().connect([this] { set_visible(false); });
  footer->append(*done);
  root->append(*footer);
}

void AdvancedSheet::ApplySettings() {
  syncing_ = true;
  const auto applyStepper = [](Stepper& stepper, int64_t value, int64_t lower, int64_t upper) {
    if (!stepper.value) return;
    stepper.value->set_text(std::to_string(value));
    stepper.fewer->set_sensitive(lower < value);
    stepper.more->set_sensitive(value < upper);
  };
  applyStepper(min_, snapshot_.MinProviders, snapshot_.MinProvidersLowerBound,
               snapshot_.MinProvidersUpperBound);
  applyStepper(max_, snapshot_.MaxProviders, snapshot_.MaxProvidersLowerBound,
               snapshot_.MaxProvidersUpperBound);
  if (residential_) residential_->set_active(snapshot_.ResidentialOnly);
  if (uniqueIp_) uniqueIp_->set_active(snapshot_.UniqueIp);
  ApplyRowReasons();
  if (carrierValue_) {
    carrierValue_->set_text(snapshot_.CarrierId.empty()
                                ? Glib::ustring(T_("advanced_carrier_any", "Any"))
                                : Glib::ustring(SanitizeExternalDisplayText(snapshot_.CarrierName)));
  }
  if (backupValue_) {
    backupValue_->set_text(snapshot_.FixedIpBackup
                               ? Glib::ustring(PlaceName(*snapshot_.FixedIpBackup))
                               : Glib::ustring(T_("none", "None")));
  }
  if (excludedValue_) {
    // the count the row's chip shows; nothing while the list is empty
    std::string count;
    for (const urnet::AdvancedSummaryItem& item : snapshot_.Chips.value_or(urnet::AdvancedSummaryItemList{})) {
      if (item.kind == advanced::kKindExcludedLocations && item.count) {
        count = std::to_string(*item.count);
      }
    }
    excludedValue_->set_text(count);
  }
  if (nearbyLocations_) nearbyLocations_->set_active(snapshot_.UseNearbyLocations);
  if (postQuantum_) {
    postQuantum_->set_active(snapshot_.PostQuantumEncryption);
    postQuantumCard_->get_parent()->set_visible(snapshot_.PostQuantumEncryptionAvailable);
  }
  syncing_ = false;
}

void AdvancedSheet::OnExitTypeToggled(Gtk::Switch& source, bool residential) {
  if (syncing_) return;
  const bool on = source.get_active();
  // Pro unlocks turning one on; off is always the user's
  if (on && !(is_pro && is_pro())) {
    syncing_ = true;
    source.set_active(residential ? snapshot_.ResidentialOnly : snapshot_.UniqueIp);
    syncing_ = false;
    // Unique IP's gate is the unique_exit feature; residential's has none
    if (on_upgrade) on_upgrade(!residential);
    return;
  }
  host_.AdvancedPanelAction([residential, on](const urnet::AdvancedSettingsViewController& vc) {
    if (residential) {
      vc.setResidentialOnly(on);
    } else {
      vc.setUniqueIp(on);
    }
  });
}

void AdvancedSheet::ApplyRowReasons() {
  // which rows pick, and why one is greyed, are the sdk's (CarrierEnabled,
  // FixedIpBackupEnabled and their reasons): the note under a greyed row
  // says why, Unique IP's first
  const auto reasonText = [](const std::string& reason) -> Glib::ustring {
    if (reason == urnet::AdvancedRowReasonUniqueIp) {
      return T_("advanced_unused_with_unique_ip", "Not used while Unique IP is on.");
    }
    if (reason == urnet::AdvancedRowReasonFixedIpOff) {
      return T_("advanced_works_with_fixed_ip_on", "Works with Fixed IP on.");
    }
    return {};
  };
  if (carrierRow_) carrierRow_->set_sensitive(snapshot_.CarrierEnabled);
  if (carrierReason_) {
    const Glib::ustring text = reasonText(snapshot_.CarrierReason);
    carrierReason_->set_text(text);
    carrierReason_->set_visible(!snapshot_.CarrierEnabled && !text.empty());
  }
  // the backup row's one note: its reason while greyed, else what it is for
  if (backupRow_) backupRow_->set_sensitive(snapshot_.FixedIpBackupEnabled);
  if (backupNote_) {
    const Glib::ustring reason = reasonText(snapshot_.FixedIpBackupReason);
    backupNote_->set_text(!snapshot_.FixedIpBackupEnabled && !reason.empty()
                              ? reason
                              : Glib::ustring(T_("advanced_fixed_ip_backup_note",
                                                 "Used only if the fixed exit goes offline. Works with Fixed "
                                                 "IP on.")));
  }
  if (!snapshot_.CarrierEnabled && carrierPopover_ && carrierPopover_->get_visible()) {
    carrierPopover_->popdown();
  }
}

void AdvancedSheet::ApplyNewAddress() {
  if (!newAddress_) return;
  // whether it can be pressed, and why not, are the sdk's
  newAddress_->set_visible(snapshot_.UniqueIp);
  newAddressButton_->set_sensitive(snapshot_.NewAddressEnabled);
  const advanced::NewAddressNote note = advanced::NewAddressNoteFor(snapshot_.NewAddressNote);
  Glib::ustring text;
  switch (note) {
    case advanced::NewAddressNote::None:
      break;
    case advanced::NewAddressNote::NotConnected:
      text = T_("advanced_new_address_not_connected", "Works while you're connected to a location.");
      break;
    case advanced::NewAddressNote::Changing:
      text = T_("advanced_new_address_changing", "Changing address…");
      break;
    case advanced::NewAddressNote::Changed:
      text = T_("advanced_new_address_changed", "Address changed.");
      break;
    case advanced::NewAddressNote::RateLimited:
      text = T_("advanced_new_address_rate_limited",
                "You can get a new address once a minute and up to 60 times a day. Try again later.");
      break;
    case advanced::NewAddressNote::NoSupply:
      text = T_("advanced_new_address_no_supply",
                "No other unique IP is available in this location right now. This device keeps its "
                "current one.");
      break;
    case advanced::NewAddressNote::Unconfirmed:
      text = T_("advanced_new_address_unconfirmed", "We couldn't confirm that the address changed.");
      break;
    case advanced::NewAddressNote::Failed:
      text = T_("advanced_new_address_failed", "Couldn't change the address. Try again in a minute.");
      break;
  }
  newAddressNote_->set_text(text);
  // one color class at a time: the caption's own is the muted one
  if (advanced::NewAddressWasRefused(note)) {
    newAddressNote_->add_css_class("ur-advanced-warning");
  } else {
    newAddressNote_->remove_css_class("ur-advanced-warning");
  }
}

void AdvancedSheet::ApplyStatus() {
  if (!statusLine_) return;
  const advanced::StatusLine line = advanced::StatusLineFor(snapshot_.ExitFilterStatus);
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
    case advanced::StatusLine::NoLocationSupply:
      // not about the exit type: under the nearby locations switch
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
  if (nearbyStatus_) nearbyStatus_->set_visible(line == advanced::StatusLine::NoLocationSupply);
}

void AdvancedSheet::ApplySpeedCheck() {
  // the button the sdk says: Test, Stop testing while a test runs (which a
  // click then stops), or Test off with nothing to test
  speedTestStops_ = snapshot_.SpeedButton == urnet::ProviderSpeedButtonStop;
  testButton_->set_label(speedTestStops_
                             ? Glib::ustring(T_("advanced_speed_stop", "Stop testing"))
                             : Glib::ustring(T_("advanced_test_providers",
                                                "Test connected providers")));
  testButton_->set_sensitive(snapshot_.SpeedButton != urnet::ProviderSpeedButtonDisabled);
  // The rows in the sdk's order (a row for every connected provider, as soon
  // as the controller opens): each one the sdk still lists is kept and drawn
  // again in place, a new one goes in after the row before it, and one it no
  // longer lists leaves. Nothing is rebuilt, so a live change never moves a
  // row or the keyboard focus.
  const urnet::AdvancedSpeedRowList rows = snapshot_.SpeedRows.value_or(urnet::AdvancedSpeedRowList{});
  std::vector<SpeedRow> next;
  next.reserve(rows.size());
  Gtk::Widget* previous = nullptr;
  for (size_t index = 0; index < rows.size(); ++index) {
    const urnet::AdvancedSpeedRow& result = rows[index];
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
    ApplySpeedRow(row, result);
    previous = row.root;
    next.push_back(row);
  }
  for (const SpeedRow& gone : speedRowList_) {
    if (gone.root) speedRows_->remove(*gone.root);
  }
  speedRowList_ = std::move(next);
  // in place of the list while there is none, as the sdk has it: connect
  // first while not connected, and the providers still being found while
  // connected with no row yet
  Glib::ustring empty;
  if (!snapshot_.SpeedConnected) {
    empty = T_("advanced_speed_connect_first", "Connect to test your providers.");
  } else if (rows.empty()) {
    empty = T_("conn_finding_providers", "Finding providers…");
  }
  speedEmpty_->set_text(empty);
  speedEmpty_->set_visible(!empty.empty());
  speedRows_->set_visible(empty.empty());
  removeSlow_->set_sensitive(snapshot_.SpeedHasSlowProviders);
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
  auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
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
  row.queued->set_halign(Gtk::Align::CENTER);
  row.queued->set_valign(Gtk::Align::CENTER);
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
  // the dash: a provider the running test does not measure
  row.dash = Gtk::make_managed<Gtk::Label>(T_("adv_na", "—"));
  row.dash->add_css_class("dim-label");
  row.dash->set_hexpand(true);
  row.dash->set_halign(Gtk::Align::CENTER);
  row.dash->set_visible(false);
  kit::MarkDecorative(*row.dash);
  indicator->append(*row.dash);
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
  row.remove->set_visible(false);
  row.remove->signal_clicked().connect([this, clientId] { RemoveSpeedRow(clientId); });
  row.root->append(*row.remove);
  return row;
}

void AdvancedSheet::ApplySpeedRow(SpeedRow& row, const urnet::AdvancedSpeedRow& result) {
  // named as the sdk names it ("City, Region, Country"), or "Location unknown"
  const Glib::ustring name =
      result.Place.empty() ? Glib::ustring(T_("provider_location_unknown", "Location unknown"))
                           : Glib::ustring(SanitizeExternalDisplayText(result.Place));
  row.place->set_text(name);
  // the app's existing words and formatting, a dash with its unit kept for a
  // figure not in
  const std::string dash = T_("adv_na", "—");
  advanced::SpeedRowWords words;
  words.latency = Format(T_("dns_lookup_latency", "{} ms"), result.LatencyMillis);
  words.latencyNone = Format(T_("dns_lookup_latency", "{} ms"), dash);
  // the test could measure no more: the provider may be faster
  words.speed = result.SpeedAtLeast ? Format(T_("advanced_speed_at_least", "{} Mbps or more"), result.SpeedMbps)
                                    : Format(T_("provide_share_speed_mbps", "{} Mbps"), result.SpeedMbps);
  words.speedNone = Format(T_("provide_share_speed_mbps", "{} Mbps"), dash);
  words.dash = dash;
  words.latencyHeading = T_("advanced_latency", "Latency");
  words.speedHeading = T_("advanced_speed", "Speed");
  words.slow = T_("advanced_speed_slow", "Slow");
  words.noAnswer = T_("advanced_speed_no_answer", "No answer");
  words.notSupported = T_("advanced_speed_not_supported", "Speed test not supported");
  // the indicator the sdk says, and the word that names it
  const bool ring = result.Indicator == urnet::ProviderSpeedIndicatorRing;
  const bool spinner = result.Indicator == urnet::ProviderSpeedIndicatorSpinner;
  const std::string testing = result.State == urnet::ProviderSpeedStateTestingSpeed
                                  ? T_("advanced_speed_testing_speed", "Testing speed…")
                                  : T_("advanced_speed_testing_latency", "Testing latency…");
  advanced::SpeedRowFacts facts;
  facts.noAnswer = result.State == urnet::ProviderSpeedStateNoAnswer;
  facts.hasLatency = result.HasLatency;
  facts.hasSpeed = result.HasSpeed;
  facts.slow = result.Slow;
  facts.legacy = result.Legacy;
  if (ring) facts.stateWord = testing;
  if (spinner) facts.stateWord = T_("advanced_speed_waiting", "Waiting");
  // line 2, in the tone the sdk says, one class at a time: secondary, the
  // faint role never tested, the warning (danger) tone when it answered no
  // ping or was found slow
  row.metrics->set_text(advanced::SpeedMetricsLine(facts, words));
  const auto tone = [&row](const char* cssClass, bool on) {
    if (on) {
      row.metrics->add_css_class(cssClass);
    } else {
      row.metrics->remove_css_class(cssClass);
    }
  };
  tone("dim-label", result.Tone != urnet::ProviderSpeedToneFaint && result.Tone != urnet::ProviderSpeedToneWarning);
  tone("ur-label-faint", result.Tone == urnet::ProviderSpeedToneFaint);
  tone("ur-danger-text", result.Tone == urnet::ProviderSpeedToneWarning);
  // the indicator: the spinner, spinning only while it shows, the ring at the
  // sdk's progress, named by the testing word and the percent done, or the dash
  row.queued->set_visible(spinner);
  row.queued->set_spinning(spinner);
  if (ring) {
    row.ring->SetProgress(result.IndicatorProgress,
                          advanced::SpeedRingName(testing, result.IndicatorProgress));
  }
  row.ring->set_visible(ring);
  row.dash->set_visible(result.Indicator == urnet::ProviderSpeedIndicatorDash);
  // the remove icon where the sdk says it applies
  row.remove->set_visible(result.Removable && !row.clientId.empty());
  // the row reads the place, then its values or its state; the remove icon's
  // name says which provider it removes
  kit::SetAccessibleLabel(*row.root, advanced::SpeedRowName(name, facts, words));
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
  host_.AdvancedPanelAction([clientId](const urnet::AdvancedSettingsViewController& vc) {
    vc.removeProvider(clientId);
  });
}

void AdvancedSheet::OpenCarrierPicker() {
  // the carriers are the sdk's, asked for while the picker shows (at once,
  // and again with each move of the connect location), and no longer once it
  // closes (the popover's closed signal)
  host_.AdvancedPanelAction(
      [](const urnet::AdvancedSettingsViewController& vc) { vc.setCarriersWanted(true); });
  ShowCarriers();
  carrierPopover_->popup();
}

void AdvancedSheet::ShowCarriers() {
  RemoveAllChildren(*carrierList_);
  // Any first, then the carriers as the sdk lists them, most providers first
  const auto addRow = [this](const Glib::ustring& name, const Glib::ustring& caption,
                             const std::string& id, const std::string& carrierName) {
    auto* button = Gtk::make_managed<Gtk::Button>();
    button->add_css_class("flat");
    auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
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
      host_.AdvancedPanelAction([id, carrierName](const urnet::AdvancedSettingsViewController& vc) {
        vc.setCarrier(id, carrierName);
      });
    });
    carrierList_->append(*button);
  };
  addRow(T_("advanced_carrier_any", "Any"), {}, std::string(), std::string());
  // while they are asked for, and when the ask failed (with a way to ask again)
  if (snapshot_.CarriersLoading) {
    auto* loading = Gtk::make_managed<Gtk::Label>(T_("loading", "Loading..."));
    loading->add_css_class("dim-label");
    loading->set_margin(8);
    carrierList_->append(*loading);
    return;
  }
  if (snapshot_.CarriersFailed) {
    auto* failed = Gtk::make_managed<Gtk::Label>(T_("something_went_wrong", "Something went wrong."));
    failed->add_css_class("dim-label");
    failed->set_margin(8);
    carrierList_->append(*failed);
    auto* retry = Gtk::make_managed<Gtk::Button>(T_("try_again", "Try again"));
    retry->add_css_class("ur-advanced-link");
    retry->set_halign(Gtk::Align::START);
    retry->set_margin_start(8);
    retry->signal_clicked().connect([this] {
      host_.AdvancedPanelAction([](const urnet::AdvancedSettingsViewController& vc) { vc.reloadCarriers(); });
    });
    carrierList_->append(*retry);
    return;
  }
  for (const urnet::AdvancedCarrier& carrier : snapshot_.Carriers.value_or(urnet::AdvancedCarrierList{})) {
    const Glib::ustring caption = Format(TN_("provider_count", "{} provider", "{} providers",
                                             static_cast<unsigned long>(carrier.ProviderCount)),
                                         carrier.ProviderCount);
    addRow(SanitizeExternalDisplayText(carrier.Name), caption, carrier.CarrierId, carrier.Name);
  }
}

}  // namespace urnw
