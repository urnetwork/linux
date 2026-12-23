// A section's list and the page open from it, on libadwaita's split view: side by
// side while the page fits there, and one at a time where it doesn't (PageFit). A
// page that is typed in or scrolled down stays so when the form changes.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <adwaita.h>
#include <gtkmm.h>

#include "sidecar/Navigation.hpp"

namespace urnw::sidecar {

class ListBesidePage {
 public:
  enum class Form {
    Beside,
    PageAlone,   // a window with room for a list, and a page that needs it all
    OneAtATime,  // a narrow window: the page slides over the list
  };

  // `pages` holds the open pages, one of them in sight.
  ListBesidePage(const char* title, Gtk::Widget& pages);
  ~ListBesidePage();

  ListBesidePage(const ListBesidePage&) = delete;
  ListBesidePage& operator=(const ListBesidePage&) = delete;

  Gtk::Widget& widget() { return *Glib::wrap(GTK_WIDGET(split_)); }
  void SetList(Gtk::Widget& list);
  // The width the list takes where it stands beside a page.
  int ListWidth() const;

  // How `page`, in `pages` or deeper, stands in these rooms. One of today's folds by a
  // width of the window with `fold`, and the last it is told is the one to keep.
  PageForm Fit(const Route& route, Gtk::Widget& page, const PageRooms& rooms,
               const std::function<void(int)>& fold);
  // `open`: a page is, and shows. `first`: its way back is to the list.
  void Show(Form form, bool open, bool first);

  // The person went back to the list by the view's own way, its gesture.
  std::function<void()> onBack;
  // The page last fitted asks for another width now: its words or its rows changed.
  std::function<void()> onRefit;

 private:
  class Room;

  void SetListShown(bool shown);
  bool HasFocus(const Gtk::Widget& part) const;
  void OnLayout();

  Gtk::Widget& pages_;
  Room* room_ = nullptr;
  AdwNavigationSplitView* split_ = nullptr;
  AdwNavigationPage* list_ = nullptr;
  AdwNavigationPage* page_ = nullptr;
  Gtk::Widget* listChild_ = nullptr;
  GtkWidget* openedFrom_ = nullptr;  // what had the focus in the list, held weakly
  PageFit fit_;
  GtkWidget* fitted_ = nullptr;  // the page, held weakly
  int needs_ = 0;                // its least width when it was laid out
  bool layoutHeard_ = false;
  bool open_ = false;
  bool showing_ = false;  // what the view says now is Show's own doing
  sigc::connection hearing_;
};

}  // namespace urnw::sidecar
