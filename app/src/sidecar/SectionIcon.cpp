// SPDX-License-Identifier: MPL-2.0
#include "sidecar/SectionIcon.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "BrandIcons.hpp"
#include "PaneKit.hpp"
#include "RuntimePaths.hpp"
#include "UrMotion.hpp"

#ifndef UR_PKGDATADIR
#define UR_PKGDATADIR "/usr/share/urnetwork"
#endif

namespace urnw::sidecar {
namespace {

// Two frames of a 60 Hz screen: Bot's outermost point goes less than a pixel in it.
constexpr gint64 kFrameMicros = 30000;
constexpr double kLongestStep = 0.1;

enum { kRing = icons::kPeople.size(), kDot };

// The design's bot-busy.png or bot-tiny-busy.png, white on clear. Null without the file.
Cairo::RefPtr<Cairo::ImageSurface> BusyPicture(bool tiny) {
  static Cairo::RefPtr<Cairo::ImageSurface> pictures[2];
  static bool read[2] = {};
  if (!read[tiny]) {
    read[tiny] = true;
    const std::string name = tiny ? "bot-tiny-busy.png" : "bot-busy.png";
    const std::string file = ResolveRuntimePath(std::string(UR_PKGDATADIR) + "/" + name,
                                                G_FILE_TEST_IS_REGULAR, "assets/" + name);
    cairo_surface_t* surface = cairo_image_surface_create_from_png(file.c_str());
    if (cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS) {
      pictures[tiny] = Cairo::make_refptr_for_instance(new Cairo::ImageSurface(surface, true));
    } else {
      cairo_surface_destroy(surface);
      g_warning("sidecar: no picture %s", name.c_str());
    }
  }
  return pictures[tiny];
}

}  // namespace

SectionIcon::SectionIcon(Kind kind, int sizePx) : kind_(kind), size_(sizePx) {
  // tests/SidecarNavigationTest.cpp reads every one
  const auto add = [this](const char* path) {
    shapes_.push_back(glyph::ParsePath(path).value_or(Shape()));
  };
  if (kind == Kind::Bot) {
    add(icons::kBot);
    add(icons::kBotTiny);
  } else {
    for (const char* person : icons::kPeople) add(person);
    add(icons::kRing);
    add(icons::kDot);
  }
  set_halign(Gtk::Align::CENTER);
  set_valign(Gtk::Align::CENTER);
  kit::MarkDecorative(*this);
  animations_ = Gtk::Settings::get_default()
                    ->property_gtk_enable_animations()
                    .signal_changed()
                    .connect([this] { Follow(); });
}

SectionIcon::~SectionIcon() {
  animations_.disconnect();
  StopFrames();
  LeaveScreen();
  g_clear_object(&busy_);
}

// ---- motion --------------------------------------------------------------------

void SectionIcon::SetWorking(bool working) {
  if (working == working_) return;
  working_ = working;
  spiral_.SetWorking(working);
  wheel_.SetWorking(working);
  Follow();
}

void SectionIcon::Follow() {
  if (!get_mapped()) return;  // its map asks again
  if (!motion::ShouldAnimate()) {
    StopFrames();
    Step(0, false);
    queue_draw();
  } else if (!frames_) {
    last_ = 0;
    frames_ = add_tick_callback([this](const Glib::RefPtr<Gdk::FrameClock>& clock) {
      if (Frame(clock->get_frame_time())) return true;
      frames_ = 0;
      return false;
    });
  }
}

void SectionIcon::StopFrames() {
  if (frames_) remove_tick_callback(frames_);
  frames_ = 0;
}

bool SectionIcon::Frame(gint64 now) {
  if (last_ && now - last_ < kFrameMicros) return true;
  const double seconds =
      last_ ? std::min(static_cast<double>(now - last_) / G_USEC_PER_SEC, kLongestStep) : 0;
  last_ = now;
  const double turn = wheel_.turn();
  const bool goes = Step(seconds, true);
  if (kind_ == Kind::Bot || turn != wheel_.turn()) queue_draw();
  return goes;
}

bool SectionIcon::Step(double seconds, bool moves) {
  return kind_ == Kind::Bot ? spiral_.Step(seconds, moves) : wheel_.Step(seconds, moves);
}

void SectionIcon::on_map() {
  Gtk::Widget::on_map();
  Follow();
}

void SectionIcon::on_unmap() {
  StopFrames();
  Gtk::Widget::on_unmap();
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

// ---- drawing -------------------------------------------------------------------

void SectionIcon::measure_vfunc(Gtk::Orientation, int, int& minimum, int& natural,
                                int& minimumBaseline, int& naturalBaseline) const {
  minimum = natural = size_;
  minimumBaseline = naturalBaseline = -1;
}

void SectionIcon::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
  const double size = std::min(get_width(), get_height());
  if (size <= 0 || !surface_) return;
  gtk_widget_get_color(GTK_WIDGET(gobj()), &color_);
  const bool tiny = icons::DrawsTiny(size, gdk_surface_get_scale(surface_));
  GtkSnapshot* snap = snapshot->gobj();
  gtk_snapshot_save(snap);
  const graphene_point_t middle{static_cast<float>(get_width()) / 2,
                                static_cast<float>(get_height()) / 2};
  gtk_snapshot_translate(snap, &middle);
  if (kind_ == Kind::Bot) {
    DrawSpiral(snapshot, size, tiny);
  } else {
    const float area = static_cast<float>(size / icons::kSectionBox * icons::kSectionArea);
    const graphene_rect_t bounds{{-area / 2, -area / 2}, {area, area}};
    const auto cr = snapshot->append_cairo(&bounds);
    cr->scale(size / icons::kSectionBox, size / icons::kSectionBox);
    DrawWheel(cr, tiny);
  }
  gtk_snapshot_restore(snap);
}

void SectionIcon::DrawSpiral(const Glib::RefPtr<Gtk::Snapshot>& snapshot, double size, bool tiny) {
  GtkSnapshot* snap = snapshot->gobj();
  if (spiral_.angle() != 0) gtk_snapshot_rotate(snap, static_cast<float>(spiral_.angle()));
  double still = spiral_.still();
  if (spiral_.busy() > 0) {
    const double scale = gdk_surface_get_scale(surface_);
    const double area = size / icons::kSectionBox * icons::kSectionArea * scale;
    if (GdkTexture* picture = Busy(area, tiny)) {
      const float side = static_cast<float>(gdk_texture_get_width(picture) / scale);
      const graphene_rect_t bounds{{-side / 2, -side / 2}, {side, side}};
      gtk_snapshot_push_opacity(snap, spiral_.busy());
      gtk_snapshot_append_texture(snap, picture, &bounds);
      gtk_snapshot_pop(snap);
    } else {
      still = 1;
    }
  }
  if (still <= 0) return;
  const float side = static_cast<float>(size);
  const graphene_rect_t bounds{{-side / 2, -side / 2}, {side, side}};
  const auto cr = snapshot->append_cairo(&bounds);
  cr->scale(size / icons::kSectionBox, size / icons::kSectionBox);
  cr->translate(-icons::kSectionBox / 2, -icons::kSectionBox / 2);
  cr->set_source_rgba(color_.red, color_.green, color_.blue, color_.alpha * still);
  TraceSegments(cr, shapes_[tiny]);
  cr->fill();
}

// The picture in the pixels it takes here and in the icon's colour, made once.
GdkTexture* SectionIcon::Busy(double area, bool tiny) {
  // an even number of them, so its middle is between two, as the icon's is
  const int pixels = 2 * static_cast<int>(std::ceil(area / 2));
  if (busy_ && gdk_texture_get_width(busy_) == pixels && busyTiny_ == tiny &&
      gdk_rgba_equal(&busyColor_, &color_)) {
    return busy_;
  }
  const auto picture = BusyPicture(tiny);
  if (!picture) return nullptr;
  g_clear_object(&busy_);
  const auto made = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, pixels, pixels);
  const auto cr = Cairo::Context::create(made);
  cr->translate((pixels - area) / 2, (pixels - area) / 2);
  cr->scale(area / picture->get_width(), area / picture->get_height());
  cr->set_source_rgba(color_.red, color_.green, color_.blue, color_.alpha);
  cr->mask(picture, 0, 0);
  made->flush();
  GBytes* bytes = g_bytes_new(made->get_data(), static_cast<gsize>(made->get_stride()) * pixels);
  busy_ = gdk_memory_texture_new(pixels, pixels, GDK_MEMORY_DEFAULT, bytes, made->get_stride());
  g_bytes_unref(bytes);
  busyTiny_ = tiny;
  busyColor_ = color_;
  return busy_;
}

void SectionIcon::DrawWheel(const Cairo::RefPtr<Cairo::Context>& cr, bool tiny) const {
  cr->set_fill_rule(Cairo::Context::FillRule::EVEN_ODD);
  const auto faces = icons::WheelAt(wheel_.turn(), tiny);
  for (size_t person = 0; person < faces.size(); ++person) {
    const icons::Face& face = faces[person];
    cr->save();
    cr->translate(face.x, face.y);
    cr->scale(face.head, face.head);
    const auto draw = [&](const Shape& shape, double opacity) {
      if (opacity <= 0) return;
      cr->set_source_rgba(color_.red, color_.green, color_.blue, color_.alpha * opacity);
      TraceSegments(cr, shape);
      cr->fill();
    };
    draw(shapes_[tiny ? kDot : kRing], face.faded);
    draw(shapes_[person], face.lit);
    cr->restore();
  }
}

}  // namespace urnw::sidecar
