// What Account's own pages are made of beside the kit: a line to type in, a code for
// another device's camera, and the one sheet in which an act is asked for, sent and told
// of. Free of the SDK.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/InSight.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"

namespace urnw::sidecar::account {

// A line to type in, under its label, and what is wrong with it. What is typed is the
// person's from its first letter on: what a controller makes of it never moves the cursor.
class LineField : public Gtk::Box {
 public:
  // Exact is a name or an amount that goes on as it is typed, left to right, and Amount one
  // with a keyboard of digits and a decimal mark, where the screen has the keyboard.
  enum class Kind { Text, Address, Email, Number, Exact, Amount, Secret };
  explicit LineField(const Glib::ustring& label, Kind kind = Kind::Text);

  std::function<void(const std::string& text)> onEdit;
  std::function<void()> onLeave;  // with something typed
  std::function<void()> onEnter;

  std::string text() const { return entry_.get_text(); }
  void Clear();
  void Fill(const std::string& text);
  // What counts while nothing is typed.
  void SetPlaceholder(const Glib::ustring& text) { entry_.set_placeholder_text(text); }
  // Marked as wrong, with why where there are words for it.
  void SetWrong(bool wrong, const Glib::ustring& why = {});

 private:
  void Edited();

  Gtk::Entry entry_;
  Gtk::Label why_;
  const Kind kind_;
  bool filling_ = false;
};

// A secret to type in, dots until the person looks: in GTK's own password buffer, which
// overwrites what it drops, written left to right, and nothing for an input method to learn.
Gtk::PasswordEntry* MakeSecretEntry(const Glib::ustring& name);

// Dark on light for a camera, in either look. Hidden where the text is too long for a code.
class CodePicture : public Gtk::DrawingArea {
 public:
  CodePicture(const std::string& text, const Glib::ustring& name);
};

// The safety number, as both devices show it: read left to right in every language and never
// in other digits. Hidden for "".
Gtk::Label* MakeSafetyNumber();
void ShowSafetyNumber(Gtk::Label& number, const std::string& lines);

// A row that copies `text`, which is shown only where `shown` says so.
// `taken` hears that the clipboard took it, for what is given once.
void ShowCopyRow(Row& row, const Glib::ustring& name, const std::string& text,
                 const std::string& shown, bool secret,
                 std::function<void()> taken = {});

// An act of a controller that is asked for, sent and told of, in one sheet: `id` is the
// controller's own, and `phase` what the sheet shows of it. It stays while the act is on
// its way, and goes with the page it stands over, with what it was given once.
class ActSheet {
 public:
  explicit ActSheet(Gtk::Widget& over);

  struct Face {
    int64_t id = 0;
    std::string phase;
    Glib::ustring title;
    // beside Cancel; without one there is Done alone. One that `approves` waits until the
    // end of the words of this phase was on screen.
    std::optional<Action> act;
    bool busy = false;
    // Cancel, Done, Escape
    std::function<void()> left;
  };
  // Shows `face`, or nothing. True where its words have to be made: column() is empty then.
  bool Show(const std::optional<Face>& face);
  // As the person's own Cancel, for a button among the words that leads away from it.
  void Leave() {
    if (sheet_) sheet_->close();
  }
  Gtk::Box& column() { return sheet_->column(); }
  Sheet& sheet() { return *sheet_; }

 private:
  void Fill(const Face& face);

  Gtk::Widget& over_;
  std::unique_ptr<Sheet> sheet_;
  std::string shown_;
  std::function<void()> left_;
  std::function<void()> run_;
  Gtk::Button* act_ = nullptr;
  Gtk::Button* leave_ = nullptr;
  bool busy_ = false;
  InSight inSight_;
};

// A quiet line that comes and goes: what stands in the way of a button, or what went
// wrong with it.
class Why : public Gtk::Label {
 public:
  Why();
  void Show(const Glib::ustring& text);  // "" for none
};

// "7 days", in the person's language.
std::string DaysText(int64_t days);
// The last step of a restore from an export, on its page and on the code's.
std::string NewCodeText();

}  // namespace urnw::sidecar::account
