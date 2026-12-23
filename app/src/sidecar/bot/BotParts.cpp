// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/BotParts.hpp"

#include <algorithm>
#include <utility>

#include <adwaita.h>

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "sidecar/KitRules.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int64_t kSecond = 1000;
constexpr int64_t kMinute = 60 * kSecond;
constexpr int64_t kHour = 60 * kMinute;

constexpr int kFieldEdge = 10;
// six lines of the field's text, and then it scrolls
constexpr int kFieldMaxHeight = 128;

constexpr const char* kBotCss = R"CSS(
.ur-bot-name { color: $blueText; }
.ur-bot-mark { color: $blueText; font-weight: 700; }
.ur-bot-person { font-weight: 500; }
.ur-bot-muted { color: $textMuted; }
.ur-bot-faint { color: $textFaint; }
.ur-bot-field:disabled, .ur-bot-field:disabled > text { color: $textMuted; filter: none; opacity: 1; }
.ur-bot-added { color: $green; }
.ur-bot-removed { color: $danger; }
.ur-bot-thread listview { padding: 4px 0 12px 0; }

button.ur-bot-pill {
  background: none; background-image: none; box-shadow: none;
  border: 1px solid $controlLine; border-radius: 999px;
  min-height: 30px; padding: 0 12px; color: $text;
  font-family: "PP Neue Montreal"; font-size: 9pt; font-weight: 400;
}
.ur-bot-narrow button.ur-bot-pill { padding: 0 8px; }
button.ur-bot-pill:hover { background-color: $liftHover; }
button.ur-bot-pill:active { background-color: $liftPress; }
button.ur-bot-pill:focus-visible { outline-offset: -2px; }
button.ur-bot-pill.warns { color: $amber; }

button.ur-bot-session, button.ur-bot-line {
  background: none; background-image: none; border: none; box-shadow: none; border-radius: 8px;
  min-height: 32px; padding: 0 8px; font-weight: 400;
}
button.ur-bot-session { margin-left: -8px; }
button.ur-bot-session:dir(rtl) { margin-left: 0; margin-right: -8px; }
/* its words stand in line with the cards around it, and its ground goes past them */
button.ur-bot-line { margin-left: -8px; margin-right: -8px; }
button.ur-bot-session:hover, button.ur-bot-line:hover { background-color: $liftHover; }
button.ur-bot-session:active, button.ur-bot-line:active { background-color: $liftPress; }

button.ur-bot-agent {
  background-image: none; background-color: $card; border: none; box-shadow: none;
  border-radius: 12px; min-height: 32px; padding: 8px 12px; font-weight: 400;
}
button.ur-bot-agent:hover { background-image: image($liftHover); }
button.ur-bot-agent:active { background-image: image($liftPress); }
.ur-bot-pane { border-left: 1px solid $hairline; }
.ur-bot-pane:dir(rtl) { border-left: none; border-right: 1px solid $hairline; }

button.ur-bot-newest {
  background-image: none; background-color: $raised; border: 1px solid $controlLine;
  border-radius: 999px; min-height: 34px; min-width: 34px; padding: 0; color: $text;
}
button.ur-bot-newest:hover { background-color: $card; }
.ur-bot-waiting { padding: 0 16px 12px 16px; }

/* a field of one line is as high as its line: the theme's scroll handle is higher */
.ur-sc-field scrollbar slider { min-height: 12px; }

calendar.ur-bot-day {
  background-color: $sheetCard; border: none; border-radius: 12px; padding: 8px; color: $text;
  font-family: "PP Neue Montreal"; font-size: 10.5pt;
}
calendar.ur-bot-day > header { border: none; }
calendar.ur-bot-day > grid > label.day-number:checked,
calendar.ur-bot-day > grid > label.day-number:selected {
  background-color: $blue; color: $onFill; border-radius: 8px;
}
spinbutton.ur-bot-time {
  background-color: $sheetCard; border-radius: 12px; color: $text;
  font-family: "PP Neue Montreal"; font-size: 10.5pt;
}
)CSS";

}  // namespace

void EnsureBotCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  // over the kit's own
  theme::AddStylesheet(kBotCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 4);
}

void OnHalfTyped(Gtk::TextView& field, std::function<void(bool typing)> changed) {
  using Changed = std::function<void(bool)>;
  g_signal_connect_data(
      field.gobj(), "preedit-changed",
      G_CALLBACK(+[](GtkTextView*, const char* typed, gpointer data) {
        (*static_cast<Changed*>(data))(typed && *typed);
      }),
      new Changed(std::move(changed)),
      [](gpointer data, GClosure*) { delete static_cast<Changed*>(data); }, GConnectFlags(0));
}

Gtk::Label* MakeWords(const Glib::ustring& text, const char* style, bool selectable) {
  auto* label = MakeParagraph(text);
  if (std::string(style) != "ur-sc-body") {
    label->remove_css_class("ur-sc-body");
    label->add_css_class(style);
  }
  label->set_selectable(selectable);
  label->set_focusable(false);
  return label;
}

Gtk::Label* MakeOutside(const std::string& text, const char* style) {
  return MakeWords(SanitizeExternalDisplayText(text), style, true);
}

void SetWords(Gtk::Label& label, const Glib::ustring& text) {
  if (label.get_text() != text) label.set_text(text);
}

Gtk::Label* MakeExact(const std::string& text) {
  auto* label = MakeOutside(text, "ur-sc-code");
  label->add_css_class("ur-sc-codeblock");
  label->set_wrap_mode(Pango::WrapMode::CHAR);
  return label;
}

// ---- actions ---------------------------------------------------------------------

ActionLine::ActionLine(ButtonKind lead, size_t inView) : lead_(lead), inView_(inView) {
  set_visible(false);
  ReleaseChildrenWith(*this);
}

ActionLine::~ActionLine() { ReleaseChildren(*this); }

void ActionLine::Run(size_t index) {
  if (index >= actions_.size()) return;
  // its own copy: what it does may set them anew
  if (const auto run = actions_[index].run) run();
}

void ActionLine::Set(std::vector<Action> actions, bool even) {
  const auto same = [](const Action& one, const Action& other) {
    return one.label == other.label && one.danger == other.danger;
  };
  const bool stay = std::exchange(even_, even) == even && actions.size() == actions_.size() &&
                    std::equal(actions.begin(), actions.end(), actions_.begin(), same);
  const std::vector<Action> before = std::exchange(actions_, std::move(actions));
  set_visible(!actions_.empty());
  const size_t shown = std::min(inView_, actions_.size());
  if (!stay) {
    for (Gtk::Button* button : buttons_) button->unparent();
    buttons_.clear();
    for (size_t i = 0; i < shown; ++i) {
      const Action act{actions_[i].label, [this, i] { Run(i); }, actions_[i].danger};
      auto* button = MakeButton(i == 0 || even_ ? lead_ : ButtonKind::Text, act);
      // words longer than the card take another line, and none is cut
      if (auto* label = dynamic_cast<Gtk::Label*>(button->get_child())) {
        label->set_wrap(true);
        label->set_justify(Gtk::Justification::CENTER);
      }
      button->insert_at_end(*this);
      buttons_.push_back(button);
    }
  }
  for (size_t i = 0; i < shown; ++i) buttons_[i]->set_sensitive(actions_[i].enabled);

  bool menuStays = stay;
  for (size_t i = shown; menuStays && i < actions_.size(); ++i) {
    menuStays = before[i].enabled == actions_[i].enabled;
  }
  if (menuStays) return;
  if (menu_) menu_->unparent();
  menu_ = nullptr;
  if (shown == actions_.size()) return;
  std::vector<Action> rest;
  for (size_t i = shown; i < actions_.size(); ++i) {
    rest.push_back(actions_[i]);
    rest.back().run = [this, i] { Run(i); };
  }
  menu_ = MakeMenuButton(rest);
  menu_->insert_at_end(*this);
}

Gtk::SizeRequestMode ActionLine::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

int ActionLine::Wrap(int width, bool place) const {
  constexpr Gtk::Orientation kAcross = Gtk::Orientation::HORIZONTAL;
  constexpr Gtk::Orientation kDown = Gtk::Orientation::VERTICAL;
  const bool rtl = get_direction() == Gtk::TextDirection::RTL;
  const int menuWide = menu_ ? MeasureOf(*menu_, kAcross, -1, true) : 0;
  const int room = std::max(0, width - (menu_ ? menuWide + kGapTight : 0));
  int beside = -kGapTight;
  for (const Gtk::Button* button : buttons_) {
    beside += MeasureOf(*button, kAcross, -1, true) + kGapTight;
  }
  const bool stacked = even_ && beside > room;
  int x = 0, y = 0, line = 0;
  for (Gtk::Button* button : buttons_) {
    const int least = MeasureOf(*button, kAcross, -1, false);
    const int wide =
        std::max(least, stacked ? room : std::min(MeasureOf(*button, kAcross, -1, true), room));
    const int high = MeasureOf(*button, kDown, wide, true);
    if (x > 0 && x + wide > room) {
      x = 0;
      y += line + kGapTight;
      line = 0;
    }
    if (place) {
      button->size_allocate(Gtk::Allocation(rtl ? width - x - wide : x, y, wide, high), -1);
    }
    x += wide + kGapTight;
    line = std::max(line, high);
  }
  if (!menu_) return y + line;
  const int menuHigh = MeasureOf(*menu_, kDown, -1, true);
  if (place) {
    menu_->size_allocate(Gtk::Allocation(rtl ? 0 : width - menuWide,
                                         y + std::max(0, line - menuHigh) / 2, menuWide, menuHigh),
                         -1);
  }
  return y + std::max(line, menuHigh);
}

void ActionLine::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum,
                               int& natural, int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  minimum = natural = 0;
  if (orientation == Gtk::Orientation::VERTICAL) {
    minimum = natural = Wrap(forSize < 0 ? G_MAXINT / 2 : forSize, false);
    return;
  }
  for (const Gtk::Button* button : buttons_) {
    minimum = std::max(minimum, MeasureOf(*button, orientation, -1, false));
    natural += MeasureOf(*button, orientation, -1, true) + kGapTight;
  }
  if (menu_) {
    const int wide = MeasureOf(*menu_, orientation, -1, true);
    minimum += wide + kGapTight;
    natural += wide + kGapTight;
  }
  natural = std::max(minimum, natural - kGapTight);
}

void ActionLine::size_allocate_vfunc(int width, int, int) { Wrap(width, true); }

// ---- something that waits on the person ------------------------------------------------

AttentionCard::AttentionCard(ButtonKind lead)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), actions_(lead) {
  add_css_class("ur-sc-attention");
  g_object_set(title_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  title_.add_css_class("ur-sc-body");
  title_.add_css_class("title");
  title_.set_xalign(0);
  title_.set_wrap(true);
  title_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  append(title_);
  text_ = MakeWords({}, "ur-sc-body", true);
  append(*text_);
  command_ = MakeExact({});
  append(*command_);
  append(actions_);
}

void AttentionCard::Show(const Glib::ustring& title, const Glib::ustring& text,
                         const std::string& command, std::vector<Action> actions, bool even) {
  SetWords(title_, title);
  SetWords(*text_, text);
  text_->set_visible(!text.empty());
  SetWords(*command_, SanitizeExternalDisplayText(command));
  command_->set_visible(!command.empty());
  actions_.Set(std::move(actions), even);
}

FailedLine::FailedLine() {
  add_css_class("ur-sc-error");
  set_xalign(0);
  set_wrap(true);
  set_visible(false);
}

void FailedLine::Show(const Glib::ustring& words) {
  if (get_text() == words) return;
  set_text(words);
  set_visible(!words.empty());
  Announce(*this, words);
}

Gtk::Widget* MakeFinding(const std::string& finding, const std::string& criterion,
                         const std::string& evidence) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  if (!finding.empty()) box->append(*MakeOutside(finding));
  const std::pair<Glib::ustring, const std::string*> lines[] = {
      {T_("delivery_review_criterion", "What was checked"), &criterion},
      {T_("delivery_review_evidence", "What it rests on"), &evidence},
  };
  for (const auto& [name, value] : lines) {
    if (value->empty()) continue;
    auto* part = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    auto* label = MakeWords(name, "ur-sc-detail");
    auto* words = MakeOutside(*value);
    gtk_accessible_update_relation(GTK_ACCESSIBLE(words->gobj()),
                                   GTK_ACCESSIBLE_RELATION_LABELLED_BY, label->gobj(),
                                   words->gobj(), nullptr, -1);
    part->append(*label);
    part->append(*words);
    box->append(*part);
  }
  return box;
}

// ---- a field for an answer -------------------------------------------------------

AnswerField::AnswerField(const Glib::ustring& name,
                         std::function<void(const std::string&)> onChange)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  text_.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
  text_.set_accepts_tab(false);
  text_.set_top_margin(kFieldEdge);
  text_.set_bottom_margin(kFieldEdge);
  text_.set_left_margin(12);
  text_.set_right_margin(12);
  text_.add_css_class("ur-sc-body");
  kit::SetAccessibleLabel(text_, name);
  text_.get_buffer()->signal_changed().connect([this, onChange = std::move(onChange)] {
    ShowHint();
    if (setting_) return;
    told_ = text_.get_buffer()->get_text();
    onChange(told_);
  });
  // a word half typed by an input method isn't in the buffer yet
  OnHalfTyped(text_, [this](bool typing) { hint_.set_visible(!typing && told_.empty()); });

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_propagate_natural_height(true);
  scroller->set_max_content_height(kFieldMaxHeight);
  scroller->set_child(text_);
  scroller->set_hexpand(true);

  hint_.set_text(name);
  hint_.add_css_class("ur-sc-body");
  hint_.add_css_class("ur-bot-muted");
  hint_.set_ellipsize(Pango::EllipsizeMode::END);
  hint_.set_halign(Gtk::Align::START);
  hint_.set_valign(Gtk::Align::START);
  hint_.set_margin_top(kFieldEdge);
  hint_.set_margin_start(12);
  hint_.set_margin_end(12);
  hint_.set_can_target(false);
  kit::MarkDecorative(hint_);  // the field is named by the same words

  auto* field = Gtk::make_managed<Gtk::Overlay>();
  field->set_child(*scroller);
  field->add_overlay(hint_);
  field->add_css_class("ur-sc-field");
  field->set_overflow(Gtk::Overflow::HIDDEN);
  append(*field);
}

void AnswerField::Set(const std::string& text) {
  if (text == told_) return;
  const std::string typed = text_.get_buffer()->get_text();
  told_ = text;
  // cleared, or restored: what is typed meanwhile is on its way to the controller
  if (typed == text || (!text.empty() && !typed.empty())) return;
  setting_ = true;
  text_.get_buffer()->set_text(text);
  setting_ = false;
  ShowHint();
}

void AnswerField::ShowHint() { hint_.set_visible(text_.get_buffer()->get_char_count() == 0); }

// ---- the column ------------------------------------------------------------------------

Gtk::Widget* InColumn(Gtk::Widget& content) {
  constexpr int kColumnWidth = 720;
  constexpr int kColumnEdge = 16;
  content.set_margin_start(kColumnEdge);
  content.set_margin_end(kColumnEdge);
  auto* clamp = ADW_CLAMP(adw_clamp_new());
  adw_clamp_set_maximum_size(clamp, kColumnWidth);
  adw_clamp_set_tightening_threshold(clamp, kColumnWidth);
  adw_clamp_set_child(clamp, content.gobj());
  return Glib::wrap(GTK_WIDGET(clamp));
}

// ---- how large the page is -------------------------------------------------------------

SizeWatch::SizeWatch(Gtk::Widget& child) : child_(child) {
  set_expand(true);
  child.insert_at_end(*this);
  ReleaseChildrenWith(*this);
}

SizeWatch::~SizeWatch() {
  telling_.disconnect();
  ReleaseChildren(*this);
}

Gtk::SizeRequestMode SizeWatch::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void SizeWatch::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                              int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  minimum = MeasureOf(child_, orientation, forSize, false);
  natural = MeasureOf(child_, orientation, forSize, true);
}

void SizeWatch::size_allocate_vfunc(int width, int height, int) {
  child_.size_allocate(Gtk::Allocation(0, 0, width, height), -1);
  if (width == width_ && height == height_) return;
  width_ = width;
  height_ = height;
  if (telling_.connected()) return;
  // nothing may ask for another layout while this one is made
  telling_ = Glib::signal_idle().connect(
      [this] {
        if (onSize) onSize();
        return false;
      },
      Glib::PRIORITY_HIGH_IDLE + 15);
}

// ---- words -----------------------------------------------------------------------

std::string WaitText(int64_t millis) {
  if (millis < kMinute) {
    return Format(T_("bot_run_duration", "{} s"), std::max<int64_t>(0, millis) / kSecond);
  }
  if (millis < kHour) {
    return Format(T_("provider_connected_duration_minutes", "{}m"), millis / kMinute);
  }
  return Format(T_("provider_connected_duration_hours", "{0}h {1}m"), millis / kHour,
                millis % kHour / kMinute);
}

std::string ClockText(int64_t atMillis) {
  if (atMillis <= 0) return {};
  const std::string whole = LocalDateTime(atMillis / kSecond);
  if (LocalDate(atMillis / kSecond) != LocalDate(g_get_real_time() / G_USEC_PER_SEC)) return whole;
  GDateTime* moment = g_date_time_new_from_unix_local(atMillis / kSecond);
  if (!moment) return whole;
  gchar* text = g_date_time_format(moment, "%R");
  g_date_time_unref(moment);
  const std::string time = text ? text : "";
  g_free(text);
  return time;
}

std::string CountText(int64_t count) {
  gchar* text = g_strdup_printf("%'" G_GINT64_FORMAT, count);
  const std::string grouped = text;
  g_free(text);
  return grouped;
}

std::string PercentText(int64_t percent) {
  return Format(T_("bot_run_context_percent", "{}%"), percent);
}

}  // namespace urnw::sidecar::bot
