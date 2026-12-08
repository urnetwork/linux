// A small determinate progress ring, as the app stores show a download under
// way (owner 2026-12-07, the speed check: "a progress spinner next to latency
// and speed to show progress of the test"): a track all the way round and an
// arc from twelve o'clock, clockwise, as far as the progress. The arc in the
// action blue, the track in the hairline role (ThemePalette.hpp
// kUrProgressArc, kUrProgressTrack), read at each draw and drawn again at a
// scheme switch. A progress bar to assistive tech, named by its owner.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

namespace urnw {

class ProgressRing : public Gtk::Widget {
 public:
  // `sizePx`: the ring's side, about the text's height where it stands.
  explicit ProgressRing(int sizePx);

  // The progress, 0 to 1 (held to it), and the ring's accessible name; each
  // is written only when it changes.
  void SetProgress(double fraction, const Glib::ustring& name);
  double fraction() const { return fraction_; }

 protected:
  void measure_vfunc(Gtk::Orientation orientation, int for_size, int& minimum, int& natural,
                     int& minimum_baseline, int& natural_baseline) const override;
  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

 private:
  int size_;
  double fraction_ = 0;
  Glib::ustring name_;
};

}  // namespace urnw
