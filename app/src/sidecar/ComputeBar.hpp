// The compute balance bar. It stands under the transfer balance's bar wherever the app
// shows that one, and is that bar once more, in dollars: as high, with its corners and its
// gaps, a legend, and one line with the name, what is available and the way on. It begins
// with the storage that the plan includes, which is used before any of the balance. All of
// it is one button that opens the compute balance (T7), whose balance begins with the same
// parts.
//
// Every bar draws the one view of ComputeBarSource, which the window owns and
// ComputeBarFeed fills, so a place that shows a bar has nothing to wire: it can't show one
// that stays empty or leads nowhere. tests/ComputeBarPlacesTest.cpp lists the places.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <utility>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "sidecar/ComputeBarView.hpp"

namespace urnw::sidecar {

class ComputeBarSource {
 public:
  ComputeBarSource() = default;
  ComputeBarSource(const ComputeBarSource&) = delete;
  ComputeBarSource& operator=(const ComputeBarSource&) = delete;

  const ComputeBarView& view() const { return view_; }
  void Show(ComputeBarView view) {
    if (view == view_) return;
    view_ = std::move(view);
    changed_.emit();
  }
  sigc::signal<void()>& signal_changed() { return changed_; }

  // Opens the compute balance over the window that `bar` is in, or on its page there.
  std::function<void(Gtk::Widget& bar)> open;
  // Reads again what couldn't be read.
  std::function<void()> retry;

 private:
  ComputeBarView view_;
  sigc::signal<void()> changed_;
};

// The parts and their legend, which keep their place in every state, so that nothing moves
// when the amounts come. It says nothing to a screen reader: what it stands in does, by
// ComputeBarWords.
class ComputeBarDrawing : public Gtk::Box {
 public:
  ComputeBarDrawing();
  ~ComputeBarDrawing() override;
  void Show(const ComputeBarView& view);

 private:
  void Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height);

  ComputeBarPoints points_{};
  Gtk::DrawingArea bar_;
  Gtk::Widget* storageKey_ = nullptr;
  Gtk::Label* storageWords_ = nullptr;
  gulong contrast_ = 0;
};

// "3.2 GB of 10 GB", as the storage page writes sizes.
std::string IncludedStorageWords(const ComputeBarView& view);
// All of a bar in words: its name, what was used and what there is.
Glib::ustring ComputeBarWords(const ComputeBarView& view);

class ComputeBar : public Gtk::Button {
 public:
  explicit ComputeBar(ComputeBarSource& source);
  ~ComputeBar() override;

 private:
  void Draw();

  ComputeBarSource& source_;
  ComputeBarDrawing drawing_;
  Gtk::Label name_;
  Gtk::Label amount_;
  sigc::connection changed_;
};

}  // namespace urnw::sidecar
