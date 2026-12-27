// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/DocumentParts.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/LinkSheet.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kDocumentCss = R"CSS(
.ur-doc textview, .ur-doc textview > text { background: none; color: $text; }
.ur-doc .ur-doc-h1 { font-size: 21pt; font-weight: 500; }
.ur-doc .ur-doc-h2 { font-size: 18pt; font-weight: 500; }
.ur-doc .ur-doc-h3 { font-size: 15pt; font-weight: 500; }
.ur-doc .ur-doc-h4 { font-size: 13.5pt; font-weight: 500; }
.ur-doc .ur-doc-h5, .ur-doc .ur-doc-h6 { font-size: 12pt; font-weight: 500; }
.ur-doc-code { background-color: $liftHover; border-radius: 6px; padding: 8px 12px; }
.ur-doc-quote { background-color: $controlLine; min-width: 3px; }
.ur-doc-cell { border: 1px solid $controlLine; padding: 4px 8px; }
.ur-doc-chosen { background-color: alpha($blue, 0.25); }
.ur-doc-tools button { min-height: 28px; padding: 0 8px; }
.ur-doc-tools button:checked { background-color: $liftPress; }
)CSS";

constexpr const char* kChosenTag = "chosen";

int CharactersIn(const std::string& text, size_t bytes) {
  return static_cast<int>(g_utf8_pointer_to_offset(text.c_str(), text.c_str() + bytes));
}

}  // namespace

void EnsureDocumentCss() {
  static bool installed = false;
  if (std::exchange(installed, true)) return;
  theme::AddStylesheet(kDocumentCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 5);
}

std::optional<Bounds> BoundsIn(Gtk::Widget& widget, const Gtk::Widget& holder) {
  graphene_rect_t rect;
  if (!gtk_widget_compute_bounds(widget.gobj(), const_cast<GtkWidget*>(holder.gobj()), &rect))
    return std::nullopt;
  return Bounds{rect.origin.x, rect.origin.y, rect.size.width, rect.size.height};
}

Glib::RefPtr<Gdk::Texture> TextureOf(const FileBytes& content) {
  if (content.empty()) return {};
  try {
    return Gdk::Texture::create_from_bytes(Glib::Bytes::create(content.data(), content.size()));
  } catch (const Glib::Error&) {
    return {};
  }
}

void OpenMenuAt(Gtk::Widget& over, double x, double y, const std::vector<Action>& actions) {
  if (actions.empty()) return;
  auto menu = Gio::Menu::create();
  auto group = Gio::SimpleActionGroup::create();
  for (size_t i = 0; i < actions.size(); ++i) {
    const std::string name = "a" + std::to_string(i);
    auto item = group->add_action(name, [run = actions[i].run] {
      if (run) run();
    });
    item->set_enabled(actions[i].enabled);
    menu->append(actions[i].label, "place." + name);
  }
  auto* popover = Gtk::make_managed<Gtk::PopoverMenu>(menu);
  popover->insert_action_group("place", group);
  popover->set_parent(over);
  popover->set_has_arrow(false);
  popover->set_pointing_to(Gdk::Rectangle(static_cast<int>(x), static_cast<int>(y), 1, 1));
  // what was chosen runs after it closed, so it goes a moment later
  popover->signal_closed().connect([popover] {
    Glib::signal_idle().connect_once([popover] { popover->unparent(); });
  });
  popover->popup();
}

ChoiceButton::ChoiceButton(const Glib::ustring& name) : name_(name) {
  add_css_class("ur-sc-button-text");
  set_valign(Gtk::Align::CENTER);
  set_always_show_arrow(true);
}

void ChoiceButton::Show(const Glib::ustring& label, const std::vector<Action>& actions) {
  std::string now = label.raw();
  for (const Action& action : actions)
    now += "\n" + action.label.raw() + (action.enabled ? "+" : "-") +
           (action.checked.value_or(false) ? "x" : "");
  if (now == shown_) return;
  shown_ = now;
  auto menu = Gio::Menu::create();
  auto group = Gio::SimpleActionGroup::create();
  for (size_t i = 0; i < actions.size(); ++i) {
    const std::string name = "a" + std::to_string(i);
    const auto run = [run = actions[i].run] {
      if (run) run();
    };
    auto item = actions[i].checked ? group->add_action_bool(name, run, *actions[i].checked)
                                   : group->add_action(name, run);
    item->set_enabled(actions[i].enabled);
    menu->append(actions[i].label, "choice." + name);
  }
  insert_action_group("choice", group);
  set_menu_model(menu);
  set_label(label);
  kit::SetAccessibleLabel(*this, name_ + ": " + label);
}

void AskFileLink(Gtk::Widget& over, const std::string& target) {
  // one at a time; it goes with its own closing
  static auto* const open = new burner::SheetSlot<burner::LinkSheet>;
  if (!target.empty()) open->Open({}, over, target, std::string());
}

namespace {

class TextSheet : public Sheet {
 public:
  TextSheet(Gtk::Widget& over, const TextAsk& ask, std::function<void(const std::string&)> run)
      : Sheet(over, ask.title) {
    entry_.set_text(ask.text);
    entry_.set_placeholder_text(ask.name);
    entry_.set_activates_default(true);
    entry_.add_css_class("ur-sc-field");
    kit::SetAccessibleLabel(entry_, ask.name);
    column().append(entry_);
    if (ask.other) {
      auto* other = MakeButton(ButtonKind::Text, {ask.other->label, [this, run = ask.other->run] {
                                                    if (run) run();
                                                    close();
                                                  }, ask.other->danger});
      other->set_halign(Gtk::Align::START);
      column().append(*other);
    }
    SetFoot({ask.act, [this, run = std::move(run)] {
               run(entry_.get_text().raw());
               close();
             }});
    const auto fits = [this, empty = ask.mayBeEmpty] {
      if (primary()) primary()->set_sensitive(empty || entry_.get_text_length() > 0);
    };
    entry_.signal_changed().connect(fits);
    fits();
    set_focus(entry_);
  }

 private:
  Gtk::Entry entry_;
};

}  // namespace

void AskText(Gtk::Widget& over, const TextAsk& ask, std::function<void(const std::string&)> run) {
  static auto* const open = new burner::SheetSlot<TextSheet>;
  open->Open({}, over, ask, std::move(run));
}

// ---- a text with marks -----------------------------------------------------------------

MarkedField::MarkedField(Acts acts)
    : acts_(std::move(acts)),
      typing_([this](int64_t start, int64_t end, const std::string& text) {
        if (acts_.edit) acts_.edit(start, end, text);
      }) {
  set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
  set_accepts_tab(false);
  set_hexpand(true);
  auto buffer = get_buffer();
  // the controller keeps what can be undone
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
  buffer->signal_mark_set().connect(
      [this](const Gtk::TextBuffer::iterator&, const Glib::RefPtr<Gtk::TextBuffer::Mark>& mark) {
        const auto name = mark->get_name();
        if (!taking_ && (name == "insert" || name == "selection_bound")) Moved();
      });
  property_has_focus().signal_changed().connect([this] {
    if (has_focus()) Moved();
  });

  auto keys = Gtk::EventControllerKey::create();
  keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  keys->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType state) {
        return acts_.key && acts_.key(key, state);
      },
      false);
  add_controller(keys);

  auto press = Gtk::GestureClick::create();
  press->signal_released().connect([this](int count, double x, double y) {
    if (count != 1 || hasSelection() || links_.empty()) return;
    const int64_t at = At(static_cast<int>(x), static_cast<int>(y));
    for (const auto& link : links_) {
      if (at < link.start || at >= link.end) continue;
      if (acts_.link) acts_.link(link.target);
      return;
    }
  });
  add_controller(press);
}

MarkedField::~MarkedField() { moving_.disconnect(); }

void MarkedField::Moved() {
  if (moving_.connected()) return;
  moving_ = Glib::signal_idle().connect([this] {
    if (!has_focus() || !acts_.moved) return false;
    Gtk::TextBuffer::iterator start;
    Gtk::TextBuffer::iterator end;
    if (!get_buffer()->get_selection_bounds(start, end))
      start = end = get_buffer()->get_insert()->get_iter();
    acts_.moved(typing_.offsets().ToUnits(start.get_offset()),
                typing_.offsets().ToUnits(end.get_offset()));
    return false;
  });
}

std::string MarkedField::text() const {
  auto buffer = const_cast<MarkedField*>(this)->get_buffer();
  // a picture in it stands as its own letter
  return buffer->get_slice(buffer->begin(), buffer->end(), true).raw();
}

void MarkedField::Take(const std::string& sdkText, const std::optional<urnet::FileMarkList>& marks) {
  std::string text = sdkText;
  std::replace(text.begin(), text.end(), '\0', ' ');
  auto buffer = get_buffer();
  const std::string held = this->text();
  taking_ = true;
  if (held != text) {
    const int64_t at = cursor();
    const TextPart part = DifferingPart(held, text);
    const int start = CharactersIn(held, part.start);
    if (part.endOfOld > part.start) {
      buffer->erase(buffer->get_iter_at_offset(start),
                    buffer->get_iter_at_offset(CharactersIn(held, part.endOfOld)));
    }
    if (part.endOfNew > part.start) {
      buffer->insert(buffer->get_iter_at_offset(start),
                     text.substr(part.start, part.endOfNew - part.start));
    }
    typing_.Reset(text);
    buffer->place_cursor(buffer->get_iter_at_offset(typing_.offsets().FromUnits(at)));
    marksShown_.clear();
  }
  DrawMarks(marks);
  taking_ = false;
}

Glib::RefPtr<Gtk::TextTag> MarkedField::TagOf(const std::string& kind) {
  auto table = get_buffer()->get_tag_table();
  if (auto tag = table->lookup(kind)) return tag;
  auto tag = Gtk::TextTag::create(kind);
  const auto color = [](const Rgba& of) {
    Gdk::RGBA rgba;
    rgba.set_rgba(of.r, of.g, of.b, 1);
    return rgba;
  };
  if (kind == urnet::FileMarkBold) tag->property_weight() = PANGO_WEIGHT_BOLD;
  if (kind == urnet::FileMarkItalic) tag->property_style() = Pango::Style::ITALIC;
  if (kind == urnet::FileMarkStrike) tag->property_strikethrough() = true;
  if (kind == urnet::FileMarkUnderline) tag->property_underline() = Pango::Underline::SINGLE;
  if (kind == urnet::FileMarkCode) tag->property_family() = "monospace";
  if (kind == urnet::FileMarkLink) {
    tag->property_underline() = Pango::Underline::SINGLE;
    tag->property_foreground_rgba() = color(Rgba(kUrAccent));
  }
  if (kind == urnet::FileMarkKept) {
    tag->property_editable() = false;
    tag->property_foreground_rgba() = color(Rgba(kUrTextFaint));
  }
  if (kind == kChosenTag) {
    auto tint = color(Rgba(kUrElectricBlue));
    tint.set_alpha(0.35F);
    tag->property_background_rgba() = tint;
  }
  table->add(tag);
  return tag;
}

void MarkedField::DrawMarks(const std::optional<urnet::FileMarkList>& marks) {
  const auto& all = ValuesOf(marks);
  std::string now = "marks";
  for (const auto& mark : all)
    now += "\n" + mark.kind_id + " " + std::to_string(mark.start) + " " +
           std::to_string(mark.end) + " " + mark.target;
  if (now == marksShown_) return;
  marksShown_ = now;
  auto buffer = get_buffer();
  buffer->remove_all_tags(buffer->begin(), buffer->end());
  links_.clear();
  for (const auto& mark : all) {
    const int from = typing_.offsets().FromUnits(mark.start);
    const int to = typing_.offsets().FromUnits(mark.end);
    if (mark.kind_id == urnet::FileMarkPicture) {
      if (mark.target.empty() || !acts_.picture) continue;
      acts_.picture(mark.target, [this, from, now, alive = std::weak_ptr<bool>(alive_)](
                                     const FileBytes& content) {
        if (alive.expired() || now != marksShown_) return;
        auto picture = TextureOf(content);
        if (!picture) return;
        auto held = get_buffer();
        taking_ = true;
        auto at = held->erase(held->get_iter_at_offset(from), held->get_iter_at_offset(from + 1));
        held->insert_paintable(at, picture);
        taking_ = false;
      });
      continue;
    }
    if (mark.kind_id == urnet::FileMarkLink && !mark.target.empty()) links_.push_back(mark);
    buffer->apply_tag(TagOf(mark.kind_id), buffer->get_iter_at_offset(from),
                      buffer->get_iter_at_offset(to));
  }
}

void MarkedField::GoTo(int64_t at) {
  auto buffer = get_buffer();
  grab_focus();
  buffer->place_cursor(buffer->get_iter_at_offset(typing_.offsets().FromUnits(at)));
}

void MarkedField::Mark(int64_t start, int64_t end) {
  auto buffer = get_buffer();
  buffer->select_range(buffer->get_iter_at_offset(typing_.offsets().FromUnits(end)),
                       buffer->get_iter_at_offset(typing_.offsets().FromUnits(start)));
}

void MarkedField::SetChosen(int64_t start, int64_t end) {
  auto buffer = get_buffer();
  const auto tag = TagOf(kChosenTag);
  buffer->remove_tag(tag, buffer->begin(), buffer->end());
  if (end > start)
    buffer->apply_tag(tag, buffer->get_iter_at_offset(typing_.offsets().FromUnits(start)),
                      buffer->get_iter_at_offset(typing_.offsets().FromUnits(end)));
}

int64_t MarkedField::cursor() const {
  auto buffer = const_cast<MarkedField*>(this)->get_buffer();
  return typing_.offsets().ToUnits(buffer->get_insert()->get_iter().get_offset());
}

int64_t MarkedField::length() const {
  auto buffer = const_cast<MarkedField*>(this)->get_buffer();
  return typing_.offsets().ToUnits(buffer->get_char_count());
}

bool MarkedField::hasSelection() const {
  return const_cast<MarkedField*>(this)->get_buffer()->get_has_selection();
}

int64_t MarkedField::At(int x, int y) {
  int left = 0;
  int top = 0;
  window_to_buffer_coords(Gtk::TextWindowType::WIDGET, x, y, left, top);
  Gtk::TextBuffer::iterator at;
  int within = 0;
  get_iter_at_position(at, within, left, top);
  return typing_.offsets().ToUnits(at.get_offset() + within);
}

bool MarkedField::inFirstLine() {
  auto at = get_buffer()->get_insert()->get_iter();
  return !backward_display_line(at);
}

bool MarkedField::inLastLine() {
  auto at = get_buffer()->get_insert()->get_iter();
  return !forward_display_line(at);
}

// ---- words -----------------------------------------------------------------------------

std::string FileReadOnlyWords(const std::string& id) {
  if (id == "too_large") return T_("file_doc_read_only_too_large", "Too large to edit here");
  if (id == "password") return T_("file_doc_read_only_password",
                                  "Protected with a password, so it can’t be edited here");
  if (id == "signed") return T_("file_doc_read_only_signed",
                                "Digitally signed. A change would break the signature.");
  if (id == "damaged") return T_("file_doc_read_only_damaged",
                                 "This file is damaged or isn’t what its name says.");
  if (id == "form") return T_("file_doc_read_only_form",
                              "Only Adobe’s own app can fill in this form.");
  if (id == "picture") return T_("file_doc_read_only_picture",
                                 "This device can’t open pictures of this kind.");
  return {};
}

std::string FileRefusedWords(const std::string& id) {
  if (id == "kept") return T_("file_doc_refused_kept",
                              "That part of the file can’t be changed here.");
  if (id == "shape") return T_("file_doc_refused_shape",
                               "Rows or columns can’t change there: a table, a pivot table or "
                               "a formula for several cells needs them.");
  if (id == "value") return T_("file_doc_refused_value",
                               "That doesn’t fit here. Check what you typed.");
  if (id == "too_large") return T_("file_doc_refused_too_large",
                                   "The file would become too large to edit here.");
  if (id == "name") return T_("file_doc_refused_name",
                              "That name is taken or has a sign that names can’t have.");
  if (id == "letters") return T_("file_doc_refused_letters",
                                 "This form has no font for those letters.");
  if (id == "gone") return T_("file_doc_refused_gone", "That part of the file is no longer there.");
  return T_("file_doc_refused_kept", "That part of the file can’t be changed here.");
}

std::string FileKeptWords(const std::string& id) {
  if (id == "charts") return T_("file_doc_kept_charts", "charts");
  if (id == "pivots") return T_("file_doc_kept_pivots", "pivot tables");
  if (id == "macros") return T_("file_doc_kept_macros", "macros (never run)");
  if (id == "comments") return T_("file_doc_kept_comments", "comments");
  if (id == "changes") return T_("file_doc_kept_changes", "tracked changes");
  if (id == "conditional") return T_("file_doc_kept_conditional", "conditional formatting");
  if (id == "validation") return T_("file_doc_kept_validation", "rules for cells");
  if (id == "drawings") return T_("file_doc_kept_drawings", "drawings");
  if (id == "headers") return T_("file_doc_kept_headers", "headers and footers");
  if (id == "notes") return T_("file_doc_kept_notes", "footnotes");
  if (id == "fields") return T_("file_doc_kept_fields", "fields");
  if (id == "scripts") return T_("file_doc_kept_scripts", "scripts (never run)");
  return T_("file_doc_kept_other", "other parts");
}

std::string FileKeptLine(const std::vector<std::string>& ids) {
  std::string names;
  for (const std::string& id : ids) names += (names.empty() ? "" : ", ") + FileKeptWords(id);
  return Format(T_("file_doc_kept", "Also in this file, unchanged: {}"), names);
}

std::string FileRowWords(const std::string& kind, int64_t level) {
  if (kind == urnet::FileRowHeading)
    return Format(T_("file_doc_row_heading", "Heading {}"), CountText(level));
  if (kind == urnet::FileRowBullet) return T_("file_doc_row_bullet", "List");
  if (kind == urnet::FileRowNumber) return T_("file_doc_row_number", "Numbered list");
  if (kind == urnet::FileRowCheck) return T_("file_doc_row_check", "Checklist");
  if (kind == urnet::FileRowCode) return T_("file_doc_row_code", "Code");
  if (kind == urnet::FileRowTable) return T_("file_doc_row_table", "Table");
  if (kind == urnet::FileRowLine) return T_("file_doc_row_line", "Line");
  if (kind == urnet::FileRowPicture) return T_("file_doc_row_picture", "Picture");
  return T_("file_doc_row_text", "Text");
}

std::string FileStyleWords(const std::string& kind) {
  if (kind == urnet::FileMarkBold) return T_("file_doc_style_bold", "Bold");
  if (kind == urnet::FileMarkItalic) return T_("file_doc_style_italic", "Italic");
  if (kind == urnet::FileMarkStrike) return T_("file_doc_style_strike", "Strikethrough");
  if (kind == urnet::FileMarkUnderline) return T_("file_doc_style_underline", "Underline");
  if (kind == urnet::FileMarkCode) return T_("file_doc_style_code", "Code");
  return T_("file_doc_style_link", "Link");
}

std::string FileColorWords(size_t at) {
  switch (at) {
    case 0:
      return T_("file_doc_color_red", "Red");
    case 1:
      return T_("file_doc_color_yellow", "Yellow");
    case 2:
      return T_("file_doc_color_green", "Green");
    case 3:
      return T_("file_doc_color_blue", "Blue");
    case 4:
      return T_("file_doc_color_black", "Black");
    default:
      return T_("file_doc_color_white", "White");
  }
}

std::string FileWidthWords(size_t at) {
  if (at == 0) return T_("file_doc_width_thin", "Thin");
  if (at == 1) return T_("file_doc_width_middle", "Medium");
  return T_("file_doc_width_wide", "Wide");
}

std::string FileMarkWords(const std::string& kind) {
  if (kind == urnet::FilePicturePen) return T_("file_doc_pen", "Pen");
  if (kind == urnet::FilePictureHighlight) return T_("file_doc_highlight", "Highlight");
  if (kind == urnet::FilePictureArrow) return T_("file_doc_arrow", "Arrow");
  if (kind == urnet::FilePictureBox) return T_("file_doc_box", "Box");
  return T_("file_doc_blur", "Blur");
}

}  // namespace urnw::sidecar::bot
