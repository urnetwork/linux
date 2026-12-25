// A transcript over the whole width of its page, its rows at a readable one, with the
// way back to its newest row while the person reads above it: a run's (T1), and that
// of a session joined from another device (T9). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/ThreadRow.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class Transcript : public Gtk::Overlay {
 public:
  // Over the first row: what the read shows, then a quiet line.
  void ShowRead(const ReadView& view, std::function<void()> retry);
  void ShowNote(const Glib::ustring& note);
  // What stands there in their place, once, as it is made.
  void AddOver(Gtk::Widget& block) { head_.AddBlock(block); }
  // The person reads above the newest row, or is at it.
  void ShowNewest(bool away);

 protected:
  Transcript();
  // Its list, once, as it is made.
  void SetRows(WindowedListBase& rows);
  static Glib::ustring Name();

 private:
  WindowedListBase* rows_ = nullptr;
  Column head_;
  HeadRead read_;
  Gtk::Label* note_ = nullptr;
  Gtk::Button* newest_ = nullptr;
  bool away_ = false;
  std::function<void()> retry_;
};

// A run's rows.
class ThreadList : public Transcript {
 public:
  explicit ThreadList(std::shared_ptr<ThreadLinks> links);
  WindowedList<urnet::SidecarThreadRow>& rows() { return rows_; }
  // Another session, or none: nothing of the last one stays.
  void Empty();

 private:
  WindowedList<urnet::SidecarThreadRow> rows_{ListWindow::Newest::Bottom, Name()};
};

// A run's transcript, and what stands under it in a low window: both scroll as one page.
// The transcript has the page's height and scrolls in itself, so that what is under it
// keeps its place while rows come and grow. Alone, the transcript fills the page.
class ThreadPage : public Gtk::ScrolledWindow {
 public:
  explicit ThreadPage(ThreadList& list);
  void SetUnder(Gtk::Widget* under);  // null for nothing
  void SetHeight(int height);         // the page's, while something is under it
  // Shows what is under it from `part` on, or as much before that as there is room for.
  void GoTo(Gtk::Widget& part);
  void ScrollPage(bool up);

 private:
  bool Scroll(double by);

  ThreadList& list_;
  Gtk::Box both_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Widget* under_ = nullptr;
  Gtk::Widget* part_ = nullptr;
  bool going_ = false;
};

// The messages of a joined session, which open nothing here.
class JoinedList : public Transcript {
 public:
  JoinedList();
  WindowedList<urnet::SidecarSessionJoinRow>& rows() { return rows_; }
  void Empty();

 private:
  WindowedList<urnet::SidecarSessionJoinRow> rows_{ListWindow::Newest::Bottom, Name()};
};

}  // namespace urnw::sidecar::bot
