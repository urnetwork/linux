// A list that can outgrow the screen: a thread, a mailbox, a log. The sdk's
// controller keeps the window of rows; this draws it. It makes the snapshot's
// edits and no others, so a row nobody changed is neither read nor drawn again,
// and a streamed text goes to the one row it belongs to. It asks for older and
// newer rows a page before their end, keeps the row being read in its place
// whatever arrives, and follows the newest row only while the person is at it.
//
//   auto* list = Gtk::make_managed<WindowedList<urnet::SidecarThreadRow>>(
//       ListWindow::Newest::Bottom, T_("bot_thread", "Conversation"));
//   list->make = [] { return Gtk::make_managed<ThreadRow>(); };
//   list->draw = [](Gtk::Widget& row, const urnet::SidecarThreadRow& value,
//                   const std::string& text) { static_cast<ThreadRow&>(row).Show(value, text); };
//   // the next piece of a streamed text, for a row that can take it by itself
//   list->grow = [](Gtk::Widget& row, const urnet::SidecarThreadRow&, const std::string& piece) {
//     static_cast<ThreadRow&>(row).Grow(piece);
//   };
//   list->onOlder = [&thread] { thread.Act([](const auto& c) { c.loadOlder(); }); };
//   ...
//   list->Show(*snapshot);   // each snapshot of the holder, in order
//
// Every snapshot must reach it once: a snapshot's list is what changed since the
// one before. A row's widget is used again for other rows, so `draw` sets all of
// it. A row that comes again under its key where it was keeps its widget, and with it
// the focus. The list scrolls itself: give it to Screen::SetBody, never to a column.
//
// `SetHead` puts a page's own parts over the first row, scrolling with the rows.
// `MakeCards` draws the kit's Rows as a Group does, a card to a group of rows, with
// `group`'s words over each.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "sidecar/AfterPaint.hpp"
#include "sidecar/ListWindow.hpp"

namespace urnw::sidecar {

// Words that a row says to a screen reader and draws nowhere, set on one of its widgets with
// g_object_set_data.
inline constexpr const char* kReadAs = "ur-read-as";

class WindowedListBase : public Gtk::Box {
 public:
  ~WindowedListBase() override;

  std::function<void()> onOlder;  // the rows past the window's ends
  std::function<void()> onNewer;
  // the person reached the newest row, or left it: the controller keeps what is
  // being read
  std::function<void(bool)> onAtNewest;

  // The newest row, at the person's ask. Where newer rows lie past the window the
  // controller opens at them first.
  void JumpToNewest();
  bool atNewest() const { return atNewest_; }

  // What stands over Retry at an end whose rows couldn't be loaded.
  Glib::ustring failed;

  // Draws the rows in view again: something they show that is not their own values
  // changed, such as which of them is acted on.
  void RedrawRows();

  // Stands over the rows and scrolls with them: a search, filters, what the read
  // shows. Set once.
  void SetHead(Gtk::Widget& head);
  // The same under the rows: what a list of settings goes on with. Set once.
  void SetTail(Gtk::Widget& tail);

  // Rows that stand where the person can see them, from the top, each time that
  // changes: what is made ready past the edge is not among them. For read marks.
  std::function<void(const std::vector<std::string>& keys)> onInSight;

  // For what is decided by all of the rows (SeenToEnd.hpp): where the view of them ends, how
  // high they are, and whether they were gone through. After each layout and each move, and
  // when Measure asks.
  std::function<void(double viewEnd, double height, bool isThrough)> onPlace;
  void Measure();
  // To the foot of the rows it holds, at the person's ask.
  void JumpToFoot();

  // A list shorter than its place stands at the foot of it, by the field it is
  // answered in.
  void StandAtFoot();

  // Whether the groups' names show, where the rows come in groups.
  void ShowGroups(bool shown);

  // A transcript is read row by row: the arrows move over its rows, and each says to
  // a screen reader what it shows. A list whose rows are controls leaves this out.
  // Before the list shows.
  void ReadByRow() { readByRow_ = true; }

  // Brings the row under `key` into view, or false where the list doesn't hold it.
  bool GoTo(const std::string& key);
  // The same with the row at the top of its place, as far as the list goes on under it.
  // For a list with onInSight.
  bool GoToTop(const std::string& key);

  // A page up or down, for a key pressed in the field under the list.
  void ScrollPage(bool up);

 protected:
  // A row, or one of the list's ends.
  class Item : public Glib::Object {
   public:
    std::string key;
    std::shared_ptr<const void> row;
    ListEnd end = ListEnd::None;
    Gtk::Box* kept = nullptr;  // the list's head or tail, which is one widget for good
    Glib::ustring group;  // the name over the rows it is one of, "" for none
    // of its card
    bool first = false;
    bool last = false;
    sigc::signal<void()> changed;
    sigc::signal<void(const std::string&)> grown;

    static Glib::RefPtr<Item> Make() { return Glib::make_refptr_for_instance(new Item()); }
  };

  WindowedListBase(ListWindow::Newest newest, const Glib::ustring& name);

  virtual Gtk::Widget* MakeRow() = 0;
  virtual void DrawRow(Gtk::Widget& widget, const Item& item, const std::string& text) = 0;
  // Gives a row the next piece of its text. False where it is drawn whole instead.
  virtual bool GrowRow(Gtk::Widget& widget, const Item& item, const std::string& piece) = 0;

  size_t count() const { return rows_->get_n_items(); }
  const void* HeldRow(const std::string& key) const;
  const void* HeldRowIf(const std::function<bool(const void* row)>& is) const;
  void Apply(bool reset, const std::vector<RowSplice>& splices,
             const std::vector<Glib::RefPtr<Item>>& added, ListEnd older, ListEnd newer);
  void Regroup(const std::function<Glib::ustring(const void* row)>& groupOf);
  // the streamed text of the row `key`: its next piece, all of it, or none any more
  void AppendText(const std::string& key, const std::string& text);
  void SetText(const std::string& key, const std::string& text);
  void DropText(const std::string& key);

  bool cards_ = false;
  bool grouped_ = false;

 private:
  class Holder;

  // the keys of the lines at the list's head and foot
  static constexpr const char* kAbove = "above";
  static constexpr const char* kBelow = "below";
  static constexpr const char* kHead = "head";
  static constexpr const char* kTail = "tail";

  const std::string& TextOf(const std::string& key) const;
  void Redraw(const std::string& key);
  void SetEndLine(const Glib::RefPtr<Gio::ListStore<Item>>& line, ListEnd end);
  void Shape();
  void AskAgain(bool above);
  static void Keep(Gtk::Box& box, Gtk::Widget& child, const char* key,
                   const Glib::RefPtr<Gio::ListStore<Item>>& line);
  void Scrolled();
  void KeepNewest();
  void LookInSight();
  void SeeInSight();
  bool IsMovingToTop(const std::optional<float>& y);

  const ListWindow::Newest newest_;
  ListWindow window_;
  Gtk::ScrolledWindow scroller_;
  std::unique_ptr<Gtk::Widget> foot_;  // what keeps a short list at the end
  Gtk::ListView* view_ = nullptr;
  Gtk::Box head_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box tail_{Gtk::Orientation::VERTICAL, 0};
  Glib::RefPtr<Gio::ListStore<Item>> headLine_ = Gio::ListStore<Item>::create();
  Glib::RefPtr<Gio::ListStore<Item>> tailLine_ = Gio::ListStore<Item>::create();
  Glib::RefPtr<Gio::ListStore<Item>> above_ = Gio::ListStore<Item>::create();
  Glib::RefPtr<Gio::ListStore<Item>> rows_ = Gio::ListStore<Item>::create();
  Glib::RefPtr<Gio::ListStore<Item>> below_ = Gio::ListStore<Item>::create();
  std::map<std::string, Glib::RefPtr<Item>> byKey_;
  std::map<std::string, std::string> texts_;
  bool atNewest_ = true;
  bool groupsShown_ = true;
  bool readByRow_ = false;
  // those in the view, held by each too: one may go after the list
  const std::shared_ptr<std::vector<Holder*>> holders_ = std::make_shared<std::vector<Holder*>>();
  std::vector<std::string> inSight_;
  std::string toTop_;  // the row on its way there, "" for none
  int steps_ = 0;      // how often it may still be put right
  AfterPaint looking_;
  AfterPaint placing_;
};

template <typename RowT>
class WindowedList : public WindowedListBase {
 public:
  WindowedList(ListWindow::Newest newest, const Glib::ustring& name)
      : WindowedListBase(newest, name) {}

  std::function<Gtk::Widget*()> make;
  std::function<void(Gtk::Widget&, const RowT&, const std::string& text)> draw;
  // Without one a row whose text grew is drawn again.
  std::function<void(Gtk::Widget&, const RowT&, const std::string& piece)> grow;

  // Its rows are the kit's, drawn on cards by `drawRow`. `groupOf` names the group
  // a row is in, for a list that has any.
  void MakeCards(std::function<void(Row&, const RowT&)> drawRow,
                 std::function<Glib::ustring(const RowT&)> groupOf = {}) {
    cards_ = grouped_ = true;
    groupOf_ = std::move(groupOf);
    make = [] {
      auto* card = Gtk::make_managed<Group>();
      card->Add(*Gtk::make_managed<Row>());
      return card;
    };
    draw = [drawRow = std::move(drawRow)](Gtk::Widget& card, const RowT& row, const std::string&) {
      drawRow(static_cast<Row&>(*card.get_first_child()), row);
    };
  }

  // The groups' names again, where they say something that is not in the rows, such as
  // a count. After Show.
  void NameGroups() {
    if (groupOf_) Regroup([this](const void* row) { return groupOf_(*static_cast<const RowT*>(row)); });
  }

  // Names over rows that are on no card, such as a conversation's days. A row whose
  // group is "" stands with the row before it.
  void MakeGroups(std::function<Glib::ustring(const RowT&)> groupOf) {
    grouped_ = true;
    groupOf_ = std::move(groupOf);
  }

  // The row held under `key`, or null.
  const RowT* Find(const std::string& key) const { return static_cast<const RowT*>(HeldRow(key)); }

  // The newest row held of which `is` is true, or null.
  const RowT* FindIf(const std::function<bool(const RowT&)>& is) const {
    return static_cast<const RowT*>(
        HeldRowIf([&is](const void* row) { return is(*static_cast<const RowT*>(row)); }));
  }

  // A controller's snapshot: its list, rows and texts.
  template <typename Snapshot>
  void Show(const Snapshot& snapshot) {
    if (!snapshot.list) return;
    ShowRows(*snapshot.list, snapshot.rows);
    if constexpr (HasTexts<Snapshot>::value) ShowTexts(snapshot.texts);
  }

  // The texts beside those rows, after them.
  template <typename Texts>
  void ShowTexts(const std::optional<Texts>& texts) {
    if (!texts) return;
    for (const auto& text : *texts) {
      if (text.drop) {
        DropText(text.key);
      } else if (text.append) {
        AppendText(text.key, text.text);
      } else {
        SetText(text.key, text.text);
      }
    }
  }

  // A list a snapshot has beside another, and its rows.
  template <typename List, typename Rows>
  void ShowRows(const List& list, const std::optional<Rows>& rows) {
    std::vector<Glib::RefPtr<Item>> added;
    if (rows) {
      added.reserve(rows->size());
      for (const RowT& row : *rows) {
        auto item = Item::Make();
        item->key = row.key;
        item->row = std::make_shared<const RowT>(row);
        if (groupOf_) item->group = groupOf_(row);
        added.push_back(std::move(item));
      }
    }
    using Edits = std::decay_t<decltype(*list.edits)>;
    const auto splices =
        RowSplices(count(), list.reset, list.edits ? *list.edits : Edits{}, added.size());
    if (!splices) {
      // a snapshot was drawn twice, or never reached the list
      g_critical("a windowed list was given edits that do not fit its rows");
      return;
    }
    Apply(list.reset, *splices, added, ListEndOf(list.has_older, list.older),
          ListEndOf(list.has_newer, list.newer));
  }

 protected:
  Gtk::Widget* MakeRow() override { return make(); }
  void DrawRow(Gtk::Widget& widget, const Item& item, const std::string& text) override {
    draw(widget, *std::static_pointer_cast<const RowT>(item.row), text);
  }
  bool GrowRow(Gtk::Widget& widget, const Item& item, const std::string& piece) override {
    if (!grow) return false;
    grow(widget, *std::static_pointer_cast<const RowT>(item.row), piece);
    return true;
  }

 private:
  template <typename Snapshot, typename = void>
  struct HasTexts : std::false_type {};
  template <typename Snapshot>
  struct HasTexts<Snapshot, std::void_t<decltype(std::declval<const Snapshot&>().texts)>>
      : std::true_type {};

  std::function<Glib::ustring(const RowT&)> groupOf_;
};

}  // namespace urnw::sidecar
