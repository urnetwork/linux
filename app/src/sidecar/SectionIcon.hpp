// Bot's and Burner's icon, drawn from SectionPictures.hpp in the widget's text colour and
// decorative: what it stands on says the words. The pixels it gets choose the picture, so a
// window that moves to another screen draws it again.
//
// It moves while its section works (SectionMotion.hpp), and not at all where the desktop
// has animations off. Bot's spiral is a finished picture that turns. Nothing is drawn while
// it is out of sight or while a face holds.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <vector>

#include <gtkmm.h>

#include "GlyphPath.hpp"
#include "sidecar/SectionMotion.hpp"
#include "sidecar/SectionPictures.hpp"

namespace urnw::sidecar {

class SectionIcon : public Gtk::Widget {
 public:
  enum class Kind { Bot, Burner };
  SectionIcon(Kind kind, int sizePx);
  ~SectionIcon() override;

  void SetWorking(bool working);

 protected:
  void on_realize() override;
  void on_unrealize() override;
  void on_map() override;
  void on_unmap() override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

 private:
  using Shape = std::vector<glyph::Segment>;

  void Follow();
  void StopFrames();
  bool Frame(gint64 now);
  bool Step(double seconds, bool moves);
  void LeaveScreen();
  void DrawSpiral(const Glib::RefPtr<Gtk::Snapshot>& snapshot, double size, bool tiny);
  void DrawWheel(const Cairo::RefPtr<Cairo::Context>& cr, bool tiny) const;
  GdkTexture* Busy(double area, bool tiny);  // in the screen's pixels

  const Kind kind_;
  const int size_;
  std::vector<Shape> shapes_;  // Bot's two at rest, or the wheel's people, a ring and a dot
  icons::SpiralTurn spiral_;
  icons::FaceTurn wheel_;
  bool working_ = false;
  guint frames_ = 0;
  gint64 last_ = 0;  // when it last moved, in the frame clock's microseconds
  GdkRGBA color_{};
  GdkTexture* busy_ = nullptr;  // the turning picture as it was made last
  GdkRGBA busyColor_{};
  bool busyTiny_ = false;
  GdkSurface* surface_ = nullptr;  // told of another scale
  sigc::connection animations_;
};

}  // namespace urnw::sidecar
