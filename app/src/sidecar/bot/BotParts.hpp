// What the Bot's screens draw with beside the kit: words that are shown whole, a
// finding of a reviewer, a field for an answer, a row of actions with their menu at
// its end, and the few colours of a terminal. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"

namespace urnw::sidecar::bot {

// The colours the kit has no word for: a tool's name, and lines added and removed.
void EnsureBotCss();

// Words that wrap and are never cut, in a class of the kit's. From another person or
// a machine they go through SanitizeExternalDisplayText first.
Gtk::Label* MakeWords(const Glib::ustring& text, const char* style = "ur-sc-body",
                      bool selectable = false);
// The same from outside the app, to be selected.
Gtk::Label* MakeOutside(const std::string& text, const char* style = "ur-sc-body");

// A command, a request or an output exactly, on its own ground: every line of it.
Gtk::Label* MakeExact(const std::string& text);

// Sets a label that a snapshot draws again, and leaves one that says it already.
void SetWords(Gtk::Label& label, const Glib::ustring& text);

// A card's actions: the first in view, going to the next line where they don't fit
// beside each other, and the rest in a menu at the end of the line, so none moves as
// others come and go. A button stays the same widget while its action is the same, and
// the focus with it. Hidden without any.
class ActionLine : public Gtk::Widget {
 public:
  explicit ActionLine(ButtonKind lead = ButtonKind::Secondary, size_t inView = 2);
  ~ActionLine() override;
  // `even`: answers of one weight, such as Deny and Approve, none of which is pushed on
  // the person. All are outlined, and where they don't fit beside each other they
  // stand under one another, each as wide as the line.
  void Set(std::vector<Action> actions, bool even = false);

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  void Run(size_t index);
  // the height the buttons take in `width`, and their places where `place` is set
  int Wrap(int width, bool place) const;

  const ButtonKind lead_;
  const size_t inView_;
  bool even_ = false;
  std::vector<Action> actions_;
  std::vector<Gtk::Button*> buttons_;
  Gtk::MenuButton* menu_ = nullptr;
};

// Something waits on the person: the kit's outlined card, whose parts a snapshot sets
// again. All of what is decided stands over the actions, whole.
class AttentionCard : public Gtk::Box {
 public:
  explicit AttentionCard(ButtonKind lead = ButtonKind::Secondary);
  // `text` in sentences, and `command` exactly; "" for none of either.
  void Show(const Glib::ustring& title, const Glib::ustring& text, const std::string& command,
            std::vector<Action> actions, bool even = false);

 private:
  Gtk::Label title_;
  Gtk::Label* text_ = nullptr;
  Gtk::Label* command_ = nullptr;
  ActionLine actions_;
};

// Something under a card that was not taken, said to a screen reader as it comes.
class FailedLine : public Gtk::Label {
 public:
  FailedLine();
  void Show(const Glib::ustring& words);  // "" for none
};

// What a reviewer found: the finding first, then what was checked and what the
// finding rests on, each with its label. One without words has no line.
Gtk::Widget* MakeFinding(const std::string& finding, const std::string& criterion,
                         const std::string& evidence);

// Whether an input method holds a word that isn't in the field's text yet.
void OnHalfTyped(Gtk::TextView& field, std::function<void(bool typing)> changed);

// A field for an answer of the person's own words, of up to six lines. What they type
// goes to the controller, and only a text that did not come from here replaces it.
class AnswerField : public Gtk::Box {
 public:
  AnswerField(const Glib::ustring& name, std::function<void(const std::string&)> onChange);
  void Set(const std::string& text);

 private:
  void ShowHint();

  Gtk::TextView text_;
  Gtk::Label hint_;
  std::string told_;
  bool setting_ = false;
};

// The page's column, for something over its rows that does not scroll with them.
Gtk::Widget* InColumn(Gtk::Widget& content);

// Holds one widget at its own size, and says how large it is each time that changes.
class SizeWatch : public Gtk::Widget {
 public:
  explicit SizeWatch(Gtk::Widget& child);
  ~SizeWatch() override;
  std::function<void()> onSize;  // once the page has been laid out

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  Gtk::Widget& child_;
  int width_ = -1;
  int height_ = -1;
  sigc::connection telling_;
};

// "4 min", "1h 20m": how long something takes or has taken.
std::string WaitText(int64_t millis);
// "3:40 PM", with its day where that is not today. "" for 0.
std::string ClockText(int64_t atMillis);
// "119,000", as this machine's locale groups a number.
std::string CountText(int64_t count);
// "90%", as the locale writes one.
std::string PercentText(int64_t percent);

}  // namespace urnw::sidecar::bot
