// A list that can outgrow the screen: a thread, a mailbox, a log. The sdk's
// controller keeps the window of rows; this draws it. It makes the snapshot's
// edits and no others, so a row nobody changed is neither read nor drawn again,
// and a streamed text redraws the one row it belongs to. It asks for older and
// newer rows a page before their end, keeps the row being read in its place
// whatever arrives, and follows the newest row only while the person is at it.
//
//   auto* list = Gtk::make_managed<WindowedList<urnet::SidecarThreadRow>>(
//       ListWindow::Newest::Bottom, T_("bot_thread", "Conversation"));
//   list->make = [] { return Gtk::make_managed<ThreadRow>(); };
//   list->draw = [](Gtk::Widget& row, const urnet::SidecarThreadRow& value,
//                   const std::string& text) { static_cast<ThreadRow&>(row).Show(value, text); };
//   list->onOlder = [&thread] { thread.Act([](const auto& c) { c.loadOlder(); }); };
//   ...
//   list->Show(*snapshot);   // each snapshot of the holder, in order
//
// Every snapshot must reach it once: a snapshot's list is what changed since the
// one before. A row's widget is used again for other rows, so `draw` sets all of
// it. The list scrolls itself: give it to Screen::SetBody, never to a column.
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

#include "sidecar/ListWindow.hpp"

namespace urnw::sidecar {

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

  // What stands over Retry at an end whose rows couldn't be loaded.
  Glib::ustring failed;

 protected:
  // A row, or one of the list's ends.
  class Item : public Glib::Object {
   public:
    std::string key;
    std::shared_ptr<const void> row;
    ListEnd end = ListEnd::None;
    sigc::signal<void()> changed;

    static Glib::RefPtr<Item> Make() { return Glib::make_refptr_for_instance(new Item()); }
  };

  WindowedListBase(ListWindow::Newest newest, const Glib::ustring& name);

  virtual Gtk::Widget* MakeRow() = 0;
  virtual void DrawRow(Gtk::Widget& widget, const Item& item, const std::string& text) = 0;

  size_t count() const { return rows_->get_n_items(); }
  void Apply(bool reset, const std::vector<RowSplice>& splices,
             const std::vector<Glib::RefPtr<Item>>& added, ListEnd older, ListEnd newer);
  // the streamed text of the row `key`: its next piece, all of it, or none any more
  void AppendText(const std::string& key, const std::string& text);
  void SetText(const std::string& key, const std::string& text);
  void DropText(const std::string& key);

 private:
  class Holder;

  // the keys of the lines at the list's head and foot
  static constexpr const char* kAbove = "above";
  static constexpr const char* kBelow = "below";

  const std::string& TextOf(const std::string& key) const;
  void Redraw(const std::string& key);
  void SetEndLine(const Glib::RefPtr<Gio::ListStore<Item>>& line, ListEnd end);
  void AskAgain(bool above);
  void Scrolled();
  void KeepNewest();

  const ListWindow::Newest newest_;
  ListWindow window_;
  Gtk::ScrolledWindow scroller_;
  Gtk::ListView* view_ = nullptr;
  Glib::RefPtr<Gio::ListStore<Item>> above_ = Gio::ListStore<Item>::create();
  Glib::RefPtr<Gio::ListStore<Item>> rows_ = Gio::ListStore<Item>::create();
  Glib::RefPtr<Gio::ListStore<Item>> below_ = Gio::ListStore<Item>::create();
  std::map<std::string, Glib::RefPtr<Item>> byKey_;
  std::map<std::string, std::string> texts_;
  bool atNewest_ = true;
  sigc::connection keeping_;
};

template <typename RowT>
class WindowedList : public WindowedListBase {
 public:
  WindowedList(ListWindow::Newest newest, const Glib::ustring& name)
      : WindowedListBase(newest, name) {}

  std::function<Gtk::Widget*()> make;
  std::function<void(Gtk::Widget&, const RowT&, const std::string& text)> draw;

  // A controller's snapshot: its list, rows and texts.
  template <typename Snapshot>
  void Show(const Snapshot& snapshot) {
    if (!snapshot.list) return;
    const auto& list = *snapshot.list;
    Show(list, snapshot.rows);
    if constexpr (HasTexts<Snapshot>::value) {
      if (!snapshot.texts) return;
      for (const auto& text : *snapshot.texts) {
        if (text.drop) {
          DropText(text.key);
        } else if (text.append) {
          AppendText(text.key, text.text);
        } else {
          SetText(text.key, text.text);
        }
      }
    }
  }

 protected:
  Gtk::Widget* MakeRow() override { return make(); }
  void DrawRow(Gtk::Widget& widget, const Item& item, const std::string& text) override {
    draw(widget, *std::static_pointer_cast<const RowT>(item.row), text);
  }

 private:
  template <typename Snapshot, typename = void>
  struct HasTexts : std::false_type {};
  template <typename Snapshot>
  struct HasTexts<Snapshot, std::void_t<decltype(std::declval<const Snapshot&>().texts)>>
      : std::true_type {};

  template <typename List, typename Rows>
  void Show(const List& list, const std::optional<Rows>& rows) {
    std::vector<Glib::RefPtr<Item>> added;
    if (rows) {
      added.reserve(rows->size());
      for (const RowT& row : *rows) {
        auto item = Item::Make();
        item->key = row.key;
        item->row = std::make_shared<const RowT>(row);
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
};

}  // namespace urnw::sidecar
