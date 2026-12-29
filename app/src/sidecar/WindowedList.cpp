// SPDX-License-Identifier: MPL-2.0
#include "sidecar/WindowedList.hpp"

#include <algorithm>
#include <cmath>

#include <adwaita.h>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Navigation.hpp"

namespace urnw::sidecar {
namespace {

namespace shipped = urnw::kit;

constexpr int kReadableWidth = 720;
// as Screen.hpp's Column has them
constexpr int kEdge = 16;
constexpr int kCardGap = kGapBlock;
constexpr int kTitleGap = kGapSection - kGapBlock;
constexpr int kUnderTitle = kGapTight;

// The words of a row as they stand, for a screen reader on the row itself.
void Gather(const Gtk::Widget& widget, Glib::ustring& words) {
  if (!widget.get_visible()) return;
  if (const auto* said = static_cast<const char*>(g_object_get_data(
          G_OBJECT(const_cast<GtkWidget*>(widget.gobj())), kReadAs))) {
    if (!words.empty()) words += "\n";
    words += said;
  }
  if (const auto* label = dynamic_cast<const Gtk::Label*>(&widget)) {
    const Glib::ustring text = label->get_text();
    if (text.empty()) return;
    if (!words.empty()) words += "\n";
    words += text;
    return;
  }
  for (const auto* child = widget.get_first_child(); child; child = child->get_next_sibling()) {
    Gather(*child, words);
  }
}

}  // namespace

// What the view holds in one place: a row's widget, or an end's line. It is bound
// to one item after another as the list scrolls.
class WindowedListBase::Holder : public Gtk::Box {
 public:
  Holder(WindowedListBase& list, Gtk::ListItem& cell)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0),
        list_(list),
        cell_(cell),
        holders_(list.holders_) {
    holders_->push_back(this);
  }
  ~Holder() override {
    changed_.disconnect();
    grown_.disconnect();
    holders_->erase(std::remove(holders_->begin(), holders_->end(), this), holders_->end());
  }

  // the row it holds, "" for none
  std::string key() const { return item_ && item_->row ? item_->key : std::string(); }

  void Bind(const Glib::RefPtr<Item>& item) {
    item_ = item;
    changed_ = item->changed.connect([this] { Draw(); });
    grown_ = item->grown.connect([this](const std::string& piece) {
      if (!row_ || !item_ || !list_.GrowRow(*row_, *item_, piece)) Draw();
    });
    Draw();
  }
  void Unbind() {
    changed_.disconnect();
    grown_.disconnect();
    if (item_ && item_->kept && item_->kept->get_parent() == this) remove(*item_->kept);
    item_.reset();
  }

 private:
  void Draw() {
    if (!item_) return;
    if (item_->kept && item_->kept->get_parent() != this) {
      // the cell it was in before may not have been told yet
      if (auto* before = dynamic_cast<Gtk::Box*>(item_->kept->get_parent()))
        before->remove(*item_->kept);
      append(*item_->kept);
    }
    DrawTitle();
    if (item_->row && !row_) {
      append(*(row_ = list_.MakeRow()));
      if (list_.cards_) row_->add_css_class("segment");
    }
    if (row_) row_->set_visible(item_->row != nullptr);
    if (item_->row) list_.DrawRow(*row_, *item_, list_.TextOf(item_->key));
    if (item_->row && list_.cards_) {
      for (const auto& [on, name] : {std::pair{item_->first, "first"}, {item_->last, "last"}}) {
        if (on) {
          row_->add_css_class(name);
        } else {
          row_->remove_css_class(name);
        }
      }
      row_->set_margin_start(kEdge);
      row_->set_margin_end(kEdge);
      row_->set_margin_bottom(item_->last ? kCardGap : 0);
    }
    DrawEnd();
    if (list_.readByRow_) Say();
  }

  // All of a row, once: a piece of a text that grows is not said again with it.
  void Say() {
    gtk_list_item_set_focusable(cell_.gobj(), item_->row != nullptr);
#if GTK_CHECK_VERSION(4, 12, 0)
    Glib::ustring words;
    if (item_->row) Gather(*this, words);
    gtk_list_item_set_accessible_label(cell_.gobj(), words.c_str());
#endif
  }

  // The group's name, over the first of its rows.
  void DrawTitle() {
    const bool shows = list_.groupsShown_ && item_->row && item_->first && !item_->group.empty();
    if (shows && !title_) {
      title_ = MakeSectionTitle({});
      // over what it names: a row's words on a card stand further in
      const int edge = list_.cards_ ? 2 * kEdge : kEdge;
      title_->set_margin_start(edge);
      title_->set_margin_end(edge);
      title_->set_margin_top(kTitleGap);
      title_->set_margin_bottom(kUnderTitle);
      prepend(*title_);
    }
    if (shows) title_->set_text(item_->group);
    if (title_) title_->set_visible(shows);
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
  Gtk::ListItem& cell_;  // which holds this
  const std::shared_ptr<std::vector<Holder*>> holders_;
  Glib::RefPtr<Item> item_;
  sigc::connection changed_;
  sigc::connection grown_;
  Gtk::Label* title_ = nullptr;
  Gtk::Widget* row_ = nullptr;
  Gtk::Widget* outline_ = nullptr;
  Gtk::Box* again_ = nullptr;
};

// Keeps a list that is shorter than its page at the page's end. A list view and its
// scroller take no width when they are measured: they answer with the height at the
// width the rows would like, where a message wraps less. So each row is asked too.
class AtFoot : public Gtk::Widget {
 public:
  AtFoot(Gtk::Widget& list, const Gtk::Widget& rows) : list_(list), rows_(rows) {
    set_vexpand(true);
    list.insert_at_end(*this);
  }
  ~AtFoot() override { list_.unparent(); }

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override {
    return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
  }
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override {
    minimumBaseline = naturalBaseline = -1;
    minimum = MeasureOf(list_, orientation, forSize, false);
    natural = MeasureOf(list_, orientation, forSize, true);
  }
  void size_allocate_vfunc(int width, int height, int) override {
    const int least = MeasureOf(list_, Gtk::Orientation::VERTICAL, width, false);
    const int whole = std::min(height, std::max(least, HeightOfRows(width)));
    list_.size_allocate(Gtk::Allocation(0, height - whole, width, whole), -1);
  }

 private:
  int HeightOfRows(int width) const {
    constexpr auto kDown = Gtk::Orientation::VERTICAL;
    const int across = std::min(width, ScaledDip(kReadableWidth, TextScale()));
    int height = MeasureOf(rows_, kDown, -1, true);
    for (const auto* row = rows_.get_first_child(); row; row = row->get_next_sibling()) {
      height += MeasureOf(*row, kDown, across, false) - MeasureOf(*row, kDown, -1, false);
    }
    return height;
  }

  Gtk::Widget& list_;
  const Gtk::Widget& rows_;  // each a child of the list view in it
};

namespace {

void StopKeeping(WindowedListBase& list) {
  if (auto* clock = gtk_widget_get_frame_clock(GTK_WIDGET(list.gobj()))) {
    g_signal_handlers_disconnect_by_data(clock, &list);
  }
}

}  // namespace

WindowedListBase::WindowedListBase(ListWindow::Newest newest, const Glib::ustring& name)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), newest_(newest), window_(newest) {
  auto parts = Gio::ListStore<Gio::ListModel>::create();
  parts->append(headLine_);
  parts->append(above_);
  parts->append(rows_);
  parts->append(below_);
  parts->append(tailLine_);
  auto factory = Gtk::SignalListItemFactory::create();
  factory->signal_setup().connect([this](const Glib::RefPtr<Gtk::ListItem>& cell) {
    cell->set_child(*Gtk::make_managed<Holder>(*this, *cell));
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

  // After GTK's own part of a frame's layout, which has measured the rows, and before the
  // frame is drawn: a page moved here is laid out again in the same frame, so rows that
  // come or grow are never seen under the end of the page.
  signal_realize().connect([this] {
    g_signal_connect_after(gtk_widget_get_frame_clock(GTK_WIDGET(gobj())), "layout",
                           G_CALLBACK(+[](GdkFrameClock*, gpointer list) {
                             static_cast<WindowedListBase*>(list)->KeepNewest();
                           }),
                           this);
  });
  signal_unrealize().connect([this] { StopKeeping(*this); }, false);
  // rows may have come while another page showed
  signal_map().connect(sigc::mem_fun(*this, &WindowedListBase::LookInSight));
}

void WindowedListBase::SetHead(Gtk::Widget& head) { Keep(head_, head, kHead, headLine_); }

void WindowedListBase::SetTail(Gtk::Widget& tail) { Keep(tail_, tail, kTail, tailLine_); }

void WindowedListBase::Keep(Gtk::Box& box, Gtk::Widget& child, const char* key,
                            const Glib::RefPtr<Gio::ListStore<Item>>& line) {
  box.append(child);
  auto item = Item::Make();
  item->key = key;
  item->kept = &box;
  line->append(item);
}

WindowedListBase::~WindowedListBase() {
  if (gobj()) StopKeeping(*this);
  // the cells go with the view, after this: none may draw through it
  view_->set_factory({});
}

void WindowedListBase::Apply(bool reset, const std::vector<RowSplice>& splices,
                             const std::vector<Glib::RefPtr<Item>>& added, ListEnd older,
                             ListEnd newer) {
  if (reset) texts_.clear();
  std::vector<Glib::RefPtr<Item>> again;
  for (RowSplice splice : splices) {
    // a row that comes again where it was keeps its place and its widget
    while (splice.removed > 0 && splice.added > 0) {
      const auto held = rows_->get_item(static_cast<guint>(splice.start));
      const auto& item = added[splice.from];
      if (held->key != item->key) break;
      held->row = item->row;
      held->group = item->group;
      again.push_back(held);
      ++splice.start, --splice.removed;
      ++splice.from, --splice.added;
    }
    if (splice.removed == 0 && splice.added == 0) continue;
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
  if (grouped_) Shape();
  for (const auto& item : again) item->changed.emit();
  window_.SetEnds(older, newer);
  SetEndLine(newest_ == ListWindow::Newest::Bottom ? above_ : below_, older);
  SetEndLine(newest_ == ListWindow::Newest::Bottom ? below_ : above_, newer);
  Measure();
}

void WindowedListBase::Regroup(const std::function<Glib::ustring(const void*)>& groupOf) {
  std::vector<Glib::RefPtr<Item>> named;
  for (guint i = 0; i < rows_->get_n_items(); ++i) {
    const auto item = rows_->get_item(i);
    const Glib::ustring group = groupOf(item->row.get());
    if (item->group == group) continue;
    item->group = group;
    named.push_back(item);
  }
  if (named.empty()) return;
  Shape();
  for (const auto& item : named) {
    if (item->first) item->changed.emit();
  }
}

// Which rows begin and end a card, after rows came or went.
void WindowedListBase::Shape() {
  const guint count = rows_->get_n_items();
  for (guint i = 0; i < count; ++i) {
    const auto item = rows_->get_item(i);
    if (!cards_ && item->group.empty() && i > 0) item->group = rows_->get_item(i - 1)->group;
    const bool first = i == 0 || rows_->get_item(i - 1)->group != item->group;
    const bool last = i + 1 == count || rows_->get_item(i + 1)->group != item->group;
    if (item->first == first && item->last == last) continue;
    item->first = first;
    item->last = last;
    item->changed.emit();
  }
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

const void* WindowedListBase::HeldRow(const std::string& key) const {
  const auto held = byKey_.find(key);
  return held == byKey_.end() ? nullptr : held->second->row.get();
}

const void* WindowedListBase::HeldRowIf(const std::function<bool(const void*)>& is) const {
  const guint count = rows_->get_n_items();
  for (guint i = 0; i < count; ++i) {
    const guint at = newest_ == ListWindow::Newest::Bottom ? count - 1 - i : i;
    const void* row = rows_->get_item(at)->row.get();
    if (is(row)) return row;
  }
  return nullptr;
}

bool WindowedListBase::GoTo(const std::string& key) {
  const auto held = byKey_.find(key);
  if (held == byKey_.end()) return false;
  guint at = headLine_->get_n_items() + above_->get_n_items();
  for (guint i = 0; rows_->get_item(i) != held->second; ++i) ++at;
  window_.Leave();
  gtk_widget_activate_action(GTK_WIDGET(view_->gobj()), "list.scroll-to-item", "u", at);
  return true;
}

bool WindowedListBase::GoToTop(const std::string& key) {
  if (!GoTo(key)) return false;
  // the rows over it get their real heights as they come into view, and it moves
  constexpr int kMostSteps = 6;
  toTop_ = key;
  steps_ = kMostSteps;
  LookInSight();
  return true;
}

void WindowedListBase::RedrawRows() {
  for (guint i = 0; i < rows_->get_n_items(); ++i) rows_->get_item(i)->changed.emit();
}

void WindowedListBase::AppendText(const std::string& key, const std::string& text) {
  // a row that comes into view later is drawn from all of it
  texts_[key] += text;
  const auto held = byKey_.find(key);
  if (held != byKey_.end()) held->second->grown.emit(text);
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
  LookInSight();
  Measure();
}

void WindowedListBase::Measure() {
  if (!onPlace) return;
  placing_.Once(*this, [this] {
    const auto place = scroller_.get_vadjustment();
    const double end = place->get_value() + place->get_page_size();
    onPlace(end, place->get_upper(), window_.isThrough(end + 1 >= place->get_upper()));
  });
}

void WindowedListBase::JumpToFoot() {
  const auto place = scroller_.get_vadjustment();
  place->set_value(place->get_upper());
}

// After the layout that a scroll or new rows ask for.
void WindowedListBase::LookInSight() {
  if (onInSight) looking_.Once(*this, [this] { SeeInSight(); });
}

void WindowedListBase::SeeInSight() {
  std::vector<std::pair<float, std::string>> rows;
  std::optional<float> toTop;
  for (const Holder* holder : *holders_) {
    const std::string key = holder->key();
    graphene_rect_t at;
    if (key.empty() || !holder->get_mapped() ||
        !gtk_widget_compute_bounds(const_cast<GtkWidget*>(GTK_WIDGET(holder->gobj())),
                                   GTK_WIDGET(scroller_.gobj()), &at)) {
      continue;
    }
    if (key == toTop_) toTop = at.origin.y;
    if (at.origin.y + at.size.height > 0 && at.origin.y < scroller_.get_height())
      rows.emplace_back(at.origin.y, key);
  }
  // what is passed on the way there was not seen
  if (IsMovingToTop(toTop)) return;
  std::sort(rows.begin(), rows.end());
  std::vector<std::string> keys;
  for (auto& row : rows) keys.push_back(std::move(row.second));
  if (keys == inSight_) return;
  inSight_ = keys;
  onInSight(keys);
}

// Moves the row that GoToTop asked for from `y` to the top, once a frame until it stands
// there or the list ends under it. No `y` while the list hasn't made it yet.
bool WindowedListBase::IsMovingToTop(const std::optional<float>& y) {
  if (toTop_.empty()) return false;
  const auto place = scroller_.get_vadjustment();
  const double from = place->get_value();
  const double to = y ? std::clamp(from + static_cast<double>(*y), 0.0,
                                   std::max(0.0, place->get_upper() - place->get_page_size()))
                      : from;
  if ((y && std::abs(to - from) < 1) || --steps_ < 0) {
    toTop_.clear();
    return false;
  }
  place->set_value(to);
  LookInSight();
  return true;
}

void WindowedListBase::StandAtFoot() {
  remove(scroller_);
  foot_ = std::make_unique<AtFoot>(scroller_, *view_);
  append(*foot_);
}

void WindowedListBase::ShowGroups(bool shown) {
  if (groupsShown_ == shown) return;
  groupsShown_ = shown;
  RedrawRows();
}

void WindowedListBase::ScrollPage(bool up) {
  gboolean done = FALSE;
  g_signal_emit_by_name(scroller_.gobj(), "scroll-child",
                        up ? GTK_SCROLL_PAGE_UP : GTK_SCROLL_PAGE_DOWN, FALSE, &done);
}

void WindowedListBase::KeepNewest() {
  if (!window_.follows()) return;
  const auto place = scroller_.get_vadjustment();
  const double newest = newest_ == ListWindow::Newest::Bottom
                            ? std::max(0.0, place->get_upper() - place->get_page_size())
                            : 0;
  // the layout that this move asks for ends here again
  window_.Settle(1 <= std::abs(place->get_value() - newest));
  place->set_value(newest);
}

void WindowedListBase::JumpToNewest() {
  window_.Follow();
  KeepNewest();
}

}  // namespace urnw::sidecar
