// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/BurnerParts.hpp"

#include <adwaita.h>

#include <algorithm>
#include <chrono>
#include <locale>
#include <sstream>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "sidecar/Page.hpp"

namespace urnw::sidecar::burner {
namespace {

namespace shipped = urnw::kit;

// A sender's circle has the bright colours and the ink of Android's, the same in both
// themes (theme/BurnerSenderFills.kt). The rest are the palette's roles.
constexpr const char* kBurnerCss = R"CSS(
.ur-bn-good { color: $green; }
.ur-bn-caution { color: $amber; }
.ur-bn-danger { color: $danger; }
.ur-bn-info { color: $info; }
.ur-bn-strong { font-weight: 600; }
.ur-bn-suffix { color: $textMuted; }
.ur-bn-hint { color: $textFaint; }

.ur-bn-sender {
  min-width: 36px; min-height: 36px; border-radius: 999px; color: #101010;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt;
}
.ur-bn-sender.fill0 { background-color: #87FB67; }
.ur-bn-sender.fill1 { background-color: #F5CEFF; }
.ur-bn-sender.fill2 { background-color: #E9F37D; }
.ur-bn-sender.fill3 { background-color: #FFCEC7; }
.ur-bn-sender.fill4 { background-color: #A4C4F4; }
.ur-bn-sender.fill5 { background-color: #B0FF97; }
.ur-bn-sender.fill6 { background-color: #ED8FFF; }
.ur-bn-sender.fill7 { background-color: #E6EA23; }

button.ur-bn-code {
  background-image: none; background-color: alpha($blue, .14); color: $info; border: none;
  box-shadow: none; border-radius: 8px; min-height: 32px; padding: 0 12px;
  font-family: monospace; font-size: 9.75pt; line-height: 15pt; font-weight: 400;
}
button.ur-bn-code:hover { background-color: alpha($blue, .18); }

.ur-bn-mail { border-bottom: 1px solid $hairline; }
.ur-bn-mail.selected { background-color: $liftSelect; }
.ur-bn-day { padding: 12px 16px 4px 16px; }
/* the same among a card's rows */
.ur-bn-days .ur-sc-row { min-height: 0; padding: 12px 16px 4px 16px; }
.ur-bn-days .ur-sc-body { font-size: 9pt; line-height: 12pt; color: $textMuted; }
.ur-bn-subject { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $text; }
button.ur-bn-mailrow {
  background: none; background-image: none; border: none; box-shadow: none; border-radius: 0;
  padding: 8px 16px; font-weight: 400; transition: background-color 150ms ease;
}
button.ur-bn-mailrow:hover { background-color: $hoverVeil; }
button.ur-bn-mailrow:active { background-color: $pressVeil; }
button.ur-bn-mailrow:focus-visible { outline-offset: -2px; }
/* under the words, which stand after the circle */
.ur-bn-mailacts { padding: 0 16px 8px 64px; }
.ur-bn-mailacts:dir(rtl) { padding: 0 64px 8px 16px; }
button.ur-bn-act {
  background: none; background-image: none; border: none; box-shadow: none; border-radius: 12px;
  padding: 4px 8px; min-height: 36px; font-family: "PP Neue Montreal"; font-size: 8.25pt;
  line-height: 12pt; font-weight: 400; color: $text;
}
button.ur-bn-act:hover { background-color: $hoverVeil; }
button.ur-bn-act:active { background-color: $pressVeil; }
button.ur-bn-act.danger { color: $danger; }
.ur-bn-unread { background-color: $accent; border-radius: 999px; min-width: 8px; min-height: 8px; }
.ur-bn-flag { color: $amber; }

button.ur-bn-chip {
  background-image: none; background-color: alpha($textMuted, .14); color: $text; border: none;
  box-shadow: none; border-radius: 8px; min-height: 32px; padding: 0 8px;
  font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; font-weight: 400;
}
button.ur-bn-chip:hover { background-color: alpha($textMuted, .24); }
button.ur-bn-chip.bad { color: $danger; }
button.ur-bn-chip:disabled { color: $textMuted; filter: none; }
/* a field on a card: the one field (UrTheme), this screen's words */
entry.ur-bn-field, entry.ur-bn-field:focus {
  min-height: 32px;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $text; caret-color: $text;
}
entry.ur-bn-field:disabled { filter: none; }

.ur-bn-lines { background-color: $card; border-radius: 12px; }
.ur-sc-sheet .ur-bn-lines, .ur-sc-sheet .ur-bn-card { background-color: $sheetCard; }
.ur-bn-card { background-color: $card; border-radius: 12px; }
.ur-bn-card > .ur-bn-mail:last-child { border-bottom: none; }
/* a password, a code or an address that is read letter by letter */
.ur-bn-secret .ur-sc-body { font-family: monospace; }
textview.ur-bn-text {
  background: none; caret-color: $text; font-family: "PP Neue Montreal"; font-size: 10.5pt;
  line-height: 15pt;
}
textview.ur-bn-text > text { background: none; color: $text; }
textview.ur-bn-text:disabled > text { color: $textMuted; }
/* a message as it was sent */
.ur-bn-quote { background-color: $controlLine; min-width: 2px; }
.ur-bn-quoted { color: $textMuted; }
.ur-bn-pre { font-family: monospace; }
.ur-bn-picture { background-color: alpha($line, .06); border-radius: 8px; }
button.ur-bn-picturelink {
  background: none; border: none; box-shadow: none; border-radius: 8px; padding: 0; min-height: 0;
  min-width: 0;
}
/* words alone at the edge of the text over them */
button.ur-sc-button.text.ur-bn-flush { padding: 0; }
button.ur-sc-button.text.ur-bn-flush:hover, button.ur-sc-button.text.ur-bn-flush:active {
  background: none; text-decoration: underline;
}
)CSS";

constexpr int kReadableWidth = 720;  // as Screen's column
constexpr int kWrapGap = 8;
constexpr int kTitleActionEdge = 8;  // and a text button's own 8 make a title's 16
constexpr int kFieldWidth = 160;     // room to type an address in
constexpr int kLinesHeight = 96;
constexpr int kNoticeMs = 6000;
constexpr int kSenderFillCount = 8;

int64_t NowMillis() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

Gtk::Label* Detail(Gtk::Label& label) {
  label.add_css_class("ur-sc-detail");
  label.set_xalign(0);
  WrapWhole(label);
  label.set_visible(false);
  return &label;
}

}  // namespace

void EnsureBurnerCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  theme::AddStylesheet(kBurnerCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 4);
}

// ---- words -------------------------------------------------------------------------

Glib::ustring Say_(const Words& words) {
  return words.key ? Glib::ustring(T_(words.key, words.english)) : Glib::ustring();
}

Tone ToneOf(Say say) {
  switch (say) {
    case Say::Good:
      return Tone::Good;
    case Say::Caution:
      return Tone::Caution;
    case Say::Danger:
      return Tone::Danger;
    case Say::Quiet:
      break;
  }
  return Tone::Neutral;
}

void SetTone(Gtk::Label& label, Tone tone) {
  for (const char* other : {"ur-bn-good", "ur-bn-caution", "ur-bn-danger", "ur-bn-info"}) {
    label.remove_css_class(other);
  }
  if (tone == Tone::Good) label.add_css_class("ur-bn-good");
  if (tone == Tone::Caution) label.add_css_class("ur-bn-caution");
  if (tone == Tone::Danger) label.add_css_class("ur-bn-danger");
  if (tone == Tone::Info) label.add_css_class("ur-bn-info");
}

void SetLine(Gtk::Label& label, const Line& line) {
  const Glib::ustring text = Say_(line.words);
  const bool isNew = label.get_text() != text;
  SetTone(label, ToneOf(line.say));
  shipped::SetTextOrCollapse(label, text);
  if (isNew) Announce(label, text);
}

std::string CountText(int64_t count) {
  // the C library's mark between thousands is not one of these digits' own
  if (!OwnZero().empty()) return sidecar::CountText(count);
  std::ostringstream text;
  try {
    text.imbue(std::locale(""));
  } catch (const std::runtime_error&) {
    // a machine with no such locale writes the digits alone
  }
  text << count;
  return text.str();
}

std::string UnreadText(const urnet::SidecarMailCount& unread) {
  return CountText(unread.count) + (unread.more ? "+" : "");
}

std::string AgoText(int64_t millis) {
  return InOwnDigits(RelativeTime(std::max<int64_t>(0, NowMillis() - millis) / 1000));
}

std::string TimeText(int64_t millis, const char* format) {
  GDateTime* time = g_date_time_new_from_unix_local(millis / 1000);
  if (!time) return {};
  char* text = g_date_time_format(time, format);
  const std::string shown = InOwnDigits(text ? text : "");
  g_free(text);
  g_date_time_unref(time);
  return shown;
}

std::string DateText(int64_t millis) { return InOwnDigits(LocalDate(millis / 1000)); }

std::string DateTimeText(int64_t millis) { return InOwnDigits(LocalDateTime(millis / 1000)); }

std::string DayText(const std::string& day) {
  if (day == "today") return T_("burner_today", "Today");
  if (day == "yesterday") return T_("burner_yesterday", "Yesterday");
  if (day == "week") return T_("burner_this_week", "This week");
  int year = 0;
  int month = 0;
  if (std::sscanf(day.c_str(), "%d-%d", &year, &month) != 2) return day;
  const std::string shown = MonthText(year, month);
  return shown.empty() ? day : shown;
}

// A number with a decimal, in the page's digits: glibc gives those a dot, which they don't
// have.
static std::string DecimalText(std::string number) {
  if (const size_t dot = number.find('.'); !OwnZero().empty() && dot != std::string::npos)
    number.replace(dot, 1, "\u066B");
  return InOwnDigits(number);
}

std::string SizeText(const std::optional<urnet::SidecarMailSize>& size) {
  if (!size) return {};
  const char* unit = size->unit == urnet::SidecarMailSizeByte       ? "B"
                     : size->unit == urnet::SidecarMailSizeKilobyte ? "kB"
                     : size->unit == urnet::SidecarMailSizeMegabyte ? "MB"
                                                                    : "GB";
  char* number = g_strdup_printf("%.*f", static_cast<int>(size->fraction_digit_count),
                                 static_cast<double>(size->tenths) / 10);
  const std::string text = DecimalText(number);
  g_free(number);
  return text + "\u00a0" + unit;
}

std::string MailTime(int64_t millis, const std::string& heading) {
  switch (MailTimeFormOf(millis, NowMillis(), heading)) {
    case MailTimeForm::Time:
      return TimeText(millis, "%R");
    case MailTimeForm::Weekday:
      return TimeText(millis, "%a");
    case MailTimeForm::Date:
      break;
  }
  return DateText(millis);
}

std::string WhenText(int64_t millis) {
  return LocalDay(millis) == LocalDay(NowMillis()) ? TimeText(millis, "%R") : DateText(millis);
}

std::string StartsAtText(int64_t millis) {
  if (millis <= 0) return {};
  return Format(T_("burner_mail_starts_at",
                   "Mail comes in from {}. Until then, senders try again."),
                TimeText(millis, "%R"));
}

std::string ReplyBlockedText(const std::string& why) {
  if (why == urnet::SidecarMailReplyCategoryPaused)
    return T_("burner_reply_category_paused", "This category is paused. Resume it to reply.");
  if (why == urnet::SidecarMailReplyCategoryEnded)
    return T_("burner_reply_category_ended",
              "This category’s address has ended, so you can’t reply from it.");
  return {};
}

std::string MailOffText(bool turnedOff, bool asks) {
  std::string text = Say_(MailOffWords(turnedOff));
  if (turnedOff && asks) {
    text += std::string("\n") +
            T_("burner_mail_turned_off_ask", "An Owner or Admin can turn it on again.");
  }
  return text;
}

ReadView ViewOf(const std::optional<urnet::SidecarReadState>& read, const ReadWords& words) {
  const std::string unavailable = T_("sidecar_state_unavailable", "Not available right now");
  // no read state is a build that has no such surface
  if (!read)
    return {ReadBody::Message, words.unavailable.empty() ? unavailable : words.unavailable};
  return ReadViewOf(*read, words);
}

Column* MakeInner() {
  auto* column = Gtk::make_managed<Column>();
  column->set_margin(0);
  column->SetUnder(0);  // set_margin alone leaves the room below a page's last block
  return column;
}

void ShowBlock(Gtk::Widget& block, bool shows) {
  if (auto* row = block.get_ancestor(Gtk::ListBoxRow::get_type())) row->set_visible(shows);
}

// ---- cards and rows --------------------------------------------------------------------

MessageCard::MessageCard() {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  sentence_.add_css_class("ur-sc-detail");
  sentence_.set_xalign(0);
  WrapWhole(sentence_);
  box->append(sentence_);
  action_ = MakeButton(ButtonKind::Text, {{}, [this] {
                                            // its own copy: it may show another by then
                                            if (const auto run = run_) run();
                                          }});
  Flush(*action_);
  action_->set_visible(false);
  box->append(*action_);
  box->set_valign(Gtk::Align::CENTER);
  box->set_vexpand(true);
  AddBlock(*box);
}

void MessageCard::Say(const Glib::ustring& sentence, const std::optional<Action>& action) {
  if (sentence_.get_text() != sentence) {
    sentence_.set_text(sentence);
    Announce(*this, sentence);
  }
  run_ = action ? action->run : nullptr;
  if (action) action_->set_label(action->label);
  action_->set_visible(action.has_value());
}

TitleLine::TitleLine(const Glib::ustring& title) {
  title_ = MakeSectionTitle(title);
  title_->set_margin_end(0);
  title_->set_valign(Gtk::Align::CENTER);
  SetStart(*title_);
}

void TitleLine::SetAction(const std::optional<Action>& action) {
  const std::string label = action ? action->label.raw() : std::string();
  if (label == label_) return;
  label_ = label;
  Gtk::Button* button = action ? MakeButton(ButtonKind::Text, *action) : nullptr;
  // where it goes under the title, its words start at the title's edge
  if (button) {
    button->set_margin_start(kTitleActionEdge);
    button->set_valign(Gtk::Align::CENTER);
  }
  SetEnd(button);
}

void KeyedRows::Show(const std::vector<Item>& items) {
  std::vector<std::string> keys;
  keys.reserve(items.size());
  for (const Item& item : items) keys.push_back(item.key);
  for (const RowStep& step : RowSteps(keys_, keys)) {
    if (step.kind == RowStep::Kind::Remove) {
      remove(*held_.at(step.key).row);
      held_.erase(step.key);
    } else {
      auto* row = Gtk::make_managed<Row>();
      insert(*row, static_cast<int>(step.at));
      held_[step.key] = {{}, row};
    }
  }
  keys_ = std::move(keys);
  for (const Item& item : items) {
    Held& held = held_.at(item.key);
    // a row just made has drawn nothing, whatever its stamp
    if (held.stamp == "=" + item.stamp) continue;
    held.stamp = "=" + item.stamp;
    item.draw(*held.row);
  }
  set_visible(!items.empty());
}

MoreRows::MoreRows(std::function<void()> more) : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  more_ = MakeButton(ButtonKind::Text, {T_("sessions_show_more", "Show more"), std::move(more)});
  more_->set_halign(Gtk::Align::CENTER);
  append(*more_);
  outline_ = MakeSkeletonRows(1);
  append(*outline_);
  Show(ListEnd::None);
}

void MoreRows::Show(ListEnd end) {
  more_->set_label(end == ListEnd::Failed ? T_("retry", "Retry")
                                          : T_("sessions_show_more", "Show more"));
  more_->set_visible(end == ListEnd::More || end == ListEnd::Failed);
  outline_->set_visible(end == ListEnd::Loading);
  set_visible(end != ListEnd::None);
}

GtkWidget* Clamped(Gtk::Widget& content) {
  auto* clamp = ADW_CLAMP(adw_clamp_new());
  adw_clamp_set_maximum_size(clamp, kReadableWidth);
  adw_clamp_set_tightening_threshold(clamp, kReadableWidth);
  adw_clamp_set_child(clamp, content.gobj());
  return GTK_WIDGET(clamp);
}

Gtk::Widget* ScrollingPage(Column& column) {
  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_vexpand(true);
  gtk_scrolled_window_set_child(scroller->gobj(), Clamped(column));
  return scroller;
}

WrapBox::WrapBox(Gtk::Widget* last) : last_(last) {
  set_hexpand(true);
  if (last_) last_->insert_at_end(*this);
  // a managed one is gone for GTK before its destructor, which is too late to let go
  signal_destroy().connect([this] { Release(); });
}

WrapBox::~WrapBox() { Release(); }

void WrapBox::Release() {
  if (!gobj()) return;
  while (Gtk::Widget* child = get_first_child()) child->unparent();
}

void WrapBox::Show(const std::vector<Gtk::Widget*>& chips) {
  for (Gtk::Widget* chip : chips_) chip->unparent();
  chips_ = chips;
  Gtk::Widget* before = nullptr;
  for (Gtk::Widget* chip : chips_) {
    if (before) {
      chip->insert_after(*this, *before);
    } else {
      chip->insert_at_start(*this);
    }
    before = chip;
  }
  queue_resize();
}

int WrapBox::Wrap(int width, bool place) const {
  const bool rtl = get_direction() == Gtk::TextDirection::RTL;
  // each line's children share its height, so a field stands level with the chips
  struct Placed {
    Gtk::Widget* child;
    int x, y, wide;
    size_t line;
  };
  std::vector<Placed> placed;
  std::vector<int> heights;
  int x = 0, y = 0;
  const auto add = [&](Gtk::Widget* child, int least, int wide) {
    if (heights.empty()) heights.push_back(0);
    if (x > 0 && x + least > width) {
      x = 0;
      y += heights.back() + kWrapGap;
      heights.push_back(0);
    }
    if (child == last_) wide = std::max(least, width - x);
    placed.push_back({child, x, y, wide, heights.size() - 1});
    heights.back() =
        std::max(heights.back(), MeasureOf(*child, Gtk::Orientation::VERTICAL, wide, true));
    x += wide + kWrapGap;
  };
  for (Gtk::Widget* chip : chips_) {
    const int wide =
        std::max(MeasureOf(*chip, Gtk::Orientation::HORIZONTAL, -1, false),
                 std::min(MeasureOf(*chip, Gtk::Orientation::HORIZONTAL, -1, true), width));
    add(chip, wide, wide);
  }
  if (last_ && last_->get_visible()) {
    const int least = std::min(
        width, std::max(kFieldWidth, MeasureOf(*last_, Gtk::Orientation::HORIZONTAL, -1, false)));
    add(last_, least, least);
  }
  if (place) {
    for (const Placed& item : placed) {
      item.child->size_allocate(Gtk::Allocation(rtl ? width - item.x - item.wide : item.x, item.y,
                                                item.wide, heights[item.line]),
                                -1);
    }
  }
  return y + (heights.empty() ? 0 : heights.back());
}

Gtk::SizeRequestMode WrapBox::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void WrapBox::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                            int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  if (orientation == Gtk::Orientation::VERTICAL) {
    minimum = natural = Wrap(forSize < 0 ? G_MAXINT / 2 : forSize, false);
    return;
  }
  minimum = natural = 0;
  for (const Gtk::Widget* child : chips_) {
    minimum = std::max(minimum, MeasureOf(*child, orientation, -1, false));
    natural += MeasureOf(*child, orientation, -1, true) + kWrapGap;
  }
  if (last_ && last_->get_visible()) {
    minimum = std::max(minimum, MeasureOf(*last_, orientation, -1, false));
    natural += kFieldWidth;
  }
  natural = std::max(minimum, natural);
}

void WrapBox::size_allocate_vfunc(int width, int, int) { Wrap(width, true); }

// ---- fields ----------------------------------------------------------------------------

TextField::TextField(const Glib::ustring& label, bool secret)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), label_(label) {
  label_.add_css_class("ur-input-label");
  label_.add_css_class("ur-sc-input");
  label_.set_xalign(0);
  append(label_);
  entry_.add_css_class("ur-input");
  entry_.add_css_class("ur-sc-input");
  shipped::SetAccessibleLabel(entry_, label);
  if (secret) {
    entry_.set_visibility(false);
    entry_.set_input_purpose(Gtk::InputPurpose::PASSWORD);
    entry_.set_icon_from_icon_name("view-reveal-symbolic", Gtk::Entry::IconPosition::SECONDARY);
    entry_.set_icon_tooltip_text(T_("burner_category_show", "Show"),
                                 Gtk::Entry::IconPosition::SECONDARY);
    entry_.signal_icon_release().connect(
        [this](Gtk::Entry::IconPosition) { entry_.set_visibility(!entry_.get_visibility()); });
  }
  entry_.signal_changed().connect([this] {
    if (!filling_ && onEdit) onEdit(entry_.get_text());
  });
  entry_.signal_activate().connect([this] {
    if (onEnter) onEnter();
  });
  append(entry_);
}

std::string TextField::text() const { return entry_.get_text(); }

void TextField::Fill(const std::string& text) {
  if (entry_.get_text().raw() == text) return;
  filling_ = true;
  entry_.set_text(text);
  entry_.set_position(-1);
  filling_ = false;
}

LinesField::LinesField(const Glib::ustring& label)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 4), label_(label) {
  EnsureBurnerCss();
  label_.add_css_class("ur-input-label");
  label_.add_css_class("ur-sc-input");
  label_.set_xalign(0);
  append(label_);
  view_.add_css_class("ur-bn-text");
  view_.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
  view_.set_accepts_tab(false);
  view_.set_input_hints(Gtk::InputHints::NO_SPELLCHECK);
  for (const auto side : {&Gtk::TextView::set_left_margin, &Gtk::TextView::set_right_margin}) {
    (view_.*side)(12);
  }
  view_.set_top_margin(8);
  view_.set_bottom_margin(8);
  shipped::SetAccessibleLabel(view_, label);
  view_.get_buffer()->signal_changed().connect([this] {
    if (!filling_ && onEdit) onEdit(text());
  });
  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->add_css_class("ur-bn-lines");
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_min_content_height(kLinesHeight);
  scroller->set_child(view_);
  append(*scroller);
}

std::string LinesField::text() const {
  const auto buffer = const_cast<Gtk::TextView&>(view_).get_buffer();
  return buffer->get_text();
}

void LinesField::Fill(const std::string& text) {
  if (this->text() == text) return;
  filling_ = true;
  view_.get_buffer()->set_text(text);
  filling_ = false;
}

AddressField::AddressField() : Gtk::Box(Gtk::Orientation::VERTICAL, 8) {
  EnsureBurnerCss();
  const char* name = T_("burner_address_label", "Address");
  auto* label = Gtk::make_managed<Gtk::Label>(name);
  label->add_css_class("ur-input-label");
  label->add_css_class("ur-sc-input");
  label->set_xalign(0);
  label->set_margin_bottom(0);
  append(*label);

  // a long domain goes whole under the name
  auto* line = Gtk::make_managed<SplitBox>();
  line->set_direction(Gtk::TextDirection::LTR);
  entry_.add_css_class("ur-input");
  entry_.add_css_class("ur-sc-input");
  entry_.set_direction(Gtk::TextDirection::LTR);
  entry_.set_hexpand(true);
  entry_.set_width_chars(8);
  entry_.set_placeholder_text(T_("burner_name_hint", "name"));
  entry_.set_input_purpose(Gtk::InputPurpose::EMAIL);
  entry_.set_input_hints(Gtk::InputHints::NO_SPELLCHECK | Gtk::InputHints::LOWERCASE);
  shipped::SetAccessibleLabel(entry_, name);
  entry_.signal_changed().connect([this] {
    if (filling_) return;
    const std::string typed = entry_.get_text();
    // a name pasted with its domain is the name alone
    const std::string kept = urnet::sidecarMailNameOf(typed);
    if (kept != typed) {
      filling_ = true;
      entry_.set_text(kept);
      filling_ = false;
      // not within the entry's own change, which sets the cursor after it
      Glib::signal_idle().connect_once(
          sigc::track_object([this] { entry_.set_position(-1); }, *this));
    }
    if (onEdit) onEdit(kept);
  });
  entry_.signal_activate().connect([this] {
    if (canCreate_ && onCreate) onCreate();
  });
  line->SetStart(entry_);
  suffix_.add_css_class("ur-sc-body");
  suffix_.add_css_class("ur-bn-suffix");
  suffix_.set_direction(Gtk::TextDirection::LTR);
  suffix_.set_xalign(0);
  WrapWhole(suffix_);
  suffix_.set_valign(Gtk::Align::START);
  line->SetEnd(&suffix_);
  append(*line);

  // its room is always there, so what is under it stays where it is
  auto* checked = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  checked->set_size_request(-1, 24);
  Detail(check_);
  check_.set_hexpand(true);
  checked->append(check_);
  again_ = MakeButton(ButtonKind::Text, {T_("retry", "Retry"), [this] {
                                           if (onCheckAgain) onCheckAgain();
                                         }});
  again_->set_visible(false);
  checked->append(*again_);
  append(*checked);
  append(*Detail(result_));
  append(*Detail(resultLine_));
  approvals_ = ToApprovals([this] {
    if (onApprovals) onApprovals();
  });
  approvals_->set_visible(false);
  append(*approvals_);
}

void AddressField::Show(const urnet::SidecarAddressForm& form) {
  if (form.fill_number != fillNumber_) {
    fillNumber_ = form.fill_number;
    if (entry_.get_text().raw() != form.text) {
      filling_ = true;
      entry_.set_text(form.text);
      entry_.set_position(-1);
      filling_ = false;
    }
  }
  canCreate_ = form.can_create;
  entry_.set_sensitive(!form.creating);
  suffix_.set_text(AddressText(form.suffix));
  SetLine(check_, AddressCheck(form.check));
  again_->set_visible(form.check == "failed");
  SetLine(result_, AddressResult(form.result, form.result_error_id));
  // the approval makes no address by itself
  shipped::SetTextOrCollapse(resultLine_, form.result == "waiting"
                                              ? T_("burner_waiting_address_line",
                                                   "The address isn’t created yet. After you "
                                                   "approve it there, try again.")
                                              : "");
  approvals_->set_visible(form.result == "waiting");
}

Gtk::Button* ToApprovals(std::function<void()> open) {
  auto* button = MakeButton(ButtonKind::Text, {T_("settings_pending_approvals", "Pending approvals"),
                                               std::move(open)});
  button->set_halign(Gtk::Align::START);
  return button;
}

void ShowCreate(Gtk::Button& button, const urnet::SidecarAddressForm& form,
                const Glib::ustring& create) {
  const Glib::ustring label =
      form.result == "waiting" ? Glib::ustring(T_("retry", "Retry")) : create;
  if (button.get_label() != label) button.set_label(label);
  SetButtonBusy(button, form.creating);
  button.set_sensitive(form.can_create && !form.creating);
}

void ShowSendWhenApproved(Row& row, bool offered, bool on, std::function<void(bool)> onToggled) {
  row.set_visible(offered);
  row.SetTitle(T_("burner_send_when_approved", "Send when approved"));
  row.ShowWhole();
  row.SetNote(T_("burner_send_when_approved_address",
                 "This also creates an address as soon as you approve it."));
  row.SetSwitch(on, std::move(onToggled));
}

// ---- mail ------------------------------------------------------------------------------

std::string GroupPeople(const urnet::SidecarBurnerInboxRow& row) {
  std::vector<std::string> named;
  if (row.you) named.push_back(T_("burner_group_you", "you"));
  if (row.people) {
    for (const std::string& person : *row.people) named.push_back(TheirText(person));
  }
  if (named.empty() && row.others_count == 0) return T_("burner_group_nobody", "No people yet");
  if (named.empty()) {
    return Format(TN_("burner_group_people", "{} person", "{} people", row.others_count),
                  CountText(row.others_count));
  }
  if (row.others_count > 0) {
    named.push_back(Format(TN_("burner_group_others", "{} other", "{} others", row.others_count),
                           CountText(row.others_count)));
  }
  return NamesText(named, 0);
}

namespace {

std::string ReceiverName(const std::string& name) {
  return name.empty() ? T_("burner_provider_other_device", "another device") : InSentence(name);
}

}  // namespace

std::string ReceiverText(const urnet::SidecarMailReceiver& receiver) {
  const std::string name = ReceiverName(receiver.name);
  if (receiver.online) return Format(T_("burner_live_from", "Live from {}"), name);
  return JoinFacts(
      {Format(T_("burner_search_device_offline", "{} is offline"), name),
       receiver.offline_since_millis > 0
           ? Format(T_("widget_updated_ago", "Updated {}"), AgoText(receiver.offline_since_millis))
           : std::string()});
}

std::string ElsewhereText(const std::optional<urnet::SidecarMailReceiver>& receiver) {
  return Format(T_("burner_provider_elsewhere", "Mail is on {}."),
                ReceiverName(receiver ? receiver->name : std::string()));
}

Gtk::Widget* MakeMailElsewhere(const std::optional<urnet::SidecarMailReceiver>& receiver,
                               std::function<void()> pair, std::function<void()> store) {
  std::vector<Action> actions;
  if (receiver && receiver->can_pair) {
    actions.push_back({T_("burner_provider_pair", "Pair with the receiver"), std::move(pair)});
  }
  if (receiver && receiver->can_store_indexer) {
    actions.push_back({T_("burner_provider_store", "Set up a store indexer"), std::move(store)});
  }
  Gtk::Widget* attention =
      MakeAttention({ElsewhereText(receiver),
                     T_("burner_provider_pair_or_store",
                        "Pair with the receiver while it’s online."),
                     {},
                     {}});
  auto* card = dynamic_cast<Gtk::Box*>(attention);
  if (!card) return attention;
  // one over the other: the home's list has no room for both in a line
  for (size_t i = 0; i < actions.size(); ++i) {
    card->append(*MakeButton(i == 0 ? ButtonKind::Secondary : ButtonKind::Text, actions[i]));
  }
  return card;
}

SenderCircle::SenderCircle() {
  EnsureBurnerCss();
  add_css_class("ur-bn-sender");
  set_valign(Gtk::Align::START);
  shipped::MarkDecorative(*this);
}

void SenderCircle::Show(const std::string& initial, int64_t color) {
  set_text(initial.empty() ? "?" : initial);
  const int fill =
      static_cast<int>(((color % kSenderFillCount) + kSenderFillCount) % kSenderFillCount);
  if (fill == color_) return;
  if (color_ >= 0) remove_css_class("fill" + std::to_string(color_));
  color_ = fill;
  add_css_class("fill" + std::to_string(color_));
}

CodeChip::CodeChip() {
  EnsureBurnerCss();
  add_css_class("ur-bn-code");
  set_halign(Gtk::Align::START);
  set_valign(Gtk::Align::CENTER);
  set_tooltip_text(T_("burner_copy_code", "Copy code"));
  signal_clicked().connect([this] { CopyText(*this, code_, true); });
}

void CodeChip::Show(const std::string& code, const std::string& text) {
  code_ = code;
  set_label(AddressText(text));
  shipped::SetAccessibleLabel(*this,
                              Glib::ustring(T_("burner_copy_code", "Copy code")) + ", " + text);
}

namespace {

// Whom a report would tell (SidecarMailReportTo*).
Glib::ustring AskReportWords(const std::string& to) {
  return to == urnet::SidecarMailReportToProvider
             ? T_("burner_spam_report_ask_provider", "Report this spam to the sender’s provider?")
             : T_("burner_spam_report_ask", "Report this spam to URnetwork?");
}

}  // namespace

NoticeBar::NoticeBar() : Gtk::Box(Gtk::Orientation::HORIZONTAL, 8) {
  EnsureBurnerCss();
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  lines->set_hexpand(true);
  lines->set_valign(Gtk::Align::CENTER);
  for (auto [label, style] : {std::pair{&words_, "ur-sc-body"}, {&more_, "ur-sc-detail"},
                              {&state_, "ur-sc-detail"}}) {
    label->add_css_class(style);
    label->set_xalign(0);
    WrapWhole(*label);
    lines->append(*label);
  }
  more_.set_text(T_("burner_not_learned", "Your filter couldn’t learn from it."));
  append(*lines);
  undo_ = MakeButton(ButtonKind::Text, {T_("burner_undo", "Undo"), [this] {
                                          if (onUndo) onUndo(number_);
                                        }});
  append(*undo_);
  tell_ = MakeButton(ButtonKind::Text, {T_("burner_spam_report_yes", "Report spam"), [this] {
                                          // never before the notice of it could be read
                                          if (now_ && now_->report_notice_seen) {
                                            Report(true);
                                          } else {
                                            AskReport();
                                          }
                                        }});
  append(*tell_);
  review_ = MakeButton(ButtonKind::Text, {T_("bot_thr_review", "Review"), [this] {
                                            if (onApproval && now_)
                                              onApproval(now_->report_approval_id);
                                          }});
  append(*review_);
  // it waits for somebody who reads it or is about to press Undo
  auto pointer = Gtk::EventControllerMotion::create();
  pointer->signal_enter().connect([this](double, double) {
    held_ = true;
    waiting_.disconnect();
  });
  pointer->signal_leave().connect([this] {
    held_ = false;
    Wait();
  });
  add_controller(pointer);
  auto focus = Gtk::EventControllerFocus::create();
  focus->signal_enter().connect([this] {
    held_ = true;
    waiting_.disconnect();
  });
  focus->signal_leave().connect([this] {
    held_ = false;
    Wait();
  });
  add_controller(focus);
  set_visible(false);
}

NoticeBar::~NoticeBar() { waiting_.disconnect(); }

bool NoticeBar::Show(const std::optional<urnet::SidecarMailNotice>& notice) {
  now_ = notice;
  // its question goes with it, or once it was answered somewhere else
  if (report_ && (!notice || !notice->asks_report)) report_->close();
  if (!notice) {
    waiting_.disconnect();
    number_ = 0;
    set_visible(false);
    return false;
  }
  const bool asks = notice->asks_report && !notice->report_notice_seen;
  Glib::ustring words = Say_(NoticeWords(notice->state, notice->change, notice->undoes).words);
  Glib::ustring state = Say_(ReportWords(notice->report_state));
  if (words.empty()) std::swap(words, state);
  // a report that was asked for says no more of itself than its question
  if (words.empty() && notice->asks_report) words = AskReportWords(notice->report_to);
  const bool isNew =
      number_ != notice->number || words_.get_text() != words || state_.get_text() != state;
  number_ = notice->number;
  if (words.empty()) {
    // one that says nothing is done with at once
    set_visible(false);
    if (onDismiss) onDismiss(number_);
    return false;
  }
  words_.set_text(words);
  more_.set_visible(notice->not_learned);
  state_.set_text(state);
  state_.set_visible(!state.empty());
  undo_->set_visible(notice->can_undo);
  tell_->set_visible(notice->asks_report);
  review_->set_visible(notice->report_state == urnet::SidecarMailReportWaiting &&
                       !notice->report_approval_id.empty());
  set_visible(true);
  if (isNew) {
    Announce(*this, state.empty() ? words : words + "\n" + state);
    Wait();
  }
  if (asks && std::exchange(asked_, number_) != number_) AskReport();
  return true;
}

// One that asks stays until it was answered or undone, and one that reports until it did.
bool NoticeBar::Stays() const {
  return now_ && ((now_->asks_report && !now_->report_notice_seen) ||
                  now_->report_state == urnet::SidecarMailReportSending);
}

void NoticeBar::Report(bool yes) {
  if (onReport && now_ && now_->asks_report) onReport(number_, yes);
}

void NoticeBar::AskReport() {
  if (!now_ || !now_->asks_report) return;
  const std::string notice = T_("burner_spam_report_notice",
                                "When you report spam that was sent through URnetwork, this "
                                "device sends URnetwork the message’s headers, never its text or "
                                "attachments. Headers name the sender, the subject, your address "
                                "and the servers the message passed through. URnetwork uses them "
                                "only to find the network that sent the message, then deletes "
                                "them, your address included. The report is not linked to your "
                                "account. Reporting is on at first; you can turn it off here. If "
                                "you also turn on reporting to the sender’s provider, that "
                                "provider gets the whole message and your address.");
  report_ = std::make_unique<Sheet>(*this, AskReportWords(now_->report_to));
  report_->column().append(*MakeParagraph(notice));
  auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  const auto answer = [this, number = number_](bool yes) {
    return [this, number, yes] {
      // the notice that the question was asked for, and no later one
      if (number == number_) Report(yes);
      report_->close();
    };
  };
  auto* no = MakeButton(ButtonKind::Secondary,
                        {T_("burner_spam_report_no", "Don’t report"), answer(false)});
  auto* yes = MakeButton(ButtonKind::Primary,
                         {T_("burner_spam_report_yes", "Report spam"), answer(true)});
  for (Gtk::Button* each : {no, yes}) {
    each->set_hexpand(true);
    foot->append(*each);
  }
  report_->SetFoot(*foot);
  report_->SetAccept(*yes, notice, true);
  report_->present();
}

void NoticeBar::Wait() {
  waiting_.disconnect();
  if (held_ || number_ == 0 || Stays()) return;
  waiting_ = Glib::signal_timeout().connect(
      [this] {
        if (onDismiss) onDismiss(number_);
        return false;
      },
      kNoticeMs);
}

std::string SpamText(const std::string& reason, int64_t percent, const std::string& model) {
  if (reason.empty()) return {};
  // it answers yes or no, and is never so many percent sure
  if (reason == urnet::SidecarMailSpamModel)
    return model.empty() ? std::string(T_("burner_spam_by_model_plain", "Your spam model found it"))
                         : Format(T_("burner_spam_by_model",
                                     "{} found it"), InSentence(TheirText(model)));
  if (reason == "verdict") return T_("burner_spam_you", "You marked it as spam");
  if (reason == "sender_check") return T_("burner_spam_sender", "Sender check failed");
  if (reason == "filter") {
    return percent < 0 ? T_("burner_spam_filter_plain", "Your filter")
                       : Format(T_("burner_spam_filter", "Your filter, {} sure"),
                                InOwnDigits(std::to_string(percent)) + "%");
  }
  return T_("burner_folder_spam", "Spam");
}

Glib::ustring TaskText(const std::optional<urnet::SidecarMailTask>& task, const TaskWords& words) {
  if (!task) return {};
  if (task->state == "waiting")
    return T_("waiting_for_approval", "Waiting for approval");
  if (task->state == "refused") {
    const std::string why = UnlockText(task->error_id);
    return why.empty() ? Glib::ustring(Say_(words.refused(task->error_id))) : Glib::ustring(why);
  }
  if (task->state == "unknown") return Say_(words.unknown);
  return {};
}

// The one network that is signed in here. Of the main loop.
static std::string& LostName() {
  static std::string name;
  return name;
}

std::string UnlockText(const std::string& errorId) {
  if (errorId == urnet::SidecarUnlockKeysLost) {
    // until its name is read
    if (LostName().empty()) return T_("sidecar_state_unavailable", "Not available right now");
    return Format(T_("unlock_keys_lost",
                     "Passwords can't be shown while “{}” has lost its keys on this computer. "
                     "Open or start it new first."),
                  InSentence(LostName()));
  }
  const Words why = UnlockWords(errorId);
  return why.key ? std::string(Say_(why)) : std::string();
}

void LostNetwork::Look(Host& host, const std::vector<std::string>& ids,
                       std::function<void()> then) {
  if (std::find(ids.begin(), ids.end(), urnet::SidecarUnlockKeysLost) == ids.end()) {
    asked_ = false;
    return;
  }
  const Attached attached = host.attached();
  if (asked_ || !attached.sidecar || !attached.api) return;
  asked_ = true;
  LostName().clear();
  host.loops().worker([attached, main = host.loops().main, then = std::move(then),
                       alive = std::weak_ptr<bool>(alive_)] {
    const auto lost = attached.sidecar->getMail().lostNetwork(*attached.api);
    main([name = lost ? lost->Name : std::string(), then, alive] {
      if (alive.expired() || name.empty()) return;
      LostName() = name;
      then();
    });
  });
}

#ifdef UR_DEVELOPER_SHELL
void LostNetwork::Preview(const std::string& name) { LostName() = name; }
#endif

void ShowSaid(Gtk::Label& label, const Glib::ustring& words) {
  const bool isNew = label.get_text() != words;
  shipped::SetTextOrCollapse(label, words);
  if (isNew) Announce(label, words);
}

std::string BouncesWords() {
  return T_("burner_address_bounces",
            "Mail to this address will bounce from now on. You can’t undo this.");
}

std::string VaultText(const std::string& errorId) {
  return errorId == urnet::SidecarMailErrorNotConsented
             ? T_("burner_logins_not_consented", "This device can’t read your logins.")
             : T_("burner_logins_failed", "Couldn’t read your logins.");
}

std::string HoldsText(bool password, bool passkey, bool code, bool notes) {
  std::vector<std::string> holds;
  if (password) holds.push_back(T_("password_label", "Password"));
  if (passkey) holds.push_back(T_("burner_category_passkey", "Passkey"));
  if (code) holds.push_back(T_("burner_code", "Code"));
  if (notes) holds.push_back(T_("burner_notes", "Notes"));
  return NamesText(holds, 0);
}

void Flush(Gtk::Button& button) {
  button.set_halign(Gtk::Align::START);
  button.add_css_class("ur-bn-flush");
}

void WrapWhole(Gtk::Label& label) {
  label.set_wrap(true);
  label.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  Pango::AttrList attributes;
  auto none = Pango::Attribute::create_attr_insert_hyphens(false);
  attributes.insert(none);
  label.set_attributes(attributes);
}

void SetSheetDone(Sheet& sheet, const Action& done) {
  sheet.SetFoot(done);
  if (auto* cancel = sheet.primary()->get_prev_sibling()) cancel->set_visible(false);
  // alone it stands at both edges of what is over it
  sheet.primary()->set_margin_start(sheet.primary()->get_margin_end());
}

}  // namespace urnw::sidecar::burner
