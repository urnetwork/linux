// SPDX-License-Identifier: MPL-2.0
#include "sidecar/SectionIcon.hpp"

#include <algorithm>

#include "BrandIcons.hpp"
#include "PaneKit.hpp"

namespace urnw::sidecar {

SectionIcon::SectionIcon(Kind kind, int sizePx)
    : size_(sizePx),
      small_(ShapesOf(kind == Kind::Bot ? icons::kBot : icons::kBurner)),
      tiny_(ShapesOf(kind == Kind::Bot ? icons::kBotTiny : icons::kBurnerTiny)) {
  set_halign(Gtk::Align::CENTER);
  set_valign(Gtk::Align::CENTER);
  kit::MarkDecorative(*this);
}

SectionIcon::~SectionIcon() { LeaveScreen(); }

std::vector<SectionIcon::Shape> SectionIcon::ShapesOf(const icons::SectionPicture& picture) {
  std::vector<Shape> shapes;
  for (const icons::SectionPath& path : picture) {
    // tests/SidecarNavigationTest.cpp reads every one
    if (auto segments = glyph::ParsePath(path.data)) {
      shapes.emplace_back(*std::move(segments), path.opacity);
    }
  }
  return shapes;
}

// GTK keeps what was drawn when only the screen's scale changes.
void SectionIcon::on_realize() {
  Gtk::Widget::on_realize();
  LeaveScreen();
  surface_ = GDK_SURFACE(g_object_ref(gtk_native_get_surface(gtk_widget_get_native(gobj()))));
  g_signal_connect_swapped(surface_, "notify::scale", G_CALLBACK(gtk_widget_queue_draw), gobj());
}

void SectionIcon::on_unrealize() {
  LeaveScreen();
  Gtk::Widget::on_unrealize();
}

void SectionIcon::LeaveScreen() {
  if (!surface_) return;
  g_signal_handlers_disconnect_by_data(surface_, gobj());
  g_clear_object(&surface_);
}

void SectionIcon::measure_vfunc(Gtk::Orientation, int, int& minimum, int& natural,
                                int& minimumBaseline, int& naturalBaseline) const {
  minimum = natural = size_;
  minimumBaseline = naturalBaseline = -1;
}

void SectionIcon::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
  const double size = std::min(get_width(), get_height());
  if (size <= 0 || !surface_) return;
  const float area = static_cast<float>(size / icons::kSectionBox * icons::kSectionArea);
  const graphene_rect_t bounds{{(static_cast<float>(get_width()) - area) / 2,
                                (static_cast<float>(get_height()) - area) / 2},
                               {area, area}};
  const auto cr = snapshot->append_cairo(&bounds);
  GdkRGBA color;
  gtk_widget_get_color(GTK_WIDGET(gobj()), &color);
  cr->translate((get_width() - size) / 2, (get_height() - size) / 2);
  cr->scale(size / icons::kSectionBox, size / icons::kSectionBox);
  cr->set_fill_rule(Cairo::Context::FillRule::EVEN_ODD);
  for (const auto& [segments, opacity] :
       icons::DrawsTiny(size, gdk_surface_get_scale(surface_)) ? tiny_ : small_) {
    cr->set_source_rgba(color.red, color.green, color.blue, color.alpha * opacity);
    TraceSegments(cr, segments);
    cr->fill();
  }
}

}  // namespace urnw::sidecar
