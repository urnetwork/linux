// The kit's larger parts (sidecar plan/UI-KIT.md): a search field, a choice of a
// few, progress, a strip of counts, a group that folds, a sheet, a confirmation,
// and copying. As Kit.hpp's: plain values in, words already translated, no rule
// about the product. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/AfterPaint.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/SeenToEnd.hpp"

namespace urnw::sidecar {

// At the top of a list, named by what it searches ("Search messages"). Each edit
// goes to the controller, which waits, filters and pages.
Gtk::SearchEntry* MakeSearch(const Glib::ustring& name,
                             std::function<void(const std::string& query)> onQuery);

struct Option {
  std::string id;
  Glib::ustring label;
};

// Two to four options, changed at once: segments while every label fits on one
// line, else a card of rows with a mark on the chosen one.
class Choice : public Gtk::Widget {
 public:
  // `name` says what is chosen, to a screen reader. `onChosen` hears the person's
  // choice alone.
  Choice(const Glib::ustring& name, std::vector<Option> options,
         std::function<void(const std::string& id)> onChosen);
  ~Choice() override;
  void Set(const std::string& id);

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  void Chosen(size_t index);
  bool SegmentsFit(int width) const;

  const std::vector<Option> options_;
  const std::function<void(const std::string&)> onChosen_;
  Gtk::Box segments_{Gtk::Orientation::HORIZONTAL, 0};
  std::vector<Gtk::ToggleButton*> toggles_;
  Group rows_;
  std::vector<Row*> choices_;
  bool setting_ = false;
};

// Its children in a line that wraps to the next where the width ends.
class WrapBox : public Gtk::Widget {
 public:
  WrapBox();
  ~WrapBox() override;
  void Append(Gtk::Widget& child);
  void Clear();

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  // the height the children take in `width`, and their places where `place` is set
  int Wrap(int width, bool place) const;
};

// Filters over a list, any number of them on: chips that wrap to the next line.
class Filters : public WrapBox {
 public:
  // `name` says what they filter, to a screen reader. `onToggle` hears the person's
  // press alone.
  Filters(const Glib::ustring& name, std::function<void(const std::string& id)> onToggle);
  void Show(const std::vector<Option>& options, const std::set<std::string>& on);

 private:
  const std::function<void(const std::string&)> onToggle_;
  std::vector<Option> options_;
  std::vector<Gtk::ToggleButton*> chips_;
  bool setting_ = false;
};

// A field of several lines: as high as its text up to `most`, and then it scrolls.
class GrowingField : public Gtk::ScrolledWindow {
 public:
  explicit GrowingField(int most);
  // Where others share its height, as under a run: down to its first line.
  void GiveWay();

 protected:
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;

 private:
  void Laid();
  void AskRoom() { queue_resize(); }

  const int most_;
  bool gives_ = false;
  double asked_ = 0;  // the height it last asked room for
};

// The bar of a plan or a count, its words, and what works on it right now.
class Progress : public Gtk::Box {
 public:
  Progress();
  // `words` say what the bar shows; `doing` stands after the busy dot, "" for none.
  void Show(const ProgressBar& bar, const Glib::ustring& words, const Glib::ustring& doing = {});

 private:
  void Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) const;

  Gtk::DrawingArea bar_;
  ProgressBar shown_;
  Gtk::Label words_;
  Gtk::Box doing_{Gtk::Orientation::HORIZONTAL, 0};
};

// A strip of the whole, a piece for each state in proportion to its count. The
// counts stand beside it as text; the strip itself is decorative.
Gtk::Widget* MakeCountStrip(const std::vector<std::pair<int64_t, Tone>>& counts);

// A named group of a long list, its count beside it, that folds in a narrow pane.
class FoldSection : public Gtk::Box {
 public:
  FoldSection(const Glib::ustring& title, Gtk::Widget& rows);
  // A sentence with the count in it, in the place of the name and its count.
  void SetTitle(const Glib::ustring& title);
  void SetCount(int64_t count);
  // From OpenGroups and GroupsFold: whether the rows show, and whether the name
  // opens and closes them.
  void SetOpen(bool open, bool folds);
  std::function<void(bool open)> onChosen;

 private:
  Gtk::Button header_;
  Gtk::Label title_;
  Gtk::Label count_;
  Gtk::Image chevron_;
  Gtk::Revealer revealer_;
  Glib::ustring name_;
  bool open_ = true;
};

// One choice, one review or a short form over a page: a heading, a column that
// scrolls, and a foot that stays in view, so a price or a warning never lies under
// the button that agrees to it. Enter does not press the primary by itself.
class Sheet : public Gtk::Window {
 public:
  Sheet(Gtk::Widget& over, const Glib::ustring& title);
  ~Sheet() override;
  Gtk::Box& column() { return column_; }
  // Cancel, and the one primary. `run` decides whether the sheet closes. One that
  // `approves` waits until the end of the column was on the screen.
  void SetFoot(const Action& primary);
  // Or a foot of the caller's own.
  void SetFoot(Gtk::Widget& foot);
  Gtk::Button* primary() const { return primary_; }
  // `accept` says yes to what the sheet says, and `text` is all of that: the button waits
  // until its end was on the screen (SeenToEnd.hpp), and "More below" leads there. Another
  // text starts again, and "" asks for nothing. `can` is whether it is on besides.
  void SetAccept(Gtk::Button& accept, const std::string& text, bool can);
  // For the press on it.
  bool isRead() const { return text_.empty() || read_.isSeen(); }
  std::function<void()> onRead;  // its end was reached
  // What it shows now is given this once: until Taken(), neither Escape nor a click
  // outside closes it (KitRules.hpp GivenOnce). Its buttons always do.
  void SetGivesOnce() { once_.gives = true; }
  // It was copied.
  void Taken() { once_.taken = true; }
  // For a sheet that goes on with something else.
  void SetHeading(const Glib::ustring& title);

 private:
  void Accepts(Gtk::Button* accept);
  void HeadWords(bool scrolls);
  void MeasureLater();
  void Measure();
  void ShowAccept();

  Gtk::Box column_{Gtk::Orientation::VERTICAL, 16};
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* primary_ = nullptr;
  Gtk::Label* heading_ = nullptr;
  Gtk::Box* root_ = nullptr;
  Gtk::ScrolledWindow* scroller_ = nullptr;
  Gtk::Button* more_ = nullptr;
  Gtk::Button* accept_ = nullptr;
  sigc::connection accepting_;  // for as long as that button is there
  bool can_ = false;
  std::string text_;
  SeenToEnd read_;
  GivenOnce once_;
  AfterPaint measuring_;
  std::vector<sigc::connection> placed_;  // it was laid out, scrolled, or came
};

// A sheet that a controller's snapshot opens and closes. Its owner holds it, makes
// it where the snapshot asks for one, and lets it go where it no longer does. One
// the person closed is hidden at once, and stays so until it is let go.
class LiveSheet : public Sheet {
 public:
  // `left` hears the person's close alone. It must not let the sheet go itself.
  LiveSheet(Gtk::Widget& over, const Glib::ustring& title, std::function<void()> left);
  // Hidden as if closed, and nobody is told: what it asked is answered.
  void Finish();
  // While what it waits for must not be left: neither its button nor Escape closes it.
  void SetHeld(bool held);

 private:
  const std::function<void()> left_;
  bool held_ = false;
};

// Asks before what can't be undone or costs money. `body` says what goes and what
// stays, in full; `act` names the act and never says OK. Cancel has the focus, and
// answers Escape and Enter.
struct Question {
  Glib::ustring title;
  Glib::ustring body;
  Glib::ustring act;
  bool danger = false;
  Glib::ustring stay = {};  // what leaves it as it is, "" for Cancel
};
// Returns the dialog; `stayed` hears the other answer, which Escape takes too.
GtkWidget* Confirm(Gtk::Widget& over, const Question& question, std::function<void()> confirmed,
                   std::function<void()> stayed = {});

// To the clipboard, and says so once it is there; false where the clipboard refused
// it. A secret is marked, so clipboard histories that know the mark leave it out.
bool CopyText(Gtk::Widget& from, const Glib::ustring& text, bool secret = false);

// A copy that goes off the clipboard when its time is over, the app ends or this goes, if it
// is still there. Its caller says that it is there (CopyAndSay).
class TimedCopy {
 public:
  TimedCopy();
  ~TimedCopy();
  TimedCopy(const TimedCopy&) = delete;
  TimedCopy& operator=(const TimedCopy&) = delete;

  // False where the clipboard refused it. `seconds`: 0 for as long as nothing else comes.
  bool Put(const std::string& text, bool secret, int64_t seconds);

 private:
  void Clear();

  GdkContentProvider* content_ = nullptr;
  sigc::connection over_;
  sigc::connection ending_;
};

// The size of what is stored (KitRules.hpp), with this machine's decimal mark.
std::string StoredSize(int64_t byteCount);

// USD from billionths of a dollar, as this machine's locale writes money.
std::string MoneyText(int64_t nanoUsd, Money form);

}  // namespace urnw::sidecar
