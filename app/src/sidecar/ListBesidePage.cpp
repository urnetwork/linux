// SPDX-License-Identifier: MPL-2.0
#include "sidecar/ListBesidePage.hpp"

#include <algorithm>
#include <utility>

#include "sidecar/Measure.hpp"

namespace urnw::sidecar {

// The pages' place. Beside the list it may be narrower than the page in it asks for,
// so the window's edge can always come nearer: the page is cut for the moment until
// the list goes.
class ListBesidePage::Room : public Gtk::Widget {
 public:
  Room(Gtk::Widget& pages, std::function<void()> onLayout)
      : pages_(pages), onLayout_(std::move(onLayout)) {
    set_overflow(Gtk::Overflow::HIDDEN);
    set_hexpand(true);
    set_vexpand(true);
    pages_.insert_at_end(*this);
  }

  // Gives the pages back and tells no one any more: the window may keep it a little
  // longer than its owner.
  void Stop() {
    onLayout_ = [] {};
    pages_.unparent();
    stopped_ = true;
  }

  void SetGives(bool gives) {
    if (gives_ == gives) return;
    gives_ = gives;
    queue_resize();
  }

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override {
    return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
  }

  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override {
    minimum = natural = 0;
    minimumBaseline = naturalBaseline = -1;
    if (stopped_) return;
    const int least = LeastWidth(pages_);
    if (orientation == Gtk::Orientation::HORIZONTAL) {
      const int narrowest = ScaledDip(kTwoPanesMinDip - kListDip, TextScale());
      minimum = gives_ ? std::min(least, narrowest) : least;
      natural = MeasureOf(pages_, orientation, -1, true);
      return;
    }
    const int width = forSize < 0 ? -1 : std::max(forSize, least);
    minimum = MeasureOf(pages_, orientation, width, false);
    natural = MeasureOf(pages_, orientation, width, true);
  }

  void size_allocate_vfunc(int width, int height, int) override {
    if (stopped_) return;
    const int given = std::max(width, LeastWidth(pages_));
    const bool rtl = get_direction() == Gtk::TextDirection::RTL;
    pages_.size_allocate(Gtk::Allocation(rtl ? width - given : 0, 0, given, height), -1);
    onLayout_();
  }

 private:
  Gtk::Widget& pages_;
  std::function<void()> onLayout_;
  bool gives_ = false;
  bool stopped_ = false;
};

ListBesidePage::ListBesidePage(const char* title, Gtk::Widget& pages) : pages_(pages) {
  room_ = Gtk::make_managed<Room>(pages, [this] { OnLayout(); });
  list_ = adw_navigation_page_new(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), title);
  page_ = adw_navigation_page_new(room_->Gtk::Widget::gobj(), title);
  split_ = ADW_NAVIGATION_SPLIT_VIEW(g_object_ref_sink(adw_navigation_split_view_new()));
  adw_navigation_split_view_set_sidebar(split_, list_);
  adw_navigation_split_view_set_content(split_, page_);
  adw_navigation_split_view_set_min_sidebar_width(split_, kListDip);
  adw_navigation_split_view_set_max_sidebar_width(split_, kListDip);
  gtk_widget_add_css_class(GTK_WIDGET(split_), "ur-sc-split");
  g_signal_connect(split_, "notify::show-content",
                   G_CALLBACK(+[](AdwNavigationSplitView* split, GParamSpec*, gpointer data) {
                     const auto& self = *static_cast<ListBesidePage*>(data);
                     if (!self.showing_ && !adw_navigation_split_view_get_show_content(split) &&
                         self.onBack) {
                       self.onBack();
                     }
                   }),
                   this);
}

ListBesidePage::~ListBesidePage() {
  hearing_.disconnect();
  g_signal_handlers_disconnect_by_data(split_, this);
  g_clear_weak_pointer(&openedFrom_);
  g_clear_weak_pointer(&fitted_);
  room_->Stop();
  g_object_unref(split_);
}

void ListBesidePage::SetList(Gtk::Widget& list) {
  listChild_ = &list;
  adw_navigation_page_set_child(list_, list.gobj());
}

int ListBesidePage::ListWidth() const {
  return std::max(ScaledDip(kListDip, TextScale()), listChild_ ? LeastWidth(*listChild_) : 0);
}

PageForm ListBesidePage::Fit(const Route& route, Gtk::Widget& page, const PageRooms& rooms,
                             const std::function<void(int)>& fold) {
  g_set_weak_pointer(&fitted_, page.gobj());
  return fit_.Choose(route, rooms, TextScale(), static_cast<bool>(fold), [&](int width) {
    if (fold) fold(width);
    return LeastWidth(page);
  });
}

// The pages were laid out. A layout under way may not change which widgets show, so
// what follows from it waits.
void ListBesidePage::OnLayout() {
  if (layoutHeard_) return;
  layoutHeard_ = true;
  hearing_ = Glib::signal_idle().connect(
      [this] {
        layoutHeard_ = false;
        if (!open_ || !fitted_ || LeastWidth(*Glib::wrap(fitted_)) == needs_) return false;
        fit_.Forget();
        if (onRefit) onRefit();
        return false;
      },
      Glib::PRIORITY_HIGH_IDLE);
}

bool ListBesidePage::HasFocus(const Gtk::Widget& part) const {
  GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(split_));
  GtkWidget* focus = root ? gtk_root_get_focus(root) : nullptr;
  return focus && gtk_widget_is_ancestor(focus, const_cast<GtkWidget*>(part.gobj()));
}

void ListBesidePage::Show(Form form, bool open, bool first) {
  showing_ = true;
  needs_ = fitted_ ? LeastWidth(*Glib::wrap(fitted_)) : 0;
  const bool inList = listChild_ && HasFocus(*listChild_);
  GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(split_));
  // of a page that closes, its focus is gone by now
  const bool inPage = root && (HasFocus(pages_) || !gtk_root_get_focus(root));
  const bool closes = open_ && !open;
  if (open && inList) g_set_weak_pointer(&openedFrom_, gtk_root_get_focus(root));
  open_ = open;
  if (!open) fit_ = {};  // the next one opened goes where it fits
  // Before the list goes: left to itself the focus would land somewhere in the page and
  // scroll it there. Its first is Back, over what scrolls.
  if (open && inList && form != Form::Beside) pages_.child_focus(Gtk::DirectionType::TAB_FORWARD);
  room_->SetGives(form == Form::Beside);
  SetListShown(form != Form::PageAlone);
  // libadwaita keeps the focus and the scroll as it collapses
  adw_navigation_split_view_set_collapsed(split_, form == Form::OneAtATime ? TRUE : FALSE);
  adw_navigation_split_view_set_show_content(split_, open ? TRUE : FALSE);
  // deeper, back is to the page before, which only the shell knows
  adw_navigation_page_set_can_pop(page_, first ? TRUE : FALSE);
  if (form == Form::Beside && closes && inPage) {
    if (openedFrom_ && gtk_widget_is_ancestor(openedFrom_, GTK_WIDGET(list_))) {
      gtk_widget_grab_focus(openedFrom_);
    } else if (listChild_) {
      listChild_->child_focus(Gtk::DirectionType::TAB_FORWARD);
    }
  }
  showing_ = false;
}

// Out of sight the list keeps its place in the view, and the page does not move in the
// tree.
void ListBesidePage::SetListShown(bool shown) {
  if (gtk_widget_get_visible(GTK_WIDGET(list_)) == (shown ? TRUE : FALSE)) return;
  gtk_widget_set_visible(GTK_WIDGET(list_), shown ? TRUE : FALSE);
  adw_navigation_split_view_set_min_sidebar_width(split_, shown ? kListDip : 0);
  adw_navigation_split_view_set_max_sidebar_width(split_, shown ? kListDip : 0);
  if (shown) {
    gtk_widget_remove_css_class(GTK_WIDGET(split_), "alone");
  } else {
    gtk_widget_add_css_class(GTK_WIDGET(split_), "alone");
  }
}

}  // namespace urnw::sidecar
