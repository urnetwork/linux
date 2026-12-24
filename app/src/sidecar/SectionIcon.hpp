// Bot's and Burner's icon, drawn from SectionPictures.hpp in the widget's text colour and
// decorative: what it stands on says the words. The pixels it gets choose the picture, so a
// window that moves to another screen draws it again.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <utility>
#include <vector>

#include <gtkmm.h>

#include "GlyphPath.hpp"
#include "sidecar/SectionPictures.hpp"

namespace urnw::sidecar {

class SectionIcon : public Gtk::Widget {
 public:
  enum class Kind { Bot, Burner };
  SectionIcon(Kind kind, int sizePx);
  ~SectionIcon() override;

 protected:
  void on_realize() override;
  void on_unrealize() override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

 private:
  using Shape = std::pair<std::vector<glyph::Segment>, double>;  // with its opacity
  static std::vector<Shape> ShapesOf(const icons::SectionPicture& picture);
  void LeaveScreen();

  const int size_;
  const std::vector<Shape> small_;
  const std::vector<Shape> tiny_;
  GdkSurface* surface_ = nullptr;  // told of another scale
};

}  // namespace urnw::sidecar
