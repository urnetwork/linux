// SPDX-License-Identifier: MPL-2.0
#include "ProgressRing.hpp"

#include <algorithm>

#include <gtk/gtk.h>

#include "AdvancedPresentation.hpp"  // SpeedRingFraction: the progress held to 0..1
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "ThemePalette.hpp"

namespace urnw {
namespace {

// the ring's stroke, the track's and the arc's
constexpr double kStroke = 2.0;

}  // namespace

ProgressRing::ProgressRing(int sizePx) : size_(sizePx) {
  // a progress bar to assistive tech; the role can only be set before the
  // accessible state is first touched
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_PROGRESS_BAR, nullptr);
  set_valign(Gtk::Align::CENTER);
  // the palette's colors are read at each draw: a scheme switch draws again
  theme::OnSchemeChanged(sigc::track_obj([this] { queue_draw(); }, *this));
}

void ProgressRing::SetProgress(double fraction, const Glib::ustring& name) {
  const double next = advanced::SpeedRingFraction(fraction);
  if (next != fraction_) {
    fraction_ = next;
    queue_draw();
  }
  if (name != name_) {
    name_ = name;
    kit::SetAccessibleLabel(*this, name_);
  }
}

void ProgressRing::measure_vfunc(Gtk::Orientation, int, int& minimum, int& natural,
                                 int& minimum_baseline, int& natural_baseline) const {
  minimum = natural = size_;
  minimum_baseline = natural_baseline = -1;
}

void ProgressRing::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
  const double w = get_width();
  const double h = get_height();
  if (w <= 0 || h <= 0) return;
  const graphene_rect_t bounds{{0, 0}, {static_cast<float>(w), static_cast<float>(h)}};
  auto cr = snapshot->append_cairo(&bounds);
  const double side = std::min(w, h);
  const double radius = (side - kStroke) / 2.0;
  if (radius <= 0) return;
  const double cx = w / 2.0, cy = h / 2.0;
  const Rgba track = kUrProgressTrack;
  const Rgba arc = kUrProgressArc;
  cr->set_line_width(kStroke);
  // the track, all the way round
  cr->arc(cx, cy, radius, 0, 2 * G_PI);
  cr->set_source_rgba(track.r, track.g, track.b, track.a);
  cr->stroke();
  // the arc, from twelve o'clock clockwise, as far as the progress; square
  // ends, so a ring at 0 shows none and one at a half shows exactly half
  if (fraction_ <= 0) return;
  const double start = -G_PI / 2;
  cr->arc(cx, cy, radius, start, start + 2 * G_PI * fraction_);
  cr->set_line_cap(Cairo::Context::LineCap::BUTT);
  cr->set_source_rgba(arc.r, arc.g, arc.b, arc.a);
  cr->stroke();
}

}  // namespace urnw
