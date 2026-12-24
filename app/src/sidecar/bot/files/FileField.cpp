// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/FileField.hpp"

#include <algorithm>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemePalette.hpp"
#include "sidecar/Kit.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int kNumberGap = 8;

int CharactersIn(const std::string& text, size_t bytes) {
  return static_cast<int>(g_utf8_pointer_to_offset(text.c_str(), text.c_str() + bytes));
}

}  // namespace

FileField::FileField(Typed typed)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0),
      typed_(std::move(typed)),
      typing_([this](int64_t start, int64_t end, const std::string& text) {
        const int cursor = text_.get_buffer()->get_insert()->get_iter().get_offset();
        typed_(start, end, text, typing_.offsets().ToUnits(cursor));
      }) {
  text_.add_css_class("ur-sc-code");
  text_.set_monospace(true);
  text_.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
  text_.set_accepts_tab(true);
  text_.set_top_margin(12);
  text_.set_bottom_margin(12);
  text_.set_left_margin(4);
  text_.set_right_margin(12);
  // a file's lines start at the left in every language
  text_.set_direction(Gtk::TextDirection::LTR);
  text_.set_input_hints(Gtk::InputHints::NO_SPELLCHECK | Gtk::InputHints::NO_EMOJI);
  text_.set_editable(false);

  auto buffer = text_.get_buffer();
  // the controller keeps what can be undone, a draft's as well
  buffer->set_enable_undo(false);
  buffer->signal_insert().connect(
      [this](const Gtk::TextBuffer::iterator& end, const Glib::ustring& text, int) {
        if (taking_) return;
        typing_.Inserted(end.get_offset() - static_cast<int>(text.size()), text.raw());
      });
  buffer->signal_erase().connect(
      [this](const Gtk::TextBuffer::iterator& from, const Gtk::TextBuffer::iterator& to) {
        if (!taking_) typing_.Erased(from.get_offset(), to.get_offset());
      },
      false);
  buffer->signal_begin_user_action().connect([this] { typing_.Begin(); });
  buffer->signal_end_user_action().connect([this] { typing_.End(); });
  buffer->signal_changed().connect([this] {
    MeasureNumbers();
    numbers_.queue_draw();
  });

  numbers_.add_css_class("ur-sc-code");
  numbers_.set_draw_func(
      [this](const Cairo::RefPtr<Cairo::Context>& cr, int width, int) { DrawNumbers(cr, width); });
  kit::MarkDecorative(numbers_);
  text_.set_gutter(Gtk::TextWindowType::LEFT, numbers_);
  scroller_.set_child(text_);
  scroller_.set_vexpand(true);
  scroller_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller_.add_css_class("ur-sc-field");
  scroller_.get_vadjustment()->signal_value_changed().connect([this] { numbers_.queue_draw(); });
  scroller_.get_vadjustment()->signal_changed().connect([this] { numbers_.queue_draw(); });
  append(scroller_);
  text_.signal_map().connect([this] {
    if (within_ >= 0) ShowCursor(within_);
  });
  MeasureNumbers();
}

// The numbers draw from the text, so they go first.
FileField::~FileField() {
  measured_.disconnect();
  text_.unset_gutter(Gtk::TextWindowType::LEFT);
}

void FileField::Take(const std::string& sdkText, int64_t cursor) {
  std::string text = sdkText;
  unwritable_ = text.find('\0') != std::string::npos;
  if (unwritable_) {
    text.clear();
    for (const char each : sdkText) {
      if (each) {
        text += each;
      } else {
        text += "\xef\xbf\xbd";
      }
    }
  }
  auto buffer = text_.get_buffer();
  const std::string held = buffer->get_text(true).raw();
  const TextPart part = DifferingPart(held, text);
  taking_ = true;
  const int start = CharactersIn(held, part.start);
  if (part.endOfOld > part.start) {
    buffer->erase(buffer->get_iter_at_offset(start),
                  buffer->get_iter_at_offset(CharactersIn(held, part.endOfOld)));
  }
  if (part.endOfNew > part.start) {
    buffer->insert(buffer->get_iter_at_offset(start),
                   text.substr(part.start, part.endOfNew - part.start));
  }
  taking_ = false;
  typing_.Reset(text);
  buffer->place_cursor(buffer->get_iter_at_offset(typing_.offsets().FromUnits(cursor)));
  ShowCursor(0.1);
  SetEditable(editable_);
}

void FileField::SetEditable(bool editable) {
  editable_ = editable;
  text_.set_editable(editable && !unwritable_);
}

void FileField::Select(int64_t start, int64_t length) {
  auto buffer = text_.get_buffer();
  const auto from = buffer->get_iter_at_offset(typing_.offsets().FromUnits(start));
  const auto to = buffer->get_iter_at_offset(typing_.offsets().FromUnits(start + length));
  buffer->select_range(to, from);
  ShowCursor(0.2);
}

// Before the text has its width a line's place is a guess, and the page went there. After
// that GTK measures a long text piece by piece, and until the last one it only notes where
// to go. An idle of a lower priority than its own comes when all is measured.
void FileField::ShowCursor(double within) {
  within_ = within;
  measured_.disconnect();
  scrolling_.Once(text_, [this] {
    measured_ = Glib::signal_idle().connect(
        [this] {
          text_.scroll_to(text_.get_buffer()->get_insert(), std::exchange(within_, -1));
          return false;
        },
        Glib::PRIORITY_LOW);
  });
}

void FileField::GoToLine(int64_t line) {
  auto buffer = text_.get_buffer();
  const auto last = static_cast<int64_t>(buffer->get_line_count());
  buffer->place_cursor(
      buffer->get_iter_at_line(static_cast<int>(std::clamp<int64_t>(line, 1, last) - 1)));
  text_.scroll_to(buffer->get_insert(), 0.2);
}

void FileField::MeasureNumbers() {
  const std::string last = std::to_string(text_.get_buffer()->get_line_count());
  if (last.size() == digits_) return;
  digits_ = last.size();
  int width = 0;
  int height = 0;
  numbers_.create_pango_layout(InOwnDigits(std::string(digits_, '0')))
      ->get_pixel_size(width, height);
  numbers_.set_content_width(width + 2 * kNumberGap);
}

// The lines in sight alone.
void FileField::DrawNumbers(const Cairo::RefPtr<Cairo::Context>& cr, int width) {
  Gdk::Rectangle seen;
  text_.get_visible_rect(seen);
  auto buffer = text_.get_buffer();
  Gtk::TextBuffer::iterator at;
  int top = 0;
  text_.get_line_at_y(at, seen.get_y(), top);
  const Rgba faint(kUrTextFaint);
  cr->set_source_rgba(faint.r, faint.g, faint.b, 1);
  for (int line = at.get_line(); line < buffer->get_line_count(); ++line) {
    int y = 0;
    int height = 0;
    text_.get_line_yrange(buffer->get_iter_at_line(line), y, height);
    if (y > seen.get_y() + seen.get_height()) break;
    int left = 0;
    int above = 0;
    text_.buffer_to_window_coords(Gtk::TextWindowType::LEFT, 0, y, left, above);
    auto number = numbers_.create_pango_layout(CountText(line + 1));
    int numberWidth = 0;
    int numberHeight = 0;
    number->get_pixel_size(numberWidth, numberHeight);
    cr->move_to(width - numberWidth - kNumberGap, above);
    number->show_in_cairo_context(cr);
  }
}

}  // namespace urnw::sidecar::bot
