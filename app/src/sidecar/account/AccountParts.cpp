// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/AccountParts.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "CryptoPay.hpp"
#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "PaymentQr.hpp"
#include "sidecar/KitRules.hpp"

namespace urnw::sidecar::account {

// ---- a line to type in -----------------------------------------------------------------

LineField::LineField(const Glib::ustring& label, Kind kind)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 4), kind_(kind) {
  auto* name = Gtk::make_managed<Gtk::Label>(label);
  name->add_css_class("ur-sc-detail");
  name->set_xalign(0);
  name->set_wrap(true);
  append(*name);
  entry_.add_css_class("ur-input");
  entry_.add_css_class("ur-sc-input");
  urnw::kit::SetAccessibleLabel(entry_, label);
  if (kind != Kind::Text) entry_.set_input_hints(Gtk::InputHints::NO_SPELLCHECK);
  // written left to right in every language
  if (kind == Kind::Address || kind == Kind::Email || kind == Kind::Exact ||
      kind == Kind::Amount)
    entry_.set_direction(Gtk::TextDirection::LTR);
  if (kind == Kind::Address) entry_.set_input_purpose(Gtk::InputPurpose::URL);
  if (kind == Kind::Email) entry_.set_input_purpose(Gtk::InputPurpose::EMAIL);
  if (kind == Kind::Number) entry_.set_input_purpose(Gtk::InputPurpose::DIGITS);
  if (kind == Kind::Amount) entry_.set_input_purpose(Gtk::InputPurpose::NUMBER);
  if (kind == Kind::Secret) {
    entry_.set_visibility(false);
    entry_.set_input_purpose(Gtk::InputPurpose::PASSWORD);
  }
  entry_.signal_changed().connect([this] { Edited(); });
  entry_.signal_activate().connect([this] {
    if (onEnter) onEnter();
  });
  auto focus = Gtk::EventControllerFocus::create();
  focus->signal_leave().connect([this] {
    if (onLeave && !entry_.get_text().empty()) onLeave();
  });
  entry_.add_controller(focus);
  append(entry_);
  why_.add_css_class("ur-sc-detail");
  why_.set_xalign(0);
  why_.set_wrap(true);
  why_.set_visible(false);
  append(why_);
}

void LineField::Edited() {
  if (filling_) return;
  const Glib::ustring typed = entry_.get_text();
  if (kind_ == Kind::Number) {
    // typed in any language's digits, and nothing else stays
    constexpr size_t kMostDigits = 7;
    std::string kept;
    for (const gunichar digit : typed) {
      if (g_unichar_isdigit(digit) && kept.size() < kMostDigits)
        kept += static_cast<char>('0' + g_unichar_digit_value(digit));
    }
    if (kept != typed.raw()) {
      // not within the entry's own change, which sets the cursor after it
      Glib::signal_idle().connect_once(sigc::track_object([this, kept] { Fill(kept); }, *this));
    }
    if (onEdit) onEdit(kept);
    return;
  }
  if (onEdit) onEdit(typed);
}

void LineField::Clear() { Fill({}); }

void LineField::Fill(const std::string& text) {
  if (entry_.get_text().raw() == text) return;
  filling_ = true;
  entry_.set_text(text);
  entry_.set_position(-1);
  filling_ = false;
}

void LineField::SetWrong(bool wrong, const Glib::ustring& why) {
  if (wrong) {
    entry_.add_css_class("error");
  } else {
    entry_.remove_css_class("error");
  }
  gtk_accessible_update_state(GTK_ACCESSIBLE(entry_.gobj()), GTK_ACCESSIBLE_STATE_INVALID,
                              wrong ? GTK_ACCESSIBLE_INVALID_TRUE : GTK_ACCESSIBLE_INVALID_FALSE,
                              -1);
  why_.set_text(why);
  why_.set_visible(wrong && !why.empty());
}

Gtk::PasswordEntry* MakeSecretEntry(const Glib::ustring& name) {
  auto* entry = Gtk::make_managed<Gtk::PasswordEntry>();
  entry->set_show_peek_icon(true);
  entry->add_css_class("ur-input");
  entry->add_css_class("ur-sc-input");
  entry->set_direction(Gtk::TextDirection::LTR);
  urnw::kit::SetAccessibleLabel(*entry, name);
  // an input method learns nothing from it, shown or hidden
  if (GtkEditable* inside = gtk_editable_get_delegate(GTK_EDITABLE(entry->gobj()));
      GTK_IS_TEXT(inside)) {
    gtk_text_set_input_hints(
        GTK_TEXT(inside),
        static_cast<GtkInputHints>(GTK_INPUT_HINT_PRIVATE | GTK_INPUT_HINT_NO_SPELLCHECK |
                                   GTK_INPUT_HINT_NO_EMOJI));
  }
  return entry;
}

// ---- a code for a camera ---------------------------------------------------------------

CodePicture::CodePicture(const std::string& text, const Glib::ustring& name) {
  const auto code =
      std::make_shared<const crypto_pay::QrModules>(crypto_pay::EncodePaymentQr(text));
  if (code->count == 0) {
    set_visible(false);
    return;
  }
  const int side = crypto_pay::QrCanvasSide(code->count);
  set_content_width(side);
  set_content_height(side);
  set_halign(Gtk::Align::CENTER);
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_IMG, nullptr);
  urnw::kit::SetAccessibleLabel(*this, name);
  set_draw_func([code](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    const int across = std::min(width, height);
    cr->set_source_rgb(1, 1, 1);
    cr->rectangle(0, 0, across, across);
    cr->fill();
    // whole pixels for a module, or a camera can't read the edges
    const int unit = crypto_pay::QrModulePixels(across, code->count);
    if (unit < 1) return;
    const int drawn = unit * (code->count + 2 * crypto_pay::kQrQuietModules);
    const double from = std::floor((across - drawn) / 2.0) + crypto_pay::kQrQuietModules * unit;
    cr->set_source_rgb(0, 0, 0);
    for (int y = 0; y < code->count; ++y) {
      for (int x = 0; x < code->count; ++x) {
        if (code->Dark(x, y)) cr->rectangle(from + x * unit, from + y * unit, unit, unit);
      }
    }
    cr->fill();
  });
}

Gtk::Label* MakeSafetyNumber() {
  auto* number = MakeParagraph({});
  number->add_css_class("ur-sc-code");
  number->set_direction(Gtk::TextDirection::LTR);
  number->set_halign(Gtk::Align::START);
  number->set_visible(false);
  return number;
}

void ShowSafetyNumber(Gtk::Label& number, const std::string& lines) {
  number.set_text(lines);
  number.set_visible(!lines.empty());
  urnw::kit::SetAccessibleLabel(
      number, std::string(T_("team_wait_number", "Safety number")) + " " + lines);
}

void ShowCopyRow(Row& row, const Glib::ustring& name, const std::string& text,
                 const std::string& shown, bool secret, std::function<void()> taken) {
  row.SetTitle(name);
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetNote(SanitizeExternalDisplayText(shown));
  row.SetAction({T_("copy", "Copy"), [&row, text, secret, taken = std::move(taken)] {
                   if (CopyText(row, text, secret) && taken) taken();
                 }});
}

// ---- an act ----------------------------------------------------------------------------

ActSheet::ActSheet(Gtk::Widget& over)
    : over_(over), inSight_(over, [this](bool shown) {
        if (!shown) Show(std::nullopt);
      }) {}

bool ActSheet::Show(const std::optional<Face>& face) {
  if (!face) {
    // the page's own change, so nobody is told
    left_ = {};
    run_ = {};
    act_ = leave_ = nullptr;
    shown_.clear();
    sheet_.reset();
    return false;
  }
  left_ = face->left;
  run_ = face->act ? face->act->run : std::function<void()>();
  busy_ = face->busy;
  const std::string shows = std::to_string(face->id) + " " + face->phase;
  const bool made = shown_ != shows;
  if (made) {
    const std::string act = std::to_string(face->id) + " ";
    if (shown_.compare(0, act.size(), act) != 0) sheet_.reset();
    shown_ = shows;
    Fill(*face);
  }
  if (act_) {
    SetButtonBusy(*act_, busy_);
    // what is still read has another phase than what it is asked with, so its end doesn't count
    sheet_->SetAccept(*act_, face->act->approves ? shown_ : std::string(),
                      face->act->enabled && !busy_);
    leave_->set_sensitive(!busy_);
  }
  return made;
}

// One window for all that is shown of an act, so what comes of it stands where it was
// asked for.
void ActSheet::Fill(const Face& face) {
  const bool opens = !sheet_;
  if (opens) {
    sheet_ = std::make_unique<Sheet>(over_, face.title);
    sheet_->signal_close_request().connect(
        [this] {
          // it isn't known yet what comes of it
          if (busy_ || !sheet_->get_visible()) return true;
          sheet_->set_visible(false);
          if (const auto left = left_) left();
          return true;
        },
        false);
  }
  Gtk::Box& words = sheet_->column();
  // the heading of what waited for its end stands among the words, and stays
  if (!opens) sheet_->SetAccept(*leave_, {}, true);
  while (Gtk::Widget* child = words.get_first_child()) words.remove(*child);
  auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  foot->set_homogeneous(true);
  const auto leave = [this] { sheet_->close(); };
  if (face.act) {
    leave_ = MakeButton(ButtonKind::Secondary, {T_("cancel", "Cancel"), leave});
    Action act = *face.act;
    act.enabled = true;
    act.run = [this] {
      if (const auto run = run_; run && !busy_ && sheet_->isRead()) run();
    };
    act_ = MakeButton(ButtonKind::Primary, act);
  } else {
    act_ = nullptr;
    leave_ = MakeButton(ButtonKind::Primary, {T_("done", "Done"), leave});
  }
  for (Gtk::Button* button : {leave_, act_}) {
    if (!button) continue;
    button->set_hexpand(true);
    WrapButton(*button);
    foot->append(*button);
  }
  sheet_->SetFoot(*foot);
  // closed by the person while something was still to be told
  if (opens || !sheet_->get_visible()) sheet_->present();
}

// ----------------------------------------------------------------------------------------

Why::Why() {
  add_css_class("ur-sc-detail");
  set_xalign(0);
  set_wrap(true);
  set_visible(false);
}

void Why::Show(const Glib::ustring& text) {
  set_text(text);
  set_visible(!text.empty());
}

std::string DaysText(int64_t days) {
  const auto count = static_cast<unsigned long>(std::max<int64_t>(0, days));
  return Format(TN_("days_count", "{} day", "{} days", count), count);
}

std::string NewCodeText() {
  return T_("storage_restore_new_code",
            "Your storage is back, and one step is left. This export held an open request to "
            "let in another device with your 12 words, so somebody else may know them. Create a "
            "new code.");
}

}  // namespace urnw::sidecar::account
