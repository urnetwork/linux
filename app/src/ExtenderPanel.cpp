// SPDX-License-Identifier: MPL-2.0
#include "ExtenderPanel.hpp"

#include <algorithm>
#include <vector>

#include <glib.h>

#include "ExtenderRingGeometry.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"

namespace urnw {
namespace {

// The active-extender rings: one text line tall, Windows' 12px ring with a 4px
// gap, so a row of them sits beside the count without changing the row height.
constexpr int kRingDiameter = 12;
constexpr int kRingGap = 4;
// An extender whose color the SDK did not fill in still rings, muted rather
// than painted a hue this app invented: the ring count must match the number
// of live extenders whatever the status carried.
constexpr Rgba kRingFallback = kUrTextMuted;

// The state's label, through the store. Written out per case rather than
// looked up from the pure header's key id so the three literals stay greppable
// here, the way the status row's column labels are.
const char* StateLabel(extender::GossipState state) {
  switch (state) {
    case extender::GossipState::Connected: return T_("connected", "Connected");
    case extender::GossipState::Connecting: return T_("gossip_connecting", "Connecting");
    case extender::GossipState::Disconnected: return T_("disconnected", "Disconnected");
  }
  return "";
}

// The connect status line's own triple (ConnectPage's status dots), so a dot
// means the same thing everywhere on the page, as on Windows.
Rgba ColorForDot(extender::StatusDot dot) {
  switch (dot) {
    case extender::StatusDot::Green: return kUrGreen;
    case extender::StatusDot::Yellow: return kUrYellow;
    case extender::StatusDot::Red: return kUrCoral;
  }
  return kUrCoral;
}

// One HOLLOW ring: the canvas's ring stroke, at this row's size, in the
// extender's own color. Hollow is the point -- a filled dot here would read as
// a provider, which is what the connect canvas draws.
Gtk::DrawingArea* MakeRing(const std::string& colorHex) {
  auto* ring = Gtk::make_managed<Gtk::DrawingArea>();
  ring->set_content_width(kRingDiameter);
  ring->set_content_height(kRingDiameter);
  ring->set_valign(Gtk::Align::CENTER);
  const Rgba color = ParseHexColor(colorHex, kRingFallback);
  ring->set_draw_func([color](const Cairo::RefPtr<Cairo::Context>& cr, int w, int h) {
    const double stroke = extender::kRingStroke;
    const double radius = std::min(w, h) / 2.0 - stroke / 2.0;
    if (radius <= 0) return;
    cr->set_source_rgba(color.r, color.g, color.b, color.a);
    cr->set_line_width(stroke);
    cr->arc(w / 2.0, h / 2.0, radius, 0, 2 * G_PI);
    cr->stroke();
  });
  kit::MarkDecorative(*ring);
  return ring;
}

}  // namespace

ExtenderPanel::ExtenderPanel() : Gtk::Box(Gtk::Orientation::VERTICAL, 6) {
  EnsureDrawerCss();
  BuildUi();
}

void ExtenderPanel::BuildUi() {
  // Windows' sizes and tones: an 11px muted title over 12px muted figures, the
  // event rate 11px faint
  auto* title = Gtk::make_managed<Gtk::Label>(T_("extenders", "Extenders"));
  title->add_css_class("dim-label");
  title->add_css_class("ur-caption-11");
  title->set_xalign(0);
  append(*title);

  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);

  // the rings wrap rather than push the figures off the pane
  rings_ = Gtk::make_managed<WrapRow>(kRingGap, kRingGap);
  line->append(*rings_);

  count_ = Gtk::make_managed<Gtk::Label>();
  count_->add_css_class("ur-caption-12");
  count_->set_xalign(0);
  line->append(*count_);

  // the gossip group sits hard right
  auto* gossip = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 6);
  gossip->set_hexpand(true);
  gossip->set_halign(Gtk::Align::END);
  dot_ = Gtk::make_managed<Gtk::Label>("●");
  kit::MarkDecorative(*dot_);  // the state label beside it says the same word
  gossip->append(*dot_);
  state_ = Gtk::make_managed<Gtk::Label>();
  state_->add_css_class("dim-label");
  state_->add_css_class("ur-caption-12");
  gossip->append(*state_);
  events_ = Gtk::make_managed<Gtk::Label>();
  events_->add_css_class("ur-label-faint");
  events_->add_css_class("ur-caption-11");
  gossip->append(*events_);
  line->append(*gossip);

  append(*line);

  // The always use extenders switch (sdk EXTENDER-ALWAYS.md) under the rows:
  // the label over its help line and the switch at the end, as the connect
  // options' switch rows are. Unlike the rows above, the switch is pressable.
  auto* always = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  always->set_margin_top(4);
  auto* alwaysText = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 1);
  alwaysText->set_hexpand(true);
  alwaysText->set_valign(Gtk::Align::CENTER);
  auto* alwaysTitle =
      Gtk::make_managed<Gtk::Label>(T_("always_use_extenders", "Always use extenders"));
  alwaysTitle->add_css_class("ur-row-title");
  alwaysTitle->set_xalign(0);
  alwaysText->append(*alwaysTitle);
  auto* alwaysHelp = Gtk::make_managed<Gtk::Label>(
      T_("always_use_extenders_help", "Connect only through extenders, never directly."));
  alwaysHelp->add_css_class("ur-row-note");
  alwaysHelp->set_xalign(0);
  alwaysHelp->set_wrap(true);
  alwaysText->append(*alwaysHelp);
  always->append(*alwaysText);
  alwaysSwitch_ = Gtk::make_managed<Gtk::Switch>();
  alwaysSwitch_->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*alwaysSwitch_, T_("always_use_extenders", "Always use extenders"));
  // the help line is the switch's description, as the Extender switch's state
  // is its own
  Glib::Value<Glib::ustring> description;
  description.init(Glib::Value<Glib::ustring>::value_type());
  description.set(T_("always_use_extenders_help", "Connect only through extenders, never directly."));
  alwaysSwitch_->update_property(Gtk::Accessible::Property::DESCRIPTION, description);
  alwaysSwitch_->property_active().signal_changed().connect(
      [this] { OnAlwaysUseExtendersToggled(); });
  always->append(*alwaysSwitch_);
  append(*always);

  // While the switch is on and no extender answers, nothing connects: the line
  // says why, in the coral of a disconnected gossip network.
  unreachable_ = Gtk::make_managed<Gtk::Label>(T_("no_extender_reachable", "No extender reachable"));
  unreachable_->add_css_class("ur-error-text");
  unreachable_->set_xalign(0);
  unreachable_->set_wrap(true);
  unreachable_->set_visible(false);
  append(*unreachable_);

  Render();
}

void ExtenderPanel::SetStatus(const std::optional<urnet::ExtenderStatus>& status) {
  std::vector<extender::Entry> entries;
  if (status && status->Extenders) {
    entries.reserve(status->Extenders->size());
    for (const auto& info : *status->Extenders) {
      entries.push_back(extender::Entry{info.Ip, info.ColorHex, info.InUse});
    }
  }
  const extender::Panel panel =
      extender::PanelFor(entries, status ? status->ActiveCount : 0,
                         status ? status->ReserveCount : 0,
                         status ? status->GossipState : std::string(),
                         status ? status->EventCountLastMinute : 0,
                         status && status->NoExtenderReachable);
  // every status, even one the rows would not redraw for, can agree with what
  // the switch holds
  const extender::AlwaysUseExtendersToggle toggle =
      alwaysUseExtenders_.WithStatus(status && status->AlwaysUseExtenders);
  const bool toggleChanged = toggle != alwaysUseExtenders_;
  alwaysUseExtenders_ = toggle;
  if (rendered_ && panel == panel_) {  // a push that changes nothing touches nothing
    if (toggleChanged) ApplyAlwaysUseExtenders();
    return;
  }
  panel_ = panel;
  Render();
}

void ExtenderPanel::SeedAlwaysUseExtenders(const std::optional<bool>& deviceValue) {
  alwaysUseExtenders_ = alwaysUseExtenders_.Seeded(deviceValue);
  ApplyAlwaysUseExtenders();
}

void ExtenderPanel::OnAlwaysUseExtendersToggled() {
  if (applyingAlwaysUseExtenders_) return;
  const bool on = alwaysSwitch_->get_active();
  alwaysUseExtenders_ = alwaysUseExtenders_.Tapped(on);
  ApplyAlwaysUseExtenders();
  if (on_always_use_extenders_toggled) on_always_use_extenders_toggled(on);
}

void ExtenderPanel::ApplyAlwaysUseExtenders() {
  if (alwaysSwitch_->get_active() != alwaysUseExtenders_.on) {
    applyingAlwaysUseExtenders_ = true;
    alwaysSwitch_->set_active(alwaysUseExtenders_.on);
    applyingAlwaysUseExtenders_ = false;
  }
  alwaysSwitch_->set_sensitive(alwaysUseExtenders_.enabled);
  unreachable_->set_visible(alwaysUseExtenders_.NoExtenderReachableShown(panel_.noExtenderReachable));
}

void ExtenderPanel::Render() {
  rendered_ = true;
  rings_->Clear();
  for (const auto& colorHex : panel_.ringColorHexes) rings_->Append(*MakeRing(colorHex));
  // an empty strip collapses so the count sits where the rings would start
  rings_->set_visible(!panel_.ringColorHexes.empty());

  count_->set_text(Format(T_("extenders_active_of_reserve", "{0} of {1}"), panel_.active,
                          panel_.reserve));
  // faint rather than muted when nothing is usable, so "0 of 0" does not read
  // as a figure to act on
  count_->remove_css_class(panel_.countFaint() ? "dim-label" : "ur-label-faint");
  count_->add_css_class(panel_.countFaint() ? "ur-label-faint" : "dim-label");
  dot_->set_markup("<span foreground='" + HexForMarkup(ColorForDot(panel_.dot())) + "'>●</span>");
  state_->set_text(StateLabel(panel_.gossip));
  events_->set_text(Format(TN_("gossip_events_per_minute", "{} event/min", "{} events/min",
                               static_cast<unsigned long>(panel_.eventsPerMinute)),
                           panel_.eventsPerMinute));

  // "Extenders: 2 of 9. Active extenders 2. Gossip network: Connected,
  // 4 events/min" -- the numbers are the whole reading, and the rings say
  // nothing on their own.
  std::string label = T_("extenders", "Extenders");
  label += ": ";
  label += count_->get_text().raw();
  label += ". ";
  label += T_("active_extenders", "Active extenders");
  label += " ";
  label += std::to_string(panel_.ringColorHexes.size() + static_cast<size_t>(panel_.hiddenRings));
  label += ". ";
  label += T_("gossip_network", "Gossip network");
  label += ": ";
  label += state_->get_text().raw();
  label += ", ";
  label += events_->get_text().raw();
  kit::SetAccessibleLabel(*this, label);
  ApplyAlwaysUseExtenders();
}

}  // namespace urnw
