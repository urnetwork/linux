// What the Bot's screens draw with beside the kit: words that are shown whole, a
// finding of a reviewer, a field for an answer, a row of actions with their menu at
// its end, and the few colours of a terminal. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/CodeText.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/SeenToEnd.hpp"

namespace urnw::sidecar {
class GrowingField;
}

namespace urnw::sidecar::bot {

// The colours the kit has no word for: a tool's name, and lines added and removed.
void EnsureBotCss();

// Words that wrap and are never cut, in a class of the kit's. From another person or
// a machine they go through SanitizeExternalDisplayText first.
Gtk::Label* MakeWords(const Glib::ustring& text, const char* style = "ur-sc-body",
                      bool selectable = false);
// The same from outside the app, to be selected.
Gtk::Label* MakeOutside(const std::string& text, const char* style = "ur-sc-body");

// The tabs of code in a label, once it is `text`: each goes on to the next stop of four
// columns. The text keeps them, so what is copied is exact.
void SetCodeTabs(Gtk::Label& label, const std::string& text);

// A command, a request or an output exactly, on its own ground: every line of it.
CodeText* MakeExact(const std::string& text);
// A button that fills its part of a sheet's foot. Its words wrap.
Gtk::Button* FootButtonOf(Gtk::Box& foot, ButtonKind kind, const Glib::ustring& label,
                          std::function<void()> run);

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

// So many lines of the body's text, at the size the person reads.
int LinesHigh(int lines);

// Words over a card's actions. They take the height they need, or what is left of it, two
// lines at the least, and scroll in that; the arrow keys reach what is out of sight then.
// "More below" lies over the last line in view until their end is there, and leads to it.
class GivingWay : public Gtk::Widget {
 public:
  GivingWay();
  ~GivingWay() override;
  Gtk::Box& words() { return words_; }
  void SetName(const Glib::ustring& name);  // for a screen reader
  // All that the words say now. Another request shows from its top, and its end wasn't
  // seen yet.
  void SetRequest(const std::string& request);
  // The last of what is decided on, where more follows it in the words, such as what is
  // chosen from; null for all.
  void SetEnd(Gtk::Widget* end);
  const SeenToEnd& seen() const { return seen_; }
  // what waits for their end is to be dimmed now, or not any more
  std::function<void()> onWaiting;

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  void Look(bool laidOut);
  double End();
  void Lead();

  Gtk::ScrolledWindow scroller_;
  Gtk::Box words_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Button* more_ = nullptr;
  Gtk::Widget* end_ = nullptr;
  std::string request_;
  SeenToEnd seen_;
  int cut_ = 0;  // where "More below" begins, in the view
  bool waiting_ = false;
  bool allocates_ = false;
  sigc::connection moved_;
  sigc::connection telling_;
};

// The actions under such words: one that approves waits until their end was on screen.
std::vector<Action> WhenSeen(std::vector<Action> actions, const GivingWay& said);

// Cards under one another that wait for the person's word. Each takes the height it
// needs. Where it has less, what gives way in it does, and its buttons always stand.
class CardStack : public Gtk::Widget {
 public:
  CardStack();
  ~CardStack() override;
  // After `before`, or first. One that stands there already stays as it is.
  void Put(Gtk::Widget& card, Gtk::Widget* before);
  void SetRoom(int height);  // the most that one card takes, -1 for all it needs
  // What the first card can't do without in `width`, 0 for no card.
  int Least(int width) const;

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  int High(const Gtk::Widget& card, int width) const;

  int room_ = -1;
};

// Something waits on the person: the kit's outlined card, whose parts a snapshot sets
// again. All of what is decided stands over the actions, whole. In a CardStack.
class AttentionCard : public Gtk::Box {
 public:
  explicit AttentionCard(ButtonKind lead = ButtonKind::Secondary, size_t inView = 2);
  // `text` in sentences, and `command` exactly; "" for none of either. `parts` is all that
  // stands in parts().
  void Show(const Glib::ustring& title, const Glib::ustring& text, const std::string& command,
            std::vector<Action> actions, bool even = false, const std::string& parts = {});
  // More of what is asked, between its sentences and what stands exactly.
  Gtk::Box& parts() { return parts_; }

 private:
  void ShowActions();

  GivingWay said_;
  std::vector<Action> asked_;
  bool even_ = false;
  Gtk::Label title_;
  Gtk::Label* text_ = nullptr;
  Gtk::Box parts_{Gtk::Orientation::VERTICAL, 8};
  CodeText* command_ = nullptr;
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
  // In place of what stands in it, also of what the person typed.
  void Replace(const std::string& text);
  std::string text() const { return text_.get_buffer()->get_text(); }
  // In a card that shares its height with a run.
  void GiveWay();

 private:
  void ShowHint();

  Gtk::TextView text_;
  GrowingField* scroller_ = nullptr;
  Gtk::Label hint_;
  std::string told_;
  bool setting_ = false;
};

inline constexpr int kReadableWidth = 720;
inline constexpr int kColumnEdge = 16;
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
// When the company of a plan that is at its limit is asked again.
std::string PlanRetryWords(const std::string& company, int64_t atMillis);
// "119,000", as this machine's locale groups a number.
std::string CountText(int64_t count);
// "90%", as the locale writes one.
std::string PercentText(int64_t percent);

}  // namespace urnw::sidecar::bot
