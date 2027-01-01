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
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/MoreBelow.hpp"
#include "sidecar/Screen.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int64_t kSecond = 1000;
constexpr int64_t kMinute = 60 * kSecond;
constexpr int64_t kHour = 60 * kMinute;

constexpr int kFieldEdge = 12;
// six lines of the field's text, and then it scrolls
constexpr int kFieldMaxHeight = 128;

constexpr const char* kBotCss = R"CSS(
.ur-bot-name { color: $blueText; }
.ur-bot-mark { color: $blueText; font-weight: 600; }
.ur-bot-person { color: $text; }
.ur-bot-muted { color: $textMuted; }
.ur-bot-faint { color: $textFaint; }
.ur-bot-field:disabled, .ur-bot-field:disabled > text { color: $textMuted; filter: none; opacity: 1; }
.ur-bot-added { color: $green; }
.ur-bot-removed { color: $danger; }
/* a row whose second line says what went wrong */
.ur-bot-failed .ur-sc-detail { color: $danger; }
.ur-bot-thread listview { padding: 4px 0 12px 0; }
/* a line of either may be all there is room for */
.ur-bot-thread scrollbar slider, .ur-bot-gives scrollbar slider { min-height: 12px; }
.ur-bot-gives:focus-visible { outline: 2px solid $blue; outline-offset: 2px; border-radius: 8px; }

/* the row goes on where it fades */
.ur-bot-pills.fades undershoot.left { background: linear-gradient(to right, $page, alpha($page, 0) 24px); }
.ur-bot-pills.fades undershoot.right { background: linear-gradient(to left, $page, alpha($page, 0) 24px); }
.ur-sc-bar .ur-bot-pills.fades undershoot.left { background: linear-gradient(to right, $rail, alpha($rail, 0) 24px); }
.ur-sc-bar .ur-bot-pills.fades undershoot.right { background: linear-gradient(to left, $rail, alpha($rail, 0) 24px); }

button.ur-bot-pill {
  background: none; background-image: none; box-shadow: none;
  border: 1px solid $controlLine; border-radius: 999px;
  min-height: 30px; padding: 0 11px; color: $text;
  font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; font-weight: 400;
}
.ur-bot-narrow button.ur-bot-pill { padding: 0 7px; }
button.ur-bot-pill:hover { background-color: $hoverVeil; }
button.ur-bot-pill:active { background-color: $pressVeil; }
button.ur-bot-pill:focus-visible { outline-offset: -2px; }
button.ur-bot-pill.warns { color: $amber; }

button.ur-bot-session, button.ur-bot-line {
  background: none; background-image: none; border: none; box-shadow: none; border-radius: 8px;
  min-height: 32px; padding: 0 8px; font-weight: 400;
}
/* a file on a card: its words stand in line with the rows around it */
button.ur-bot-filecard {
  background-image: none; border-radius: 8px; margin: -4px -8px; padding: 4px 8px; font-weight: 400;
}
button.ur-bot-session { margin-left: -8px; }
button.ur-bot-session:dir(rtl) { margin-left: 0; margin-right: -8px; }
/* its words stand in line with the cards around it, and its ground goes past them */
button.ur-bot-line { margin-left: -8px; margin-right: -8px; }
button.ur-bot-session:hover, button.ur-bot-line:hover { background-color: $hoverVeil; }
button.ur-bot-session:active, button.ur-bot-line:active { background-color: $pressVeil; }

/* one name of a line of names, which opens what it says of itself */
button.ur-bot-name-button {
  background: none; background-image: none; border: none; box-shadow: none; border-radius: 8px;
  min-height: 32px; padding: 0 4px; margin: 0 -4px; font-weight: 400;
}
/* a pill that a press tells more of */
.ur-bot-told > button {
  background: none; background-image: none; border: none; box-shadow: none; border-radius: 999px;
  min-height: 0; min-width: 0; padding: 0;
}
.ur-bot-told > button:hover { background-color: $hoverVeil; }
/* a message's own menu: quiet until the message is under the pointer, and no line higher */
.ur-bot-more { opacity: .6; margin: -4px 0 -8px 0; }
.ur-bot-more.ur-sc-iconbutton > button { min-height: 32px; min-width: 32px; }
.ur-bot-row:hover .ur-bot-more, .ur-bot-more:focus-within { opacity: 1; }
button.ur-bot-name-button:hover { background-color: $hoverVeil; }
button.ur-bot-name-button:active { background-color: $pressVeil; }

button.ur-bot-agent {
  background-image: none; background-color: $card; border: none; box-shadow: none;
  border-radius: 12px; min-height: 32px; padding: 8px 12px; font-weight: 400;
}
button.ur-bot-agent:hover { background-image: image($hoverVeil); }
button.ur-bot-agent:active { background-image: image($pressVeil); }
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
  background-color: $card; border: none; border-radius: 12px; padding: 8px; color: $text;
  font-family: "PP Neue Montreal"; font-size: 10.5pt;
}
/* seven columns in a narrow window: its text grows to one and a half times and no further.
   These are for a text size over 1.5 and over 2 alone, where they are 16 and 14 px at least */
calendar.ur-bot-day.large { font-size: 7.9pt; }
calendar.ur-bot-day.larger { font-size: 5.25pt; }
calendar.ur-bot-day > header { border: none; }
calendar.ur-bot-day > grid > label.day-number:checked,
calendar.ur-bot-day > grid > label.day-number:selected {
  background-color: $blue; color: $onFill; border-radius: 8px;
}
spinbutton.ur-bot-time {
  background-color: $card; border-radius: 8px; color: $text;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt;
}
.ur-sc-sheet calendar.ur-bot-day, .ur-sc-sheet spinbutton.ur-bot-time { background-color: $sheetCard; }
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

void SetCodeTabs(Gtk::Label& label, const std::string& text) {
  if (text.find('\t') == std::string::npos) return;
  int width = 0;
  int height = 0;
  label.create_pango_layout("0000")->get_size(width, height);
  // the stops after it follow at the same distance
  PangoTabArray* tabs = pango_tab_array_new_with_positions(1, FALSE, PANGO_TAB_LEFT, width);
  gtk_label_set_tabs(label.gobj(), tabs);
  pango_tab_array_free(tabs);
}

void SetWords(Gtk::Label& label, const Glib::ustring& text) {
  if (label.get_text() != text) label.set_text(text);
}

CodeText* MakeExact(const std::string& text) {
  auto* code = Gtk::make_managed<CodeText>(SanitizeExternalDisplayText(text));
  code->add_css_class("ur-sc-codeblock");
  return code;
}

Gtk::Button* FootButtonOf(Gtk::Box& foot, ButtonKind kind, const Glib::ustring& label,
                          std::function<void()> run) {
  auto* button = MakeButton(kind, {label, std::move(run)});
  button->set_hexpand(true);
  WrapButton(*button);
  foot.append(*button);
  return button;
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
      WrapButton(*button);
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

// ---- cards that have less room than they need ------------------------------------------

int LinesHigh(int lines) {
  constexpr int kLine = 20;  // Kit.cpp's line of body and of code
  return static_cast<int>(lines * kLine * TextScale());
}

namespace {
// Whether it stands on a page that scrolls, not among cards that share a height.
bool OnPage(const Gtk::Widget& widget) {
  for (const auto* over = widget.get_parent(); over; over = over->get_parent()) {
    if (dynamic_cast<const CardStack*>(over)) return false;
    if (dynamic_cast<const Column*>(over)) return true;
  }
  return false;
}
}  // namespace

GivingWay::GivingWay() {
  scroller_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller_.add_css_class("ur-bot-gives");
  scroller_.set_child(words_);
  scroller_.set_focusable(false);
  // a stop for the keyboard while words are out of sight, and only then
  scroller_.get_vadjustment()->signal_changed().connect([this] {
    const auto place = scroller_.get_vadjustment();
    scroller_.set_focusable(place->get_upper() > place->get_page_size() + 1);
  });
  moved_ = scroller_.get_vadjustment()->signal_value_changed().connect([this] {
    if (allocates_) return;
    Look(false);
    // the line over it is another one now
    queue_allocate();
  });
  scroller_.insert_at_end(*this);
  more_ = MakeMoreBelow([this] { Lead(); });
  more_->insert_at_end(*this);
  more_->set_child_visible(false);
  ReleaseChildrenWith(*this);
}

GivingWay::~GivingWay() {
  moved_.disconnect();
  telling_.disconnect();
  ReleaseChildren(*this);
}

void GivingWay::SetRequest(const std::string& request) {
  seen_.Show(request);
  // who sets another one draws what waits for it next
  waiting_ = seen_.isWaiting();
  if (std::exchange(request_, request) != request) scroller_.get_vadjustment()->set_value(0);
  // measured again, also where it is as high as the one before
  queue_allocate();
}

void GivingWay::SetEnd(Gtk::Widget* end) {
  if (std::exchange(end_, end) != end) queue_allocate();
}

double GivingWay::End() {
  double left = 0, bottom = 0;
  if (end_ && end_->translate_coordinates(words_, 0, end_->get_height(), left, bottom)) {
    return bottom;
  }
  return scroller_.get_vadjustment()->get_upper();
}

// To the end of what is decided on, in view over this line itself; from there to the end
// of what follows it.
void GivingWay::Lead() {
  const auto place = scroller_.get_vadjustment();
  const double page = place->get_page_size();
  const double end = End();
  if (place->get_value() + cut_ + 1 < end) {
    const int line = MeasureOf(*more_, Gtk::Orientation::VERTICAL, get_width(), true);
    const bool isLast = end + 1 >= place->get_upper();
    place->set_value(end - page + (isLast ? 0 : line + LinesHigh(1)));
  } else {
    place->set_value(place->get_upper() - page);
  }
}

void GivingWay::Look(bool laidOut) {
  const auto place = scroller_.get_vadjustment();
  const double viewEnd = place->get_value() + place->get_page_size();
  const double height = place->get_upper();
  // what "More below" lies over isn't on the screen, and the layout tells where it begins
  const bool isLast = viewEnd + 1 >= height;
  const bool hasEnd = isLast || (laidOut && place->get_value() + cut_ + 1 >= End());
  if (laidOut) {
    seen_.LaidOut(viewEnd, height, hasEnd);
  } else {
    seen_.Scrolled(viewEnd, height, hasEnd);
  }
  // the arrow keys go on from where it was
  if (!laidOut && !seen_.isMore() && more_->has_focus()) scroller_.grab_focus();
  more_->set_child_visible(seen_.isMore());
  // told after the layout, in which nothing may change
  if (waiting_ == seen_.isWaiting() || telling_.connected()) return;
  telling_ = Glib::signal_idle().connect([this] {
    waiting_ = seen_.isWaiting();
    if (onWaiting) onWaiting();
    return false;
  });
}

void GivingWay::SetName(const Glib::ustring& name) {
  kit::SetAccessibleLabel(scroller_, name);
}

Gtk::SizeRequestMode GivingWay::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void GivingWay::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                              int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  minimum = MeasureOf(words_, orientation, forSize, false);
  natural = MeasureOf(words_, orientation, forSize, true);
  if (orientation == Gtk::Orientation::VERTICAL) {
    // a page gives each thing its least, so there that is all of it
    const int least = LinesHigh(2) + MeasureOf(*more_, orientation, forSize, true);
    minimum = OnPage(*this) ? natural : std::min(natural, least);
  } else {
    minimum = std::max(minimum, MeasureOf(*more_, orientation, forSize, false));
  }
}

void GivingWay::size_allocate_vfunc(int width, int height, int) {
  constexpr Gtk::Orientation kDown = Gtk::Orientation::VERTICAL;
  // a scrolled window wants room for its bar, also where one line is all there is
  const int view = std::max(height, MeasureOf(scroller_, kDown, width, false));
  allocates_ = true;
  scroller_.size_allocate(Gtk::Allocation(0, 0, width, view), -1);
  allocates_ = false;
  // it lies over the last lines in view, so nothing moves as it comes and goes
  const int line = MeasureOf(*more_, kDown, width, true);
  cut_ = std::max(static_cast<int>(WholeLinesTo(words_, *this, std::max(view - line, 0))), 0);
  more_->size_allocate(Gtk::Allocation(0, cut_, width, view - cut_), -1);
  Look(true);
}

std::vector<Action> WhenSeen(std::vector<Action> actions, const GivingWay& said) {
  for (Action& action : actions) {
    if (!action.approves) continue;
    action.enabled = action.enabled && !said.seen().isWaiting();
    // the press asks again: a request that has just changed wasn't laid out yet
    action.run = [&said, run = std::move(action.run)] {
      if (said.seen().isSeen()) run();
    };
  }
  return actions;
}

namespace {
constexpr int kBetweenCards = 12;
}

CardStack::CardStack() { ReleaseChildrenWith(*this); }

CardStack::~CardStack() { ReleaseChildren(*this); }

void CardStack::Put(Gtk::Widget& card, Gtk::Widget* before) {
  if (card.get_parent() == this && card.get_prev_sibling() == before) return;
  if (before) {
    card.insert_after(*this, *before);
  } else {
    card.insert_at_start(*this);
  }
}

void CardStack::SetRoom(int height) {
  if (std::exchange(room_, height) != height) queue_resize();
}

int CardStack::Least(int width) const {
  for (const auto* card = get_first_child(); card; card = card->get_next_sibling()) {
    if (card->get_visible()) return MeasureOf(*card, Gtk::Orientation::VERTICAL, width, false);
  }
  return 0;
}

int CardStack::High(const Gtk::Widget& card, int width) const {
  const int whole = MeasureOf(card, Gtk::Orientation::VERTICAL, width, true);
  if (room_ < 0 || whole <= room_) return whole;
  return std::max(room_, MeasureOf(card, Gtk::Orientation::VERTICAL, width, false));
}

Gtk::SizeRequestMode CardStack::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void CardStack::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                              int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  minimum = natural = 0;
  int high = -kBetweenCards;
  for (const auto* card = get_first_child(); card; card = card->get_next_sibling()) {
    if (!card->get_visible()) continue;
    if (orientation == Gtk::Orientation::HORIZONTAL) {
      minimum = std::max(minimum, MeasureOf(*card, orientation, -1, false));
      natural = std::max(natural, MeasureOf(*card, orientation, -1, true));
    } else {
      high += High(*card, forSize) + kBetweenCards;
    }
  }
  if (orientation == Gtk::Orientation::VERTICAL) minimum = natural = std::max(0, high);
}

void CardStack::size_allocate_vfunc(int width, int, int) {
  int y = 0;
  for (auto* card = get_first_child(); card; card = card->get_next_sibling()) {
    if (!card->get_visible()) continue;
    const int high = High(*card, width);
    card->size_allocate(Gtk::Allocation(0, y, width, high), -1);
    y += high + kBetweenCards;
  }
}

// ---- something that waits on the person ------------------------------------------------

AttentionCard::AttentionCard(ButtonKind lead, size_t inView)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), actions_(lead, inView) {
  add_css_class("ur-sc-attention");
  g_object_set(title_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  title_.add_css_class("ur-sc-body");
  title_.add_css_class("title");
  title_.set_xalign(0);
  title_.set_wrap(true);
  title_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  said_.words().append(title_);
  text_ = MakeWords({}, "ur-sc-body", true);
  said_.words().append(*text_);
  said_.words().append(parts_);
  command_ = MakeExact({});
  said_.words().append(*command_);
  append(said_);
  append(actions_);
  said_.onWaiting = [this] { ShowActions(); };
}

void AttentionCard::Show(const Glib::ustring& title, const Glib::ustring& text,
                         const std::string& command, std::vector<Action> actions, bool even,
                         const std::string& parts) {
  if (title_.get_text() != title) said_.SetName(title);
  said_.SetRequest(title.raw() + "\n" + text.raw() + "\n" + command + "\n" + parts);
  parts_.set_visible(!parts.empty());
  SetWords(title_, title);
  SetWords(*text_, text);
  text_->set_visible(!text.empty());
  command_->SetText(SanitizeExternalDisplayText(command));
  command_->set_visible(!command.empty());
  asked_ = std::move(actions);
  even_ = even;
  ShowActions();
}

void AttentionCard::ShowActions() { actions_.Set(WhenSeen(asked_, said_), even_); }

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
    auto* part = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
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

  scroller_ = Gtk::make_managed<GrowingField>(kFieldMaxHeight);
  scroller_->set_child(text_);
  scroller_->set_hexpand(true);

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
  field->set_child(*scroller_);
  field->add_overlay(hint_);
  field->add_css_class("ur-sc-field");
  field->set_overflow(Gtk::Overflow::HIDDEN);
  append(*field);
}

void AnswerField::GiveWay() { scroller_->GiveWay(); }

void AnswerField::Set(const std::string& text) {
  if (text == told_) return;
  const std::string typed = text_.get_buffer()->get_text();
  told_ = text;
  // cleared, or restored: what is typed meanwhile is on its way to the controller
  if (typed == text || (!text.empty() && !typed.empty())) return;
  Replace(text);
}

void AnswerField::Replace(const std::string& now) {
  told_ = now;
  if (text() == now) return;
  setting_ = true;
  text_.get_buffer()->set_text(now);
  setting_ = false;
  ShowHint();
}

void AnswerField::ShowHint() { hint_.set_visible(text_.get_buffer()->get_char_count() == 0); }

// ---- the column ------------------------------------------------------------------------

Gtk::Widget* InColumn(Gtk::Widget& content) {
  content.set_margin_start(kColumnEdge);
  content.set_margin_end(kColumnEdge);
  auto* clamp = ADW_CLAMP(adw_clamp_new());
  adw_clamp_set_maximum_size(clamp, kReadableWidth);
  adw_clamp_set_tightening_threshold(clamp, kReadableWidth);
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
  const std::string whole = InOwnDigits(LocalDateTime(atMillis / kSecond));
  if (LocalDate(atMillis / kSecond) != LocalDate(g_get_real_time() / G_USEC_PER_SEC)) return whole;
  GDateTime* moment = g_date_time_new_from_unix_local(atMillis / kSecond);
  if (!moment) return whole;
  gchar* text = g_date_time_format(moment, "%R");
  g_date_time_unref(moment);
  const std::string time = text ? text : "";
  g_free(text);
  return InOwnDigits(time);
}

std::string PlanRetryWords(const std::string& company, int64_t atMillis) {
  return Format(T_("plans_retry_at", "We’ll ask {0} again at {1}."),
                InSentence(SanitizeExternalDisplayText(company)), ClockText(atMillis));
}

std::string CountText(int64_t count) {
  gchar* text = g_strdup_printf("%'" G_GINT64_FORMAT, count);
  const std::string grouped = text;
  g_free(text);
  return InOwnDigits(grouped);
}

std::string PercentText(int64_t percent) {
  return Format(T_("bot_run_context_percent", "{}%"), percent);
}

}  // namespace urnw::sidecar::bot
