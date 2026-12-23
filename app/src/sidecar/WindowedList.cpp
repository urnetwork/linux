// SPDX-License-Identifier: MPL-2.0
#include "sidecar/WindowedList.hpp"

#include <adwaita.h>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Kit.hpp"

namespace urnw::sidecar {
namespace {

namespace shipped = urnw::kit;

constexpr int kReadableWidth = 720;

}  // namespace

// What the view holds in one place: a row's widget, or an end's line. It is bound
// to one item after another as the list scrolls.
class WindowedListBase::Holder : public Gtk::Box {
 public:
  explicit Holder(WindowedListBase& list) : Gtk::Box(Gtk::Orientation::VERTICAL, 0), list_(list) {}
  ~Holder() override { changed_.disconnect(); }

  void Bind(const Glib::RefPtr<Item>& item) {
    item_ = item;
    changed_ = item->changed.connect([this] { Draw(); });
    Draw();
  }
  void Unbind() {
    changed_.disconnect();
    item_.reset();
  }

 private:
  void Draw() {
    if (!item_) return;
    if (item_->row && !row_) append(*(row_ = list_.MakeRow()));
    if (row_) row_->set_visible(item_->row != nullptr);
    if (item_->row) list_.DrawRow(*row_, *item_, list_.TextOf(item_->key));
    DrawEnd();
  }

  void DrawEnd() {
    const bool loading = !item_->row && item_->end == ListEnd::Loading;
    const bool failed = !item_->row && item_->end == ListEnd::Failed;
    if (loading && !outline_) append(*(outline_ = MakeSkeletonRows(1)));
    if (failed && !again_) {
      again_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      again_->set_halign(Gtk::Align::CENTER);
      if (!list_.failed.empty()) again_->append(*MakeNote(list_.failed));
      again_->append(*MakeButton(ButtonKind::Text, {T_("retry", "Retry"), [this] {
                                               const bool atHead = item_ && item_->key == kAbove;
                                               list_.AskAgain(atHead);
                                             }}));
      append(*again_);
    }
    if (outline_) outline_->set_visible(loading);
    if (again_) again_->set_visible(failed);
  }

  WindowedListBase& list_;
  Glib::RefPtr<Item> item_;
  sigc::connection changed_;
  Gtk::Widget* row_ = nullptr;
  Gtk::Widget* outline_ = nullptr;
  Gtk::Box* again_ = nullptr;
};

WindowedListBase::WindowedListBase(ListWindow::Newest newest, const Glib::ustring& name)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), newest_(newest), window_(newest) {
  auto parts = Gio::ListStore<Gio::ListModel>::create();
  parts->append(above_);
  parts->append(rows_);
  parts->append(below_);
  auto factory = Gtk::SignalListItemFactory::create();
  factory->signal_setup().connect([this](const Glib::RefPtr<Gtk::ListItem>& cell) {
    cell->set_child(*Gtk::make_managed<Holder>(*this));
    cell->set_activatable(false);
    cell->set_selectable(false);
    // the row's own controls take the focus
    gtk_list_item_set_focusable(cell->gobj(), FALSE);
  });
  factory->signal_bind().connect([](const Glib::RefPtr<Gtk::ListItem>& cell) {
    dynamic_cast<Holder&>(*cell->get_child())
        .Bind(std::dynamic_pointer_cast<Item>(cell->get_item()));
  });
  factory->signal_unbind().connect([](const Glib::RefPtr<Gtk::ListItem>& cell) {
    dynamic_cast<Holder&>(*cell->get_child()).Unbind();
  });
  view_ = Gtk::make_managed<Gtk::ListView>(
      Gtk::NoSelection::create(Gtk::FlattenListModel::create(parts)), factory);
  view_->add_css_class("ur-sc-list");
  shipped::SetAccessibleLabel(*view_, name);

  auto* clamp = ADW_CLAMP_SCROLLABLE(adw_clamp_scrollable_new());
  adw_clamp_scrollable_set_maximum_size(clamp, kReadableWidth);
  adw_clamp_scrollable_set_tightening_threshold(clamp, kReadableWidth);
  adw_clamp_scrollable_set_child(clamp, GTK_WIDGET(view_->gobj()));
  scroller_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller_.set_vexpand(true);
  gtk_scrolled_window_set_child(scroller_.gobj(), GTK_WIDGET(clamp));
  append(scroller_);
  const auto place = scroller_.get_vadjustment();
  place->signal_changed().connect(sigc::mem_fun(*this, &WindowedListBase::Scrolled));
  place->signal_value_changed().connect(sigc::mem_fun(*this, &WindowedListBase::Scrolled));
}

WindowedListBase::~WindowedListBase() {
  keeping_.disconnect();
  // the cells go with the view, after this: none may draw through it
  view_->set_factory({});
}

void WindowedListBase::Apply(bool reset, const std::vector<RowSplice>& splices,
                             const std::vector<Glib::RefPtr<Item>>& added, ListEnd older,
                             ListEnd newer) {
  if (reset) texts_.clear();
  for (const RowSplice& splice : splices) {
    for (size_t i = splice.start; i < splice.start + splice.removed; ++i) {
      const auto gone = rows_->get_item(static_cast<guint>(i));
      // a row that moved up is there again already
      const auto held = byKey_.find(gone->key);
      if (held != byKey_.end() && held->second == gone) byKey_.erase(held);
    }
    std::vector<Glib::RefPtr<Item>> rows(added.begin() + static_cast<ptrdiff_t>(splice.from),
                                         added.begin() +
                                             static_cast<ptrdiff_t>(splice.from + splice.added));
    for (const auto& item : rows) byKey_[item->key] = item;
    rows_->splice(static_cast<guint>(splice.start), static_cast<guint>(splice.removed), rows);
  }
  window_.SetEnds(older, newer);
  SetEndLine(newest_ == ListWindow::Newest::Bottom ? above_ : below_, older);
  SetEndLine(newest_ == ListWindow::Newest::Bottom ? below_ : above_, newer);
  KeepNewest();
}

const std::string& WindowedListBase::TextOf(const std::string& key) const {
  static const std::string none;
  const auto held = texts_.find(key);
  return held == texts_.end() ? none : held->second;
}

void WindowedListBase::Redraw(const std::string& key) {
  const auto held = byKey_.find(key);
  if (held != byKey_.end()) held->second->changed.emit();
}

void WindowedListBase::AppendText(const std::string& key, const std::string& text) {
  texts_[key] += text;
  Redraw(key);
}

void WindowedListBase::SetText(const std::string& key, const std::string& text) {
  texts_[key] = text;
  Redraw(key);
}

void WindowedListBase::DropText(const std::string& key) {
  if (texts_.erase(key) > 0) Redraw(key);
}

void WindowedListBase::SetEndLine(const Glib::RefPtr<Gio::ListStore<Item>>& line, ListEnd end) {
  const bool shows = end == ListEnd::Loading || end == ListEnd::Failed;
  if (!shows) {
    if (line->get_n_items() > 0) line->remove_all();
    return;
  }
  if (const auto item = line->get_item(0)) {
    if (item->end == end) return;
    item->end = end;
    item->changed.emit();
    return;
  }
  auto item = Item::Make();
  item->key = line == above_ ? kAbove : kBelow;
  item->end = end;
  line->append(item);
}

void WindowedListBase::AskAgain(bool above) {
  const bool older = above == (newest_ == ListWindow::Newest::Bottom);
  const auto& ask = older ? onOlder : onNewer;
  if (ask) ask();
}

void WindowedListBase::Scrolled() {
  const auto place = scroller_.get_vadjustment();
  const ListWindow::Ask ask =
      window_.OnScroll({place->get_value(), place->get_upper(), place->get_page_size()});
  if (ask.older && onOlder) onOlder();
  if (ask.newer && onNewer) onNewer();
  if (atNewest_ != window_.follows()) {
    atNewest_ = window_.follows();
    if (onAtNewest) onAtNewest(atNewest_);
  }
  KeepNewest();
}

void WindowedListBase::KeepNewest() {
  if (!window_.follows() || keeping_.connected()) return;
  const auto place = scroller_.get_vadjustment();
  const auto newestAt = [this, place] {
    return newest_ == ListWindow::Newest::Bottom ? place->get_upper() - place->get_page_size() : 0;
  };
  if (place->get_value() == newestAt()) return;
  // after the layout that measured the new rows, and before the frame is drawn
  keeping_ = Glib::signal_idle().connect(
      [this, place, newestAt] {
        if (window_.follows()) place->set_value(newestAt());
        return false;
      },
      Glib::PRIORITY_HIGH_IDLE + 15);  // under GTK's layout, over its paint
}

void WindowedListBase::JumpToNewest() {
  window_.Follow();
  KeepNewest();
}

}  // namespace urnw::sidecar
