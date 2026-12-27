// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunHead.hpp"

#include <algorithm>
#include <utility>

#include <adwaita.h>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/SectionTabs.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr Gtk::Orientation kAcross = Gtk::Orientation::HORIZONTAL;
constexpr int kGap = 8;

}  // namespace

// ---- a width at most --------------------------------------------------------------------

AtMost::AtMost(Gtk::Widget& child) : child_(child) {
  child.insert_at_end(*this);
  ReleaseChildrenWith(*this);
}

AtMost::~AtMost() { ReleaseChildren(*this); }

void AtMost::SetLimit(int width) {
  if (limit_ == width) return;
  limit_ = width;
  queue_resize();
}

Gtk::SizeRequestMode AtMost::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::CONSTANT_SIZE;
}

void AtMost::measure_vfunc(Gtk::Orientation orientation, int, int& minimum, int& natural,
                           int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  natural = MeasureOf(child_, orientation, -1, true);
  minimum = MeasureOf(child_, orientation, -1, false);
  if (orientation != kAcross || limit_ <= 0) return;
  // whole up to there: a line that scrolls gives what is asked
  minimum = natural = std::max(minimum, std::min(natural, limit_));
}

void AtMost::size_allocate_vfunc(int width, int height, int) {
  child_.size_allocate(Gtk::Allocation(0, 0, width, height), -1);
}

// ---- the line in the bar ------------------------------------------------------------------

HeadLine::HeadLine(Gtk::Widget& start) : start_(start) {
  set_hexpand(true);
  start.insert_at_end(*this);
  ReleaseChildrenWith(*this);
}

HeadLine::~HeadLine() { ReleaseChildren(*this); }

void HeadLine::SetRest(Gtk::Widget* rest) {
  if (rest_ == rest) return;
  if (rest_) rest_->unparent();
  rest_ = rest;
  if (rest) rest->insert_at_end(*this);
  queue_resize();
}

Gtk::SizeRequestMode HeadLine::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::CONSTANT_SIZE;
}

int HeadLine::StartWidth(int width) const {
  const int wanted = std::min(MeasureOf(start_, kAcross, -1, true), width);
  if (!rest_) return wanted;
  return std::max(MeasureOf(start_, kAcross, -1, false), std::min(wanted, width / 3));
}

void HeadLine::measure_vfunc(Gtk::Orientation orientation, int, int& minimum, int& natural,
                             int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  minimum = MeasureOf(start_, orientation, -1, false);
  natural = MeasureOf(start_, orientation, -1, true);
  if (!rest_) return;
  const int restLeast = MeasureOf(*rest_, orientation, -1, false);
  const int rest = MeasureOf(*rest_, orientation, -1, true);
  if (orientation == kAcross) {
    minimum += kGap + restLeast;
    natural += kGap + rest;
  } else {
    minimum = std::max(minimum, restLeast);
    natural = std::max(natural, rest);
  }
}

void HeadLine::size_allocate_vfunc(int width, int height, int) {
  const bool rtl = get_direction() == Gtk::TextDirection::RTL;
  const int start = StartWidth(width);
  const auto place = [&](Gtk::Widget& widget, int x, int wide) {
    const int high =
        std::min(height, std::max(MeasureOf(widget, Gtk::Orientation::VERTICAL, -1, false),
                                  MeasureOf(widget, Gtk::Orientation::VERTICAL, -1, true)));
    widget.size_allocate(
        Gtk::Allocation(rtl ? width - x - wide : x, (height - high) / 2, wide, high), -1);
  };
  place(start_, 0, start);
  if (rest_) place(*rest_, start + kGap, std::max(0, width - start - kGap));
}

// ---- the head -----------------------------------------------------------------------------

RunHead::RunHead(HeadRoutes routes) {
  name_.add_css_class("ur-sc-title");
  name_.set_ellipsize(Pango::EllipsizeMode::END);
  name_.set_xalign(0);
  share_.add_css_class("ur-sc-detail");
  auto* down = Gtk::make_managed<Gtk::Image>();
  down->set_from_icon_name("pan-down-symbolic");
  down->add_css_class("ur-sc-chevron");
  kit::MarkDecorative(*down);
  sessionBox_.append(name_);
  sessionBox_.append(share_);
  sessionBox_.append(*down);
  session_.set_child(sessionBox_);
  session_.add_css_class("ur-bot-session");
  session_.set_tooltip_text(T_("bot_sessions_title", "Sessions"));
  session_.signal_clicked().connect([open = routes.sessions] {
    if (open) open();
  });

  harness_ = MakePill(routes.harnesses, true);
  model_ = MakePill(routes.models, true);
  plan_ = MakePill(routes.plans, false);
  agents_ = MakePill(routes.agents, false);
  balance_ = MakePill(routes.balance, false);
  leftOpen_ = MakePill(routes.leftOpen, false);
  kept_ = MakePill(routes.kept, false);
  scroller_.set_policy(Gtk::PolicyType::EXTERNAL, Gtk::PolicyType::NEVER);
  scroller_.set_propagate_natural_width(true);
  scroller_.set_propagate_natural_height(true);
  scroller_.set_hexpand(true);
  // all as high as the tallest one's words: an Arabic word is taller than a model's name
  pills_.set_valign(Gtk::Align::CENTER);
  scroller_.set_child(pills_);
  scroller_.add_css_class("ur-bot-pills");
  // as wide as the words need, and the row scrolls
  if (auto* port = dynamic_cast<Gtk::Viewport*>(scroller_.get_child())) {
    port->set_hscroll_policy(Gtk::Scrollable::Policy::NATURAL);
  }
  // a wheel turns up and down
  auto wheel = Gtk::EventControllerScroll::create();
  wheel->set_flags(Gtk::EventControllerScroll::Flags::VERTICAL);
  wheel->signal_scroll().connect(
      [this](double, double dy) {
        const auto place = scroller_.get_hadjustment();
        if (place->get_upper() <= place->get_page_size()) return false;
        const bool rtl = pills_.get_direction() == Gtk::TextDirection::RTL;
        place->set_value(place->get_value() + (rtl ? -dy : dy) * place->get_step_increment());
        return true;
      },
      false);
  scroller_.add_controller(wheel);
  scroller_.get_hadjustment()->signal_changed().connect([this] { Narrow(); });
  under_.append(scroller_);
  Show(nullptr, {});
}

RunHead::~RunHead() { narrowing_.disconnect(); }

RunHead::Pill RunHead::MakePill(std::function<void()> open, bool name) {
  Pill pill;
  pill.words = Gtk::make_managed<Gtk::Label>();
  auto* line = Gtk::make_managed<Gtk::Box>(kAcross, 4);
  pill.mark = MakeSectionIcon(Section::Bot, 16);
  pill.mark->set_visible(false);
  line->append(*pill.mark);
  line->append(*pill.words);
  pill.button = Gtk::make_managed<Gtk::Button>();
  pill.button->set_child(*line);
  pill.button->add_css_class("ur-bot-pill");
  pill.button->signal_clicked().connect([open = std::move(open)] {
    if (open) open();
  });
  if (name) {
    pill.words->set_ellipsize(Pango::EllipsizeMode::END);
    pill.limit = Gtk::make_managed<AtMost>(*pill.button);
    pills_.append(*pill.limit);
  } else {
    pills_.append(*pill.button);
  }
  return pill;
}

void RunHead::SetPill(Pill& pill, const Glib::ustring& words, const Glib::ustring& spoken,
                      bool warns) {
  Gtk::Widget& whole = pill.limit ? static_cast<Gtk::Widget&>(*pill.limit) : *pill.button;
  whole.set_visible(!words.empty());
  SetWords(*pill.words, words);
  const Glib::ustring name = spoken.empty() ? words : spoken;
  pill.button->set_tooltip_text(name);
  kit::SetAccessibleLabel(*pill.button, name);
  if (warns) {
    pill.button->add_css_class("warns");
  } else {
    pill.button->remove_css_class("warns");
  }
}

// It fades where it goes on, and with high contrast its edge cuts it.
void RunHead::ShowFade() {
  if (adw_style_manager_get_high_contrast(adw_style_manager_get_default())) {
    scroller_.remove_css_class("fades");
  } else {
    scroller_.add_css_class("fades");
  }
}

// Only a name wider than half of the row is cut.
void RunHead::Narrow() {
  if (narrowing_.connected()) return;
  // the row is being laid out as it says so
  narrowing_ = Glib::signal_idle().connect(
      [this] {
        const int half = static_cast<int>(scroller_.get_hadjustment()->get_page_size()) / 2;
        for (Pill* pill : {&harness_, &model_}) {
          if (half > 0) pill->limit->SetLimit(half);
        }
        ShowOpen();
        ShowFade();
        return false;
      },
      Glib::PRIORITY_HIGH_IDLE + 15);
}

void RunHead::Show(const urnet::SidecarBotRunSnapshot* snapshot, const LeftOpenFact& leftOpen) {
  const auto* session = snapshot && snapshot->session ? &*snapshot->session : nullptr;
  const std::string name = session ? SanitizeExternalDisplayText(session->name) : "";
  SetWords(name_, name.empty() ? T_("bot_run_new_session", "New session") : name);
  const bool measured = session && session->context_window > 0;
  share_.set_visible(measured);
  if (measured) {
    SetWords(share_, PercentText(session->context_percent));
    if (session->context_near_full) {
      share_.remove_css_class("ur-sc-detail");
      share_.add_css_class("ur-sc-warned");
    } else {
      share_.remove_css_class("ur-sc-warned");
      share_.add_css_class("ur-sc-detail");
    }
  }

  SetPill(harness_, T_("bot_run_this_device", "This device"));
  const auto* model = snapshot && snapshot->model ? &*snapshot->model : nullptr;
  if (model && !model->short_name.empty()) {
    SetPill(model_, SanitizeExternalDisplayText(model->short_name),
            JoinFacts({SanitizeExternalDisplayText(model->name), ModelPickSeenWords(model->seen)}));
  } else {
    SetPill(model_, T_("models_title", "Models"));
  }
  // a plan of the person's own answers, and what is used counts there
  SetPill(plan_, model && !model->plan_name.empty()
                     ? Format(T_("plans_using", "Using {} plan"),
                              InSentence(SanitizeExternalDisplayText(model->plan_name)))
                     : std::string());
  counted_ = snapshot && snapshot->has_agent_count;
  agentCount_ = counted_ ? snapshot->agent_count : 0;
  agentsWait_ = snapshot && snapshot->agents_wait;
  ShowAgents();
  SetPill(balance_, snapshot && snapshot->has_balance
                        ? MoneyText(snapshot->balance_nano_usd, Money::Balance)
                        : "");
  open_ = leftOpen;
  SetPill(kept_, open_.kept);
  ShowOpen();
}

bool RunHead::PartsFit() const {
  const int room = static_cast<int>(scroller_.get_hadjustment()->get_page_size());
  int wide = MeasureOf(pills_, kAcross, -1, true);
  for (const Pill* pill : {&harness_, &model_}) {
    // as wide as its whole name
    wide += MeasureOf(*pill->button, kAcross, -1, true);
    wide -= MeasureOf(*pill->limit, kAcross, -1, true);
  }
  int parts = 0;
  int high = 0;
  leftOpen_.words->create_pango_layout(open_.parts)->get_pixel_size(parts, high);
  wide += parts + 1 - MeasureOf(*leftOpen_.words, kAcross, -1, true);
  return wide <= room;
}

void RunHead::ShowOpen() {
  // a screen reader hears the parts in both
  const auto set = [this] {
    SetPill(leftOpen_, partsShown_ ? open_.parts : open_.count, open_.parts, open_.amber);
  };
  set();
  if (open_.parts.empty() || partsShown_ == PartsFit()) return;
  partsShown_ = !partsShown_;
  set();
}

// A number alone says nothing: it has its word where there is room, and the Bot's own
// mark where there isn't.
void RunHead::ShowAgents() {
  agents_.mark->set_visible(counted_ && !wide_);
  if (!counted_) {
    SetPill(agents_, T_("bot_feed_title", "Active sessions"));
    return;
  }
  const std::string words = wide_ ? Format(TN_("bot_harnesses_sessions", "{} session",
                                               "{} sessions",
                                               static_cast<unsigned long>(agentCount_)),
                                           agentCount_)
                                  : CountText(agentCount_);
  SetPill(agents_, words,
          Format(agentsWait_
                     ? T_("bot_run_agents_waiting", "Active sessions: {}. One is waiting for you.")
                     : T_("bot_run_agents_active",
                          "Active sessions: {}"),
                 agentCount_),
          agentsWait_);
}

void RunHead::SetForm(bool wide, bool low) {
  if (wide_ != wide) {
    wide_ = wide;
    pills_.set_spacing(wide ? 8 : 4);
    if (wide) {
      pills_.remove_css_class("ur-bot-narrow");
    } else {
      pills_.add_css_class("ur-bot-narrow");
    }
    ShowAgents();
    ShowOpen();
  }
  if (low_ == low) return;
  low_ = low;
  if (low) {
    under_.remove(scroller_);
    line_.SetRest(&scroller_);
  } else {
    line_.SetRest(nullptr);
    under_.append(scroller_);
  }
}

}  // namespace urnw::sidecar::bot
