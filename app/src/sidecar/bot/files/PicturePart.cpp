// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/PicturePart.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemePalette.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kCrop = "crop";
constexpr double kMostZoom = 8;
constexpr double kHighlight = 0.4;
// a blurred part is drawn from so few of its pixels that nothing in it can be read
constexpr int kBlurredFrom = 24;

bool Draws(const std::string& tool) {
  return tool == urnet::FilePicturePen || tool == urnet::FilePictureHighlight ||
         tool == urnet::FilePictureArrow || tool == urnet::FilePictureBox;
}

}  // namespace

Glib::RefPtr<Gdk::Pixbuf> UprightOf(const FileBytes& content) {
  if (content.empty()) return {};
  try {
    auto loader = Gdk::PixbufLoader::create();
    loader->write(content.data(), content.size());
    loader->close();
    auto pixels = loader->get_pixbuf();
    return pixels ? pixels->apply_embedded_orientation() : pixels;
  } catch (const Glib::Error&) {
    return {};
  }
}

PicturePart::PicturePart(DocumentDoor door)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), door_(std::move(door)) {
  EnsureDocumentCss();
  area_.set_hexpand(true);
  area_.set_vexpand(true);
  area_.set_content_height(240);
  area_.set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    Draw(cr, width, height);
  });
  append(area_);
  location_ = MakeWords(T_("file_doc_location",
                           "This picture says where it was taken. What you share or export "
                           "doesn’t."), "ur-sc-detail");
  append(*location_);
  blurs_ = MakeWords(T_("file_doc_blur_note",
                        "Saving replaces the pixels under the blur. Nobody can bring them back."), "ur-sc-detail");
  append(*blurs_);

  auto pull = Gtk::GestureDrag::create();
  pull->signal_drag_begin().connect([this](double x, double y) {
    movedFrom_ = moved_;
    drawn_.clear();
    if (!tool_.empty() && editable_) drawn_.push_back(InPicture(x, y));
  });
  pull->signal_drag_update().connect([this, pull](double x, double y) {
    double left = 0;
    double top = 0;
    if (!pull->get_start_point(left, top)) return;
    if (drawn_.empty()) {
      moved_ = {movedFrom_.x + x, movedFrom_.y + y};
    } else {
      const Point at = InPicture(left + x, top + y);
      const bool line = tool_ == urnet::FilePicturePen || tool_ == urnet::FilePictureHighlight;
      if (!line && drawn_.size() > 1) drawn_.pop_back();
      drawn_.push_back(at);
      if (tool_ == kCrop) cut_ = std::pair(drawn_.front(), at);
    }
    area_.queue_draw();
  });
  pull->signal_drag_end().connect([this](double, double) { Finish(); });
  area_.add_controller(pull);
  auto wheel = Gtk::EventControllerScroll::create();
  wheel->set_flags(Gtk::EventControllerScroll::Flags::VERTICAL);
  wheel->signal_scroll().connect(
      [this](double, double dy) {
        Zoom(std::pow(1.15, -dy), area_.get_width() / 2.0, area_.get_height() / 2.0);
        return true;
      },
      false);
  area_.add_controller(wheel);
  auto pinch = Gtk::GestureZoom::create();
  pinch->signal_begin().connect([this](Gdk::EventSequence*) { zoomedFrom_ = zoom_; });
  pinch->signal_scale_changed().connect([this, pinch = pinch.get()](double by) {
    double x = 0;
    double y = 0;
    pinch->get_bounding_box_center(x, y);
    Zoom(zoomedFrom_ * by / zoom_, x, y);
  });
  area_.add_controller(pinch);

  toolLine_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
  toolLine_.set_hexpand(true);
  toolLine_.set_child(toolBox_);
  toolBox_.add_css_class("ur-doc-tools");
  const auto turn = [this](const char* icon, const Glib::ustring& name, bool right) {
    auto* button = MakeIconButton(icon, name, [this, right] {
      Act([right](const DocumentDoor::Controller& c) { c.turnPicture(right); });
    });
    toolBox_.append(*button);
    turns_.push_back(button);
  };
  turn("object-rotate-left-symbolic", T_("file_doc_turn_left", "Turn left"), false);
  turn("object-rotate-right-symbolic", T_("file_doc_turn_right", "Turn right"), true);
  const auto tool = [this](const std::string& id, const Glib::ustring& name) {
    auto* button = Gtk::make_managed<Gtk::ToggleButton>(name);
    button->add_css_class("flat");
    button->signal_toggled().connect([this, button, id] {
      if (!settingTools_) SetTool(button->get_active() ? id : std::string());
    });
    toolBox_.append(*button);
    toolButtons_[id] = button;
  };
  tool(kCrop, T_("file_doc_crop", "Crop"));
  for (const char* id : {urnet::FilePicturePen, urnet::FilePictureHighlight,
                         urnet::FilePictureArrow, urnet::FilePictureBox, urnet::FilePictureBlur})
    tool(id, FileMarkWords(id));
  colors_ = Gtk::make_managed<ChoiceButton>(T_("file_doc_tools", "Formatting"));
  toolBox_.append(*colors_);
  widths_ = Gtk::make_managed<ChoiceButton>(T_("file_doc_tools", "Formatting"));
  toolBox_.append(*widths_);
  cancel_ = MakeButton(ButtonKind::Text, {T_("cancel", "Cancel"), [this] { SetTool({}); }});
  toolBox_.append(*cancel_);
  done_ = MakeButton(ButtonKind::Secondary, {T_("done", "Done"), [this] {
                                               if (!cut_) return;
                                               const auto [a, b] = *cut_;
                                               const auto whole = [](double of) {
                                                 return static_cast<int64_t>(std::llround(of));
                                               };
                                               const int64_t left = whole(std::min(a.x, b.x));
                                               const int64_t top = whole(std::min(a.y, b.y));
                                               const int64_t right = whole(std::max(a.x, b.x));
                                               const int64_t bottom = whole(std::max(a.y, b.y));
                                               Act([=](const DocumentDoor::Controller& c) {
                                                 c.cropPicture(left, top, right, bottom);
                                               });
                                               SetTool({});
                                             }});
  toolBox_.append(*done_);
  DrawTools();
}

void PicturePart::Act(std::function<void(const DocumentDoor::Controller&)> act) {
  door_.act(std::move(act));
}

void PicturePart::Clear() {
  picture_ = {};
  fileRevision_ = -1;
  pixels_.reset();
  unread_ = false;
  zoom_ = 1;
  moved_ = {};
  SetTool({});
}

void PicturePart::Show(const urnet::FileEditorView& view) {
  if (!view.document || !view.document->picture) return;
  const urnet::FilePicture before = std::exchange(picture_, *view.document->picture);
  editable_ = view.editable;
  if (before.width != picture_.width || before.height != picture_.height) {
    zoom_ = 1;
    moved_ = {};
  }
  if (picture_.file_revision != fileRevision_) {
    fileRevision_ = picture_.file_revision;
    ReadFile();
  }
  location_->set_visible(picture_.has_location);
  DrawTools();
  area_.queue_draw();
}

void PicturePart::ReadFile() {
  door_.file([this, revision = fileRevision_, opens = picture_.needs_opening,
              alive = std::weak_ptr<bool>(alive_)](const FileBytes& content) {
    if (alive.expired() || revision != fileRevision_) return;
    auto pixels = UprightOf(content);
    if (opens) {
      // the shared code can't read it, and this system may: nothing where it can't either
      FileBytes png;
      if (pixels) {
        gchar* made = nullptr;
        gsize size = 0;
        try {
          pixels->save_to_buffer(made, size, "png");
          png.assign(reinterpret_cast<const uint8_t*>(made),
                     reinterpret_cast<const uint8_t*>(made) + size);
        } catch (const Glib::Error&) {
          png.clear();
        }
        g_free(made);
      }
      Act([png](const DocumentDoor::Controller& c) {
        c.putPicture(png.data(), static_cast<int32_t>(png.size()));
      });
      return;
    }
    unread_ = !pixels;
    pixels_ = std::move(pixels);
    area_.queue_draw();
  });
}

// ---- places ------------------------------------------------------------------------------

double PicturePart::scale() const {
  if (picture_.width <= 0 || picture_.height <= 0) return 1;
  const double fits = std::min(area_.get_width() / static_cast<double>(picture_.width),
                               area_.get_height() / static_cast<double>(picture_.height));
  return std::min(fits, 1.0) * zoom_;
}

PicturePart::Point PicturePart::origin() const {
  const double by = scale();
  return {(area_.get_width() - static_cast<double>(picture_.width) * by) / 2 + moved_.x,
          (area_.get_height() - static_cast<double>(picture_.height) * by) / 2 + moved_.y};
}

PicturePart::Point PicturePart::InPicture(double x, double y) const {
  const Point from = origin();
  const double by = std::max(scale(), 1e-6);
  return {std::clamp((x - from.x) / by, 0.0, static_cast<double>(picture_.width)),
          std::clamp((y - from.y) / by, 0.0, static_cast<double>(picture_.height))};
}

void PicturePart::Zoom(double by, double x, double y) {
  const double next = std::clamp(zoom_ * by, 1.0, kMostZoom);
  const double grows = next / zoom_;
  const double middleX = area_.get_width() / 2.0;
  const double middleY = area_.get_height() / 2.0;
  // what is under the fingers stays there
  moved_ = {(moved_.x - (x - middleX)) * grows + (x - middleX),
            (moved_.y - (y - middleY)) * grows + (y - middleY)};
  zoom_ = next;
  if (zoom_ == 1) moved_ = {};
  area_.queue_draw();
}

// ---- drawing -----------------------------------------------------------------------------

void PicturePart::DrawPixels(const Cairo::RefPtr<Cairo::Context>& cr) {
  if (!pixels_) return;
  cr->save();
  cr->translate(-static_cast<double>(picture_.left), -static_cast<double>(picture_.top));
  const auto wide = static_cast<double>(picture_.full_width);
  const auto high = static_cast<double>(picture_.full_height);
  switch (picture_.turn_count % 4) {
    case 1:
      cr->translate(high, 0);
      break;
    case 2:
      cr->translate(wide, high);
      break;
    case 3:
      cr->translate(0, wide);
      break;
    default:
      break;
  }
  cr->rotate(static_cast<double>(picture_.turn_count % 4) * G_PI / 2);
  // the sdk's own count of pixels is the one that marks are in
  cr->scale(wide / std::max(1, pixels_->get_width()), high / std::max(1, pixels_->get_height()));
  Gdk::Cairo::set_source_pixbuf(cr, pixels_, 0, 0);
  cr->paint();
  cr->restore();
}

void PicturePart::DrawMark(const Cairo::RefPtr<Cairo::Context>& cr, const std::string& kind,
                           const std::string& color, double width,
                           const std::vector<Point>& points) {
  if (points.empty()) return;
  const Point& first = points.front();
  const Point& last = points.back();
  if (kind == urnet::FilePictureBlur || kind == kCrop) {
    const double left = std::min(first.x, last.x);
    const double top = std::min(first.y, last.y);
    const double wide = std::abs(last.x - first.x);
    const double high = std::abs(last.y - first.y);
    if (wide < 1 || high < 1) return;
    if (kind == kCrop) {
      // what goes is darkened
      cr->save();
      cr->set_fill_rule(Cairo::Context::FillRule::EVEN_ODD);
      cr->rectangle(0, 0, static_cast<double>(picture_.width),
                    static_cast<double>(picture_.height));
      cr->rectangle(left, top, wide, high);
      cr->set_source_rgba(0, 0, 0, 0.55);
      cr->fill();
      cr->restore();
      return;
    }
    const int across = std::max(1, static_cast<int>(wide / kBlurredFrom));
    const int down = std::max(1, static_cast<int>(high / kBlurredFrom));
    auto small = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, across, down);
    auto into = Cairo::Context::create(small);
    into->scale(across / wide, down / high);
    into->translate(-left, -top);
    DrawPixels(into);
    small->flush();
    cr->save();
    cr->rectangle(left, top, wide, high);
    cr->clip();
    cr->translate(left, top);
    cr->scale(wide / across, high / down);
    auto pattern = Cairo::SurfacePattern::create(small);
    pattern->set_filter(Cairo::SurfacePattern::Filter::BILINEAR);
    pattern->set_extend(Cairo::Pattern::Extend::PAD);
    cr->set_source(pattern);
    cr->paint();
    cr->restore();
    return;
  }
  Gdk::RGBA of;
  if (!of.set(color)) of.set("#000000");
  cr->save();
  cr->set_line_width(width);
  cr->set_line_cap(Cairo::Context::LineCap::ROUND);
  cr->set_line_join(Cairo::Context::LineJoin::ROUND);
  cr->set_source_rgba(of.get_red(), of.get_green(), of.get_blue(),
                      kind == urnet::FilePictureHighlight ? kHighlight : 1);
  if (kind == urnet::FilePictureBox) {
    cr->rectangle(std::min(first.x, last.x), std::min(first.y, last.y), std::abs(last.x - first.x),
                  std::abs(last.y - first.y));
  } else if (kind == urnet::FilePictureArrow) {
    const double turn = std::atan2(last.y - first.y, last.x - first.x);
    const double head = std::max(width * 4, 8.0);
    cr->move_to(first.x, first.y);
    cr->line_to(last.x, last.y);
    for (const double side : {-0.5, 0.5}) {
      cr->move_to(last.x, last.y);
      cr->line_to(last.x - head * std::cos(turn + side), last.y - head * std::sin(turn + side));
    }
  } else {
    cr->move_to(first.x, first.y);
    for (const Point& point : points) cr->line_to(point.x, point.y);
  }
  cr->stroke();
  cr->restore();
}

void PicturePart::Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
  if (unread_) {
    auto layout = area_.create_pango_layout(FileReadOnlyWords("picture"));
    layout->set_width(std::max(1, width - 32) * Pango::SCALE);
    layout->set_alignment(Pango::Alignment::CENTER);
    const Rgba muted(kUrTextMuted);
    cr->set_source_rgba(muted.r, muted.g, muted.b, 1);
    cr->move_to(16, height / 2.0 - 16);
    layout->show_in_cairo_context(cr);
    return;
  }
  if (!pixels_ || picture_.width <= 0) return;
  const Point from = origin();
  cr->translate(from.x, from.y);
  cr->scale(scale(), scale());
  cr->rectangle(0, 0, static_cast<double>(picture_.width), static_cast<double>(picture_.height));
  cr->clip();
  DrawPixels(cr);
  for (const auto& mark : ValuesOf(picture_.marks)) {
    std::vector<Point> points;
    const auto& places = ValuesOf(mark.points);
    for (size_t i = 0; i + 1 < places.size(); i += 2)
      points.push_back({static_cast<double>(places[i]), static_cast<double>(places[i + 1])});
    DrawMark(cr, mark.kind_id, mark.color, static_cast<double>(mark.width), points);
  }
  const auto& colors = ValuesOf(picture_.colors);
  const auto& widths = ValuesOf(picture_.widths);
  if (tool_ == kCrop) {
    if (cut_) DrawMark(cr, kCrop, {}, 0, {cut_->first, cut_->second});
  } else if (!drawn_.empty()) {
    DrawMark(cr, tool_, color_ < colors.size() ? colors[color_] : std::string(),
             width_ < widths.size() ? static_cast<double>(widths[width_]) : 3, drawn_);
  }
}

// ---- the tools ---------------------------------------------------------------------------

void PicturePart::Finish() {
  const std::vector<Point> points = std::exchange(drawn_, {});
  if (points.size() < 2 || tool_ == kCrop) return;
  const auto whole = [](double of) { return static_cast<int64_t>(std::llround(of)); };
  const Point& first = points.front();
  const Point& last = points.back();
  if (tool_ == urnet::FilePictureBlur) {
    Act([left = whole(std::min(first.x, last.x)), top = whole(std::min(first.y, last.y)),
         right = whole(std::max(first.x, last.x)),
         bottom = whole(std::max(first.y, last.y))](const DocumentDoor::Controller& c) {
      c.blurPicture(left, top, right, bottom);
    });
    return;
  }
  const auto& colors = ValuesOf(picture_.colors);
  const auto& widths = ValuesOf(picture_.widths);
  if (color_ >= colors.size() || width_ >= widths.size()) return;
  std::string text;
  for (const Point& point : points)
    text += (text.empty() ? "" : " ") + std::to_string(whole(point.x)) + "," +
            std::to_string(whole(point.y));
  Act([kind = tool_, color = colors[color_], width = widths[width_], text](
          const DocumentDoor::Controller& c) { c.markPicture(kind, color, width, text); });
}

void PicturePart::SetTool(const std::string& tool) {
  tool_ = tool;
  drawn_.clear();
  cut_.reset();
  if (tool == kCrop)
    cut_ = std::pair(Point{}, Point{static_cast<double>(picture_.width),
                                    static_cast<double>(picture_.height)});
  DrawTools();
  area_.queue_draw();
}

bool PicturePart::StepBack() {
  if (tool_.empty()) return false;
  SetTool({});
  return true;
}

void PicturePart::DrawTools() {
  toolBox_.set_sensitive(editable_);
  settingTools_ = true;
  for (const auto& [id, button] : toolButtons_) button->set_active(id == tool_);
  settingTools_ = false;
  const bool crops = tool_ == kCrop;
  cancel_->set_visible(crops);
  done_->set_visible(crops);
  blurs_->set_visible(tool_ == urnet::FilePictureBlur);
  const auto& colors = ValuesOf(picture_.colors);
  const auto& widths = ValuesOf(picture_.widths);
  colors_->set_visible(Draws(tool_) && !colors.empty());
  widths_->set_visible(Draws(tool_) && !widths.empty());
  std::vector<Action> choices;
  for (size_t at = 0; at < colors.size(); ++at)
    choices.push_back({FileColorWords(at), [this, at] {
                         color_ = at;
                         DrawTools();
                       }, false, true, at == color_});
  colors_->Show(FileColorWords(color_), choices);
  choices.clear();
  for (size_t at = 0; at < widths.size(); ++at)
    choices.push_back({FileWidthWords(at), [this, at] {
                         width_ = at;
                         DrawTools();
                       }, false, true, at == width_});
  widths_->Show(FileWidthWords(width_), choices);
}

}  // namespace urnw::sidecar::bot
