// The parts every sidecar screen is made of (sidecar plan/UI-KIT.md), as GTK
// widgets on the app's palette: buttons, rows on a card, section titles, notes,
// facts, the one outlined surface, status dots, chips, and the states a read can
// be in. A screen builds from these, KitControls.hpp and Screen.hpp, and writes
// no size, radius, duration or colour of its own.
//
// Type is in points, so it follows the desktop's text size; colours are the
// palette's roles, so both themes and high contrast follow; everything is laid
// out from start to end, so a right-to-left language mirrors it. Each part is
// one stop for a screen reader and says what it shows.
//
// A part holds no rule about the product. It takes plain values from the
// controller's snapshot and words already translated. Text from other people and
// machines is always plain text here, never markup.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Icons.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Measure.hpp"
#include "sidecar/ReadState.hpp"
#include "sidecar/Sentence.hpp"

namespace urnw::sidecar {

class CodeText;
class WrapBox;

// Installs the parts' stylesheet, once. The shell calls it as it opens: an app
// whose gate stays closed never loads it.
void EnsureKitCss();

// An icon in the widget's text colour (Icons.hpp), decorative: what it stands on
// names it.
Gtk::Widget* MakeIcon(const Icon& icon, int sizePx = 24);

// ---- buttons -------------------------------------------------------------------

struct Action {
  Glib::ustring label;
  std::function<void()> run;
  bool danger = false;
  bool enabled = true;
  // In a menu, and there alone, a setting: on with a check, or off. The snapshot
  // that `run` leads to draws the menu again.
  std::optional<bool> checked = {};
  // It approves what an agent asks for. It waits until the end of that was on screen
  // (SeenToEnd.hpp).
  bool approves = false;
};

enum class ButtonKind {
  Primary,    // filled; at most one on a page
  Secondary,  // outlined
  Text,       // words alone
};

Gtk::Button* MakeButton(ButtonKind kind, const Action& action);

// Busy keeps the button's size and words and takes no second press. Not busy, it can be
// pressed: whether it may be is set after this.
void SetButtonBusy(Gtk::Button& button, bool busy);

// Lets a button's words take more than one line: for buttons that share a width.
void WrapButton(Gtk::Button& button);
// Other content in place of the words of a MakeButton, whose name for a screen reader went
// with them.
void SetButtonContent(Gtk::Button& button, Gtk::Widget& content, const Glib::ustring& name);

// An icon alone, named to a screen reader and by its tooltip.
Gtk::Button* MakeIconButton(const char* iconName, const Glib::ustring& name,
                            std::function<void()> run);

// Three dots that open the actions as a menu.
Gtk::MenuButton* MakeMenuButton(const std::vector<Action>& actions);

// A card's actions: the first two in view, outlined and as text, and the rest in
// a menu.
Gtk::Widget* MakeActions(const std::vector<Action>& actions);

// ---- status and chips ----------------------------------------------------------

// A state as a mark, told apart by shape as well as colour. Only Working moves.
enum class Dot {
  Working,  // something works right now
  Waiting,  // it isn't finished, and all of it waits
  Idle,     // nothing to do, or off
  Offline,  // it can't be reached
  Good,
  Caution,
  Failed,
};

enum class Tone { Neutral, Info, Good, Caution, Danger };

// The dot and its words, always both.
Gtk::Widget* MakeStatus(Dot dot, const Glib::ustring& words);

// One or two words that mark a thing. Not a button.
Gtk::Label* MakeChip(const Glib::ustring& text, Tone tone = Tone::Neutral);

// A class that a thing belongs to, as words in an outline: who can read what a model is
// given. Whole, on one line. Its words say what its color does. Not a button.
enum class PillTone { Good, Plain, Quiet };
struct Pill {
  Glib::ustring text;
  PillTone tone = PillTone::Plain;
};
Gtk::Label* MakePill(const Pill& pill);

// ---- rows ----------------------------------------------------------------------

// For a part that lays out its own, in its constructor: its children go as GTK lets go of
// it. A managed one is gone for GTK before its destructor, which can't do it by then.
void ReleaseChildrenWith(Gtk::Widget& container);
// The same in its destructor, for one that is a member or on the stack.
void ReleaseChildren(Gtk::Widget& container);

// The start and the end of a line. They stand beside each other while both fit,
// or while the end is short; a longer end goes whole under the start.
class SplitBox : public Gtk::Widget {
 public:
  SplitBox();
  ~SplitBox() override;
  void SetStart(Gtk::Widget& start);
  void SetEnd(Gtk::Widget* end);  // null for none
  Gtk::Widget* end() const { return end_; }

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  bool EndUnder(int width) const;
  Gtk::Widget* start_ = nullptr;
  Gtk::Widget* end_ = nullptr;
};

// A page's list, and what it opens: beside it where there is room for both and what
// is open fits its own, in its place where there isn't. With nothing open the list has it all. A
// width that changes takes neither out of the tree, so what was typed and scrolled to stays.
class ListAndDetail : public Gtk::Widget {
 public:
  ListAndDetail(Gtk::Widget& list, Gtk::Widget& detail);
  ~ListAndDetail() override;
  void SetOpen(bool open);
  // What stands there now, after it changed.
  enum class Form { List, Beside, Detail };
  std::function<void(Form form)> onForm;

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  bool Beside(int width) const;
  int ListWidth() const;

  Gtk::Widget& list_;
  Gtk::Widget& detail_;
  Gtk::Widget* line_ = nullptr;
  bool open_ = false;
  Form form_ = Form::List;
  sigc::connection telling_;
};

// The one list element: an optional icon, a title, at most one supporting line
// (JoinFacts), and one thing at its end. It belongs to a Group. The whole row is
// the target, for the pointer and for Enter.
class Row : public Gtk::ListBoxRow {
 public:
  // A list's rows are made without one and set as they are drawn.
  explicit Row(const Glib::ustring& title = {});

  void SetTitle(const Glib::ustring& title);
  // An exact text in the title's place, such as a command or a path that the person
  // confirms: whole, and wrapped as CodeText does.
  void SetExact(const Glib::ustring& text);
  void SetNote(const Glib::ustring& note);  // "" for none
  // Under the supporting text, with the warning mark: what is never folded away. "" for none.
  void SetCaution(const Glib::ustring& words);
  // After the title, or under it where a line has no room for both; none for no pill.
  void SetPill(const std::optional<Pill>& pill);
  // Its title is what the person decides by, such as an answer or a price: it wraps
  // to as many lines as it needs, at every text size.
  void ShowWhole();
  // Or to so many at the least, and is cut after them.
  void SetTitleLines(int lines);
  // The most lines its supporting text takes, such as a page's excerpt; -1 for all.
  void SetNoteLines(int lines);
  // decorative: a 24 icon, or an avatar of 40 at most
  void SetIcon(Gtk::Widget& icon);
  void SetIcon(const char* iconName);
  void ClearIcon();

  // ---- its end: the last one set wins ----
  // Set again with what it shows already, an end stays as it is. An action and a
  // menu are made anew each time: set them once, or when they change.
  // A place to go: a chevron, after a value where there is one. A screen reader hears
  // `reading` in its place, for a value that is short.
  void SetGo(const Glib::ustring& value = {}, const Glib::ustring& reading = {});
  void SetValue(const Glib::ustring& value);
  // `goes`: before a chevron, on a row that opens something.
  void SetStatus(Dot dot, const Glib::ustring& words, bool goes = false);
  void SetChip(const Glib::ustring& text, Tone tone);
  // The row is the switch: a press anywhere turns it, and `onToggled` hears the
  // person's press alone.
  void SetSwitch(bool on, std::function<void(bool on)> onToggled);
  // The row is one option of a choice, marked where it is the chosen one.
  void SetChoice(bool chosen);
  void SetAction(const Action& action);
  void SetMenu(const std::vector<Action>& actions);
  // A menu beside its end, for what is seldom done. It is made anew only for another `of`,
  // so an open one stays; none without actions.
  void SetMore(const std::string& of, const std::vector<Action>& actions);
  // It works on what was pressed and takes no second press.
  void SetBusy(bool busy);
  // The page saves: no press now, and the ring on the switch that was pressed.
  void SetSaving(bool saving);

  void OnPress(std::function<void()> press);
  // It cannot be used now; `why` takes the supporting line.
  void SetOff(const Glib::ustring& why);
  // What its press asks for can't be undone.
  void SetDanger(bool danger);
  // Its page shows beside the list.
  void SetSelected(bool selected);

  void Press();

 private:
  bool HasEnd(const std::string& end);
  void SetEnd(Gtk::Widget* end, const Glib::ustring& reading);
  void SetRole(GtkAccessibleRole role);
  void SetChecked(bool checked);
  void Read();

  Gtk::Box line_{Gtk::Orientation::HORIZONTAL, 12};
  Gtk::Box icon_{Gtk::Orientation::HORIZONTAL, 0};
  SplitBox split_;
  Gtk::Box words_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Label title_;
  CodeText* exact_ = nullptr;
  WrapBox* heading_ = nullptr;  // the title and its pill, once there was one
  Gtk::Label* pill_ = nullptr;
  std::string pillId_;
  Gtk::Label note_;
  Gtk::Widget* caution_ = nullptr;
  Glib::ustring cautionWords_;
  Gtk::Image chevron_;
  Gtk::Spinner spinner_;
  Gtk::Switch* switch_ = nullptr;
  bool waiting_ = false;       // its change is on its way
  std::optional<bool> asked_;  // the value a press asked for, until it arrives
  gint64 askedAt_ = 0;
  bool JustAsked() const;
  Gtk::Image* check_ = nullptr;
  Gtk::MenuButton* more_ = nullptr;
  std::string moreOf_;
  std::string endId_ = "value ";
  // what the end's button does now: a press in progress keeps the button it is on
  std::shared_ptr<std::function<void()>> act_;
  Glib::ustring endReading_;
  std::function<void()> press_;
  std::function<void(bool)> onToggled_;
};

// Rows on one filled card, with a hairline between them. Never one in another.
class Group : public Gtk::ListBox {
 public:
  Group();
  void Add(Row& row) { append(row); }
  // something that is not a row: a sentence, a card's actions
  void AddBlock(Gtk::Widget& block);
  void Clear();
};

// ---- words ---------------------------------------------------------------------

// Four words at most; a heading to a screen reader.
Gtk::Label* MakeSectionTitle(const Glib::ustring& title);
// Quiet words under a card, in full.
Gtk::Label* MakeNote(const Glib::ustring& text);
// What a page says in sentences: a disclosure, a warning. Never cut; selectable.
Gtk::Label* MakeParagraph(const Glib::ustring& text);
// A command, a path or a key, exactly: selectable, wrapped, never cut.
Gtk::Widget* MakeCode(const Glib::ustring& text);
// A label at the start of a line, and its value at the far edge or, where that is too
// long, under it.
Gtk::Widget* MakeFact(const Glib::ustring& name, Gtk::Label& value);
// Labels and their values, in one card's rows.
Gtk::Widget* MakeFacts(const std::vector<std::pair<Glib::ustring, Glib::ustring>>& facts);

// Something waits on the person: the only outlined surface, at the top of its
// page. `command` shows exactly and whole.
struct AttentionParts {
  Glib::ustring title;
  Glib::ustring text;
  Glib::ustring command;
  std::vector<Action> actions;
};
Gtk::Widget* MakeAttention(const AttentionParts& parts);

// ---- what a read shows -----------------------------------------------------------

// Holds the content of a page, or of one part of it, and stands in for it while
// there is none. It changes in one step and keeps the content's widgets, so
// coming back to them restores the scroll and the focus.
class ReadBox : public Gtk::Box {
 public:
  explicit ReadBox(Gtk::Widget& content, int skeletonRows = 4);

  // The controller's read, in the screen's words. `empty` may carry the one thing
  // to do about it.
  void Show(const ReadView& view, const std::optional<Action>& empty = {});
  // One sentence of the caller's: where the sidecar stands, with no controller. `other` is
  // the second thing that can be done about it.
  void ShowMessage(const Glib::ustring& sentence, const std::optional<Action>& action = {},
                   const std::optional<Action>& other = {});
  void OnRetry(std::function<void()> retry) { retry_ = std::move(retry); }

 private:
  void ShowStaleness(const ReadView& view);

  Gtk::Box stale_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label staleLine_;
  Gtk::Stack stack_;
  Gtk::Widget& content_;
  Gtk::Box message_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label sentence_;
  Gtk::Button* action_ = nullptr;
  Gtk::Button* other_ = nullptr;
  std::function<void()> run_;
  std::function<void()> runOther_;
  std::function<void()> retry_;
};

// Rows on their way: a card of rows the size of a loaded one, with its lines.
Gtk::Widget* MakeSkeletonRows(int count, int lines = 2);

// Says `text` to a screen reader without moving the focus: a result, a count.
void Announce(Gtk::Widget& from, const Glib::ustring& text);

}  // namespace urnw::sidecar
