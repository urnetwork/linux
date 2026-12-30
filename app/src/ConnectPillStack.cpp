// SPDX-License-Identifier: MPL-2.0
#include "ConnectPillStack.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
#include <utility>

#include <gtk/gtk.h>
#include <urnetwork_sdk.hpp>

#include "GlyphPath.hpp"
#include "I18n.hpp"
#include "KillSwitchNotice.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "ThemePalette.hpp"
#include "Ui.hpp"

namespace urnw {

// The ids the presentation names are the sdk header's.
static_assert(std::string_view(urnet::ConnectPillToneControl) == pill_stack::kToneControl &&
                  std::string_view(urnet::ConnectPillToneStatus) == pill_stack::kToneStatus &&
                  std::string_view(urnet::ConnectPillToneNotice) == pill_stack::kToneNotice,
              "the pill stack's tones are the sdk's");
static_assert(std::string_view(urnet::ConnectPillIconQuality) == pill_stack::kIconQuality &&
                  std::string_view(urnet::ConnectPillIconSpeed) == pill_stack::kIconSpeed &&
                  std::string_view(urnet::ConnectPillIconSwap) == pill_stack::kIconSwap &&
                  std::string_view(urnet::ConnectPillIconPostQuantum) ==
                      pill_stack::kIconPostQuantum,
              "the pill stack's icons are the sdk's");

namespace {

// the design's gap between the pills, and its icon sizes
constexpr int kGapPx = 8;
constexpr int kModeIconPx = 18;
constexpr int kSmallIconPx = 14;
// the icons' path data draws in a 24 x 24 box, stroked 2 wide
constexpr double kIconBox = 24.0;
constexpr double kIconStroke = 2.0;

// The design's pills (mmm design/pro-quality-speed-pill.html), on the app's
// roles where they match: the card fill, the hairline, the text and the muted
// text. Square corners; each 1 px border is inside the pill's height, so the
// mode pill is 44 tall (a pointer and touch target) and the post-quantum
// readout 32, with the words 12 px in from each side. The mode pill's hover
// and press are the lifted card's. The toast: the light card with ink in
// dark and the dark card with white in light, rounded 14, 12 x 14 in. Two
// priorities above the application's sheet, as the notice pills' own.
constexpr const char* kStackCss = R"CSS(
button.ur-pill-mode {
  background-color: $card; background-image: none; border: 1px solid $hairline;
  border-radius: 12px; box-shadow: none; min-height: 34px; min-width: 0; padding: 0 12px;
  color: $text;
}
button.ur-pill-mode:hover { background-color: $liftHover; border-color: $hairline; }
button.ur-pill-mode:active { background-color: $liftPress; }
.ur-pill-mode-words { color: $text; font-size: 10.5pt; line-height: 15pt; font-weight: bold; }
.ur-pill-tag {
  color: $textMuted; font-size: 9pt; line-height: 12pt;
  border-left: 1px solid $hairline; padding-left: 8px;
}
.ur-pill-muted { color: $textMuted; }
.ur-pill-status {
  background-color: $card; border: 1px solid $hairline; border-radius: 8px;
  min-height: 30px; padding: 0 12px; color: $textMuted;
}
.ur-pill-status-words { color: $textMuted; font-size: 9pt; line-height: 12pt; font-weight: 400; }
.ur-pill-toast {
  background-color: $pillToastFill; color: $pillToastText; border-radius: 12px;
  padding: 12px 16px; font-size: 10.5pt; line-height: 15pt;
}
)CSS";

void EnsureStackCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  theme::AddStylesheet(kStackCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
}

// The words of a key, "" for a key this build does not know.
Glib::ustring Words(const pill_stack::Text& text) {
  if (text.key.empty()) return {};
  const std::string key(text.key);
  const std::string english(text.english);
  return Glib::ustring(T_(key.c_str(), english.c_str()));
}

// An icon's segments, read from its path data once, on first use (GTK draws
// on the main loop only). A path that does not read draws nothing
// (tests/ConnectPillStackPresentationTest.cpp reads every one).
const std::vector<glyph::Segment>& IconSegments(pill_stack::Icon icon) {
  static std::array<std::optional<std::vector<glyph::Segment>>, pill_stack::kIconCount> cache;
  const size_t index = static_cast<size_t>(icon);
  std::optional<std::vector<glyph::Segment>>& slot = cache[index];
  if (!slot) {
    std::optional<std::vector<glyph::Segment>> parsed = glyph::ParsePath(pill_stack::IconPath(icon));
    slot = parsed ? std::move(*parsed) : std::vector<glyph::Segment>();
  }
  return *slot;
}

// One of the design's icons, stroked: the gem in the pink and the bolt in the
// connected green, as the mode's colours; the arrows and the lock in the CSS
// colour, the muted text's. Read at each draw, so a scheme switch recolors it.
// Decorative: the pill it sits in names what it shows. Hidden with no icon.
class PillIcon : public Gtk::Widget {
 public:
  explicit PillIcon(int sizePx) : size_(sizePx) {
    set_valign(Gtk::Align::CENTER);
    kit::MarkDecorative(*this);
    set_visible(false);
  }

  void SetIcon(pill_stack::Icon icon) {
    set_visible(icon != pill_stack::Icon::None);
    if (icon == icon_) return;
    icon_ = icon;
    queue_draw();
  }

 protected:
  void measure_vfunc(Gtk::Orientation, int, int& minimum, int& natural, int& minimum_baseline,
                     int& natural_baseline) const override {
    minimum = natural = size_;
    minimum_baseline = natural_baseline = -1;
  }

  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override {
    const std::vector<glyph::Segment>& segments = IconSegments(icon_);
    const double w = get_width();
    const double h = get_height();
    if (segments.empty() || w <= 0 || h <= 0) return;
    const graphene_rect_t bounds{{0, 0}, {static_cast<float>(w), static_cast<float>(h)}};
    cairo_t* raw = gtk_snapshot_append_cairo(snapshot->gobj(), &bounds);
    auto cr = Cairo::RefPtr<Cairo::Context>(new Cairo::Context(raw, /*has_reference=*/false));
    if (icon_ == pill_stack::Icon::Quality || icon_ == pill_stack::Icon::Speed) {
      const Rgba color =
          icon_ == pill_stack::Icon::Quality ? kUrPink.Get() : kUrConnectedGreen.Get();
      cr->set_source_rgba(color.r, color.g, color.b, color.a);
    } else {
      GdkRGBA color;
      gtk_widget_get_color(GTK_WIDGET(gobj()), &color);
      cr->set_source_rgba(color.red, color.green, color.blue, color.alpha);
    }
    const double side = std::min(w, h);
    cr->translate((w - side) / 2.0, (h - side) / 2.0);
    cr->scale(side / kIconBox, side / kIconBox);
    cr->set_line_width(kIconStroke);
    cr->set_line_cap(Cairo::Context::LineCap::ROUND);
    cr->set_line_join(Cairo::Context::LineJoin::ROUND);
    cr->begin_new_path();
    for (const glyph::Segment& segment : segments) {
      switch (segment.kind) {
        case glyph::Segment::Kind::Move:
          cr->move_to(segment.x, segment.y);
          break;
        case glyph::Segment::Kind::Line:
          cr->line_to(segment.x, segment.y);
          break;
        case glyph::Segment::Kind::Curve:
          cr->curve_to(segment.x1, segment.y1, segment.x2, segment.y2, segment.x, segment.y);
          break;
        case glyph::Segment::Kind::Close:
          cr->close_path();
          break;
      }
    }
    cr->stroke();
    cairo_destroy(raw);
  }

 private:
  pill_stack::Icon icon_ = pill_stack::Icon::None;
  int size_;
};

// The mode pill: a button, one element to assistive tech named by the sdk's
// label, its icon, words, tag and arrows hidden inside it.
class ModePill : public Gtk::Button {
 public:
  explicit ModePill(std::function<void()> pressed) : pressed_(std::move(pressed)) {
    add_css_class("ur-pill-mode");
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::CENTER);
    SetPointerCursor(*this);
    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    content->set_valign(Gtk::Align::CENTER);
    icon_ = Gtk::make_managed<PillIcon>(kModeIconPx);
    content->append(*icon_);
    words_ = Gtk::make_managed<Gtk::Label>();
    words_->add_css_class("ur-pill-mode-words");
    words_->set_valign(Gtk::Align::CENTER);
    content->append(*words_);
    tag_ = Gtk::make_managed<Gtk::Label>();
    tag_->add_css_class("ur-pill-tag");
    tag_->set_valign(Gtk::Align::CENTER);
    tag_->set_visible(false);
    content->append(*tag_);
    trailing_ = Gtk::make_managed<PillIcon>(kSmallIconPx);
    trailing_->add_css_class("ur-pill-muted");
    content->append(*trailing_);
    set_child(*content);
    kit::MarkDecorative(*content);
    signal_clicked().connect([this] {
      if (tappable_ && pressed_) pressed_();
    });
  }

  void Draw(const pill_stack::Row& row) {
    icon_->SetIcon(row.icon);
    const Glib::ustring words = Words(row.label);
    if (words_->get_text() != words) words_->set_text(words);
    const Glib::ustring tag = Words(row.tag);
    if (tag_->get_text() != tag) tag_->set_text(tag);
    tag_->set_visible(!tag.empty());
    trailing_->SetIcon(row.trailingIcon);
    kit::SetAccessibleLabel(*this, Words(row.accessible));
    tappable_ = row.tappable;
    set_sensitive(row.tappable);
  }

 private:
  std::function<void()> pressed_;
  PillIcon* icon_ = nullptr;
  Gtk::Label* words_ = nullptr;
  Gtk::Label* tag_ = nullptr;
  PillIcon* trailing_ = nullptr;
  bool tappable_ = false;
};

// The post-quantum readout: the lock and the words, one status element to
// assistive tech named by the sdk's label, as the notice pill is.
class StatusPill : public Gtk::Widget {
 public:
  StatusPill() {
    // the role can only be set before the accessible state is first touched
    g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
    set_layout_manager(Gtk::BinLayout::create());
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::CENTER);
    frame_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    frame_->add_css_class("ur-pill-status");
    kit::MarkDecorative(*frame_);
    frame_->set_parent(*this);
    icon_ = Gtk::make_managed<PillIcon>(kSmallIconPx);
    frame_->append(*icon_);
    words_ = Gtk::make_managed<Gtk::Label>();
    words_->add_css_class("ur-pill-status-words");
    words_->set_valign(Gtk::Align::CENTER);
    frame_->append(*words_);
  }

  ~StatusPill() override {
    if (frame_) frame_->unparent();
  }

  void Draw(const pill_stack::Row& row) {
    icon_->SetIcon(row.icon);
    const Glib::ustring words = Words(row.label);
    if (words_->get_text() != words) words_->set_text(words);
    kit::SetAccessibleLabel(*this, Words(row.accessible));
  }

 private:
  Gtk::Box* frame_ = nullptr;
  PillIcon* icon_ = nullptr;
  Gtk::Label* words_ = nullptr;
};

}  // namespace

ConnectPillStack::ConnectPillStack(std::function<void()> modePressed)
    : Gtk::Box(Gtk::Orientation::VERTICAL, kGapPx), modePressed_(std::move(modePressed)) {
  EnsureStackCss();
  // at the right end of the column it shares with the slow-internet pill, the
  // pills on its right edge
  set_halign(Gtk::Align::END);
  set_valign(Gtk::Align::CENTER);
  // nothing to show until the page says so
  set_visible(false);
}

void ConnectPillStack::Apply(const std::vector<pill_stack::Row>& rows) {
  if (drawn_ && pill_stack::SameRows(rows, rows_)) return;
  drawn_ = true;
  std::vector<pill_stack::Style> drawnStyles;
  for (const Slot& slot : slots_) drawnStyles.push_back(slot.style);
  if (!pill_stack::SameShape(drawnStyles, rows)) {
    for (const Slot& slot : slots_) remove(*slot.widget);
    slots_.clear();
    for (const pill_stack::Row& row : rows) {
      Gtk::Widget* widget = Make(row.style);
      append(*widget);
      slots_.push_back(Slot{row.style, widget});
    }
  }
  for (size_t i = 0; i < rows.size(); ++i) Draw(slots_[i], rows[i]);
  rows_ = rows;
  set_visible(!rows.empty());
}

Gtk::Widget* ConnectPillStack::Make(pill_stack::Style style) {
  switch (style) {
    case pill_stack::Style::Control:
      return Gtk::make_managed<ModePill>([this] {
        if (modePressed_) modePressed_();
      });
    case pill_stack::Style::Status:
      return Gtk::make_managed<StatusPill>();
    case pill_stack::Style::Notice:
      return Gtk::make_managed<KillSwitchNotice>();
  }
  return Gtk::make_managed<StatusPill>();
}

void ConnectPillStack::Draw(const Slot& slot, const pill_stack::Row& row) {
  switch (slot.style) {
    case pill_stack::Style::Control:
      static_cast<ModePill*>(slot.widget)->Draw(row);
      return;
    case pill_stack::Style::Status:
      static_cast<StatusPill*>(slot.widget)->Draw(row);
      return;
    case pill_stack::Style::Notice:
      static_cast<KillSwitchNotice*>(slot.widget)->SetWords(Words(row.label), Words(row.accessible));
      return;
  }
}

ConnectPillToast::ConnectPillToast() {
  // A status to assistive tech, named by its words. The role can only be set
  // before the accessible state is first touched.
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  EnsureStackCss();
  set_layout_manager(Gtk::BinLayout::create());
  // a readout over the connect shape: a press goes to the shape under it
  set_can_target(false);
  set_visible(false);
  label_ = Gtk::make_managed<Gtk::Label>();
  label_->add_css_class("ur-pill-toast");
  label_->set_wrap(true);
  label_->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  label_->set_xalign(0);
  kit::MarkDecorative(*label_);
  label_->set_parent(*this);
}

ConnectPillToast::~ConnectPillToast() {
  // the hide's timeout calls back into the toast
  hide_.disconnect();
  if (label_) label_->unparent();
}

void ConnectPillToast::Show(const std::string& toastKey) {
  const Glib::ustring words = Words(pill_stack::KeyText(toastKey));
  if (words.empty()) return;
  label_->set_text(words);
  kit::SetAccessibleLabel(*this, words);
  set_visible(true);
  // spoken where GTK can (4.14 and later), while the page is on screen
#if GTK_CHECK_VERSION(4, 14, 0)
  if (get_mapped()) {
    gtk_accessible_announce(GTK_ACCESSIBLE(gobj()), words.c_str(),
                            GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
  }
#endif
  hide_.disconnect();
  hide_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        // a one-shot that removes itself by returning false: its handle is
        // dropped, never disconnected from inside its own slot
        hide_ = sigc::connection();
        set_visible(false);
        return false;
      },
      static_cast<unsigned>(urnet::ConnectPillToastMillis));
}

}  // namespace urnw
