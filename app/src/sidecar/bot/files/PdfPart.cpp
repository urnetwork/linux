// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/PdfPart.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>

#ifdef UR_HAVE_WEBKIT
#include <webkit/webkit.h>
#endif

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemePalette.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kPdf = "application/pdf";
constexpr int kFormWidth = 360;

using Strokes = std::vector<std::vector<PagePoint>>;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

void Stroke(const Cairo::RefPtr<Cairo::Context>& cr, const Strokes& strokes,
            const std::string& color, double width) {
  Gdk::RGBA of;
  if (!of.set(color)) of.set("#000000");
  cr->set_source_rgba(of.get_red(), of.get_green(), of.get_blue(), 1);
  cr->set_line_width(width);
  cr->set_line_cap(Cairo::Context::LineCap::ROUND);
  cr->set_line_join(Cairo::Context::LineJoin::ROUND);
  for (const auto& stroke : strokes) {
    if (stroke.empty()) continue;
    cr->move_to(stroke.front().x, stroke.front().y);
    for (const PagePoint& point : stroke) cr->line_to(point.x, point.y);
    cr->stroke();
  }
}

#ifdef UR_HAVE_WEBKIT
// Only the file itself is shown: no link in it leads anywhere, and nothing is fetched.
gboolean OnlyTheFile(WebKitWebView*, WebKitPolicyDecision* decision,
                     WebKitPolicyDecisionType type, gpointer) {
  if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) return FALSE;
  auto* action = webkit_navigation_policy_decision_get_navigation_action(
      WEBKIT_NAVIGATION_POLICY_DECISION(decision));
  WebKitURIRequest* request = action ? webkit_navigation_action_get_request(action) : nullptr;
  const char* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
  const std::string to = uri ? uri : "";
  const bool own = type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
                   (to.rfind("about:", 0) == 0 || to.rfind("webkit-pdfjs-viewer:", 0) == 0);
  if (own) {
    webkit_policy_decision_use(decision);
  } else {
    webkit_policy_decision_ignore(decision);
  }
  return TRUE;
}

Gtk::Widget* MakePages() {
  WebKitNetworkSession* session = webkit_network_session_new_ephemeral();
  GtkWidget* view = GTK_WIDGET(
      g_object_new(WEBKIT_TYPE_WEB_VIEW, "network-session", session, nullptr));
  g_object_unref(session);
  if (!webkit_web_view_can_show_mime_type(WEBKIT_WEB_VIEW(view), kPdf)) {
    g_object_ref_sink(view);
    g_object_unref(view);
    return nullptr;
  }
  WebKitSettings* settings = webkit_web_view_get_settings(WEBKIT_WEB_VIEW(view));
  webkit_settings_set_enable_developer_extras(settings, FALSE);
  webkit_settings_set_enable_back_forward_navigation_gestures(settings, FALSE);
  webkit_settings_set_javascript_can_open_windows_automatically(settings, FALSE);
  webkit_settings_set_enable_html5_local_storage(settings, FALSE);
  g_signal_connect(view, "decide-policy", G_CALLBACK(OnlyTheFile), nullptr);
  auto* made = Gtk::manage(Glib::wrap(view));
  made->set_hexpand(true);
  made->set_vexpand(true);
  return made;
}
#else
Gtk::Widget* MakePages() { return nullptr; }
#endif

}  // namespace

FileBytes PaintedWords(Gtk::Widget& by, const urnet::FileWords& words) {
  if (words.width <= 0 || words.height <= 0 || words.width > 8192 || words.height > 8192) return {};
  auto surface = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,
                                             static_cast<int>(words.width),
                                             static_cast<int>(words.height));
  auto cr = Cairo::Context::create(surface);
  auto layout = by.create_pango_layout(words.text);
  auto font = by.get_pango_context()->get_font_description();
  font.set_absolute_size(static_cast<double>(words.size) * Pango::SCALE);
  layout->set_font_description(font);
  if (words.is_long) {
    layout->set_width(static_cast<int>(words.width) * Pango::SCALE);
    layout->set_wrap(Pango::WrapMode::WORD_CHAR);
  }
  cr->set_source_rgba(0, 0, 0, 1);
  layout->show_in_cairo_context(cr);
  surface->flush();
  FileBytes png;
  try {
    surface->write_to_png_stream([&png](const unsigned char* data, unsigned int length) {
      png.insert(png.end(), data, data + length);
      return Cairo::ErrorStatus(CAIRO_STATUS_SUCCESS);
    });
  } catch (const std::exception&) {
    return {};
  }
  return png;
}

// ---- a page's outline --------------------------------------------------------------------

PageOutline::PageOutline(std::function<void(PagePoint)> pressed) : pressed_(std::move(pressed)) {
  set_content_width(360);
  set_content_height(440);
  set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& cr, int, int) { Draw(cr); });
  auto pull = Gtk::GestureDrag::create();
  const auto tell = [this](double x, double y) {
    const PagePoint from = origin();
    pressed_({std::clamp((x - from.x) / scale(), 0.0, size_.x),
              std::clamp((y - from.y) / scale(), 0.0, size_.y)});
  };
  pull->signal_drag_begin().connect(tell);
  pull->signal_drag_update().connect([pull = pull.get(), tell](double x, double y) {
    double left = 0;
    double top = 0;
    if (pull->get_start_point(left, top)) tell(left + x, top + y);
  });
  add_controller(pull);
}

double PageOutline::scale() const {
  return std::max(1e-3, std::min(get_width() / size_.x, get_height() / size_.y));
}

PagePoint PageOutline::origin() const {
  return {(get_width() - size_.x * scale()) / 2, (get_height() - size_.y * scale()) / 2};
}

void PageOutline::Show(const urnet::FilePdf& pdf, int64_t page) {
  const auto& pages = ValuesOf(pdf.pages);
  if (page >= 0 && page < static_cast<int64_t>(pages.size())) {
    const auto& of = pages[static_cast<size_t>(page)];
    size_ = {std::max(1.0, of.width), std::max(1.0, of.height)};
  }
  fields_.clear();
  added_.clear();
  for (const auto& field : ValuesOf(pdf.fields)) {
    if (field.page == page) fields_.push_back(field);
  }
  for (const auto& added : ValuesOf(pdf.added)) {
    if (added.page == page) added_.push_back(added);
  }
  queue_draw();
}

void PageOutline::SetDrawing(Strokes strokes, const std::string& color, double width) {
  strokes_ = std::move(strokes);
  color_ = color;
  width_ = width;
  queue_draw();
}

void PageOutline::Draw(const Cairo::RefPtr<Cairo::Context>& cr) {
  const PagePoint from = origin();
  cr->translate(from.x, from.y);
  cr->scale(scale(), scale());
  // paper is white in every theme
  cr->rectangle(0, 0, size_.x, size_.y);
  cr->set_source_rgba(1, 1, 1, 1);
  cr->fill();
  cr->rectangle(0, 0, size_.x, size_.y);
  cr->clip();
  const auto box = [&](double left, double top, double right, double bottom) {
    cr->rectangle(left, top, right - left, bottom - top);
    cr->set_source_rgba(0.4, 0.45, 0.5, 1);
    cr->set_line_width(1);
    cr->stroke();
  };
  const auto write = [&](const std::string& text, double left, double top, double right) {
    auto layout = create_pango_layout(Shown(text));
    auto font = get_pango_context()->get_font_description();
    font.set_absolute_size(10 * Pango::SCALE);
    layout->set_font_description(font);
    layout->set_single_paragraph_mode(true);
    layout->set_ellipsize(Pango::EllipsizeMode::END);
    layout->set_width(static_cast<int>(std::max(1.0, right - left - 4)) * Pango::SCALE);
    cr->move_to(left + 2, top + 1);
    cr->set_source_rgba(0.2, 0.22, 0.25, 1);
    layout->show_in_cairo_context(cr);
  };
  for (const auto& field : fields_) {
    box(field.left, field.top, field.right, field.bottom);
    const bool words = field.kind_id == urnet::FilePdfFieldText ||
                       field.kind_id == urnet::FilePdfFieldChoice;
    if (words)
      write(field.is_secret || field.value.empty() ? (field.label.empty() ? field.name : field.label)
                                                   : field.value,
            field.left, field.top, field.right);
  }
  for (const auto& added : added_) {
    box(added.left, added.top, added.right, added.bottom);
    if (added.is_note) write(added.text, added.right, added.top, size_.x);
  }
  Stroke(cr, strokes_, color_, width_);
}

// ---- the sheets --------------------------------------------------------------------------

namespace {

// One of a file's pages, from the first.
class PageChoice : public Gtk::Box {
 public:
  PageChoice(size_t count, std::function<void(int64_t)> chosen)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 8) {
    append(*MakeWords(T_("file_doc_page", "Page")));
    auto* number = Gtk::make_managed<Gtk::SpinButton>(
        Gtk::Adjustment::create(1, 1, static_cast<double>(std::max<size_t>(1, count)), 1, 10), 1, 0);
    kit::SetAccessibleLabel(*number, T_("file_doc_page", "Page"));
    number->signal_value_changed().connect([number, chosen = std::move(chosen)] {
      chosen(static_cast<int64_t>(number->get_value_as_int()) - 1);
    });
    append(*number);
    set_visible(count > 1);
  }
};

class NoteSheet : public Sheet {
 public:
  NoteSheet(Gtk::Widget& over, const urnet::FilePdf& pdf,
            std::function<void(int64_t page, PagePoint at, const std::string& text)> add)
      : Sheet(over, T_("file_doc_note", "Note")),
        pdf_(pdf),
        outline_([this](PagePoint at) {
          at_ = at;
          // a small sign where it goes
          outline_.SetDrawing({{{at.x - 6, at.y}, {at.x + 6, at.y}}, {{at.x, at.y - 6}, {at.x, at.y + 6}}},
                              "#D92D20", 2);
          Fit();
        }) {
    column().append(*MakeWords(T_("file_doc_note_place",
                                  "Tap where the note goes"), "ur-sc-detail"));
    column().append(*Gtk::make_managed<PageChoice>(ValuesOf(pdf_.pages).size(), [this](int64_t page) {
      page_ = page;
      at_.reset();
      outline_.SetDrawing({}, {}, 1);
      outline_.Show(pdf_, page_);
      Fit();
    }));
    column().append(outline_);
    outline_.Show(pdf_, 0);
    text_.set_placeholder_text(T_("file_doc_note_text", "Note text"));
    text_.add_css_class("ur-sc-field");
    kit::SetAccessibleLabel(text_, T_("file_doc_note_text", "Note text"));
    text_.signal_changed().connect([this] { Fit(); });
    column().append(text_);
    SetFoot({T_("file_doc_add", "Add"), [this, add = std::move(add)] {
               if (!at_) return;
               add(page_, *at_, text_.get_text().raw());
               close();
             }});
    Fit();
  }

 private:
  void Fit() {
    if (primary()) primary()->set_sensitive(at_.has_value() && text_.get_text_length() > 0);
  }

  const urnet::FilePdf pdf_;
  int64_t page_ = 0;
  std::optional<PagePoint> at_;
  PageOutline outline_;
  Gtk::Entry text_;
};

// First it is drawn, then it stands on the page to be moved and sized.
class SignSheet : public Sheet {
 public:
  SignSheet(Gtk::Widget& over, const urnet::FilePdf& pdf,
            std::function<void(int64_t page, const std::string& color, double width,
                               const std::string& points)>
                add)
      : Sheet(over, T_("file_doc_sign", "Sign")), pdf_(pdf), add_(std::move(add)), outline_([this](PagePoint at) {
          at_ = at;
          Place();
        }) {
    column().append(*MakeWords(T_("file_doc_sign_note",
                                  "This puts a drawing of your signature on the page. It isn’t "
                                  "a digital certificate."), "ur-sc-detail"));
    auto* tools = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
    colors_ = Gtk::make_managed<ChoiceButton>(T_("file_doc_tools", "Formatting"));
    widths_ = Gtk::make_managed<ChoiceButton>(T_("file_doc_tools", "Formatting"));
    tools->append(*colors_);
    tools->append(*widths_);
    tools->append(*MakeButton(ButtonKind::Text, {T_("file_doc_clear", "Clear"), [this] {
                                                   strokes_.clear();
                                                   Fit();
                                                 }}));
    drawing_.append(*tools);
    pad_.set_content_width(420);
    pad_.set_content_height(180);
    pad_.add_css_class("ur-sc-field");
    kit::SetAccessibleLabel(pad_, T_("file_doc_sign", "Sign"));
    pad_.set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
      cr->rectangle(0, 0, width, height);
      cr->set_source_rgba(1, 1, 1, 1);
      cr->fill();
      Stroke(cr, strokes_, color(), width_() * 1.5);
    });
    auto pull = Gtk::GestureDrag::create();
    pull->signal_drag_begin().connect([this](double x, double y) {
      strokes_.push_back({{x, y}});
      pad_.queue_draw();
    });
    pull->signal_drag_update().connect([this, pull = pull.get()](double x, double y) {
      double left = 0;
      double top = 0;
      if (strokes_.empty() || !pull->get_start_point(left, top)) return;
      strokes_.back().push_back({left + x, top + y});
      pad_.queue_draw();
    });
    pull->signal_drag_end().connect([this](double, double) { Fit(); });
    pad_.add_controller(pull);
    drawing_.append(pad_);
    column().append(drawing_);

    placing_.append(*Gtk::make_managed<PageChoice>(ValuesOf(pdf_.pages).size(), [this](int64_t page) {
      page_ = page;
      outline_.Show(pdf_, page_);
      at_ = {outline_.size().x / 2, outline_.size().y / 2};
      Place();
    }));
    placing_.append(outline_);
    auto* sizing = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    sizing->append(*MakeWords(T_("file_doc_sign_size", "Size")));
    auto* size = Gtk::make_managed<Gtk::Scale>(
        Gtk::Adjustment::create(share_, 0.1, 0.9, 0.05, 0.1), Gtk::Orientation::HORIZONTAL);
    size->set_hexpand(true);
    kit::SetAccessibleLabel(*size, T_("file_doc_sign_size", "Size"));
    size->signal_value_changed().connect([this, size] {
      share_ = size->get_value();
      Place();
    });
    sizing->append(*size);
    placing_.append(*sizing);
    placing_.set_visible(false);
    column().append(placing_);
    SetFoot({T_("continue_txt", "Continue"), [this] { Next(); }});
    DrawChoices();
    Fit();
  }

 private:
  std::string color() const {
    const auto& colors = ValuesOf(pdf_.colors);
    return color_ < colors.size() ? colors[color_] : std::string("#000000");
  }
  double width_() const {
    const auto& widths = ValuesOf(pdf_.widths);
    return thick_ < widths.size() ? static_cast<double>(widths[thick_]) : 1;
  }
  void Fit() {
    if (primary()) primary()->set_sensitive(!strokes_.empty());
    pad_.queue_draw();
  }
  void DrawChoices() {
    std::vector<Action> choices;
    for (size_t at = 0; at < ValuesOf(pdf_.colors).size(); ++at)
      choices.push_back({FileColorWords(at), [this, at] {
                           color_ = at;
                           DrawChoices();
                           pad_.queue_draw();
                         }, false, true, at == color_});
    colors_->Show(FileColorWords(color_), choices);
    choices.clear();
    for (size_t at = 0; at < ValuesOf(pdf_.widths).size(); ++at)
      choices.push_back({FileWidthWords(at), [this, at] {
                           thick_ = at;
                           DrawChoices();
                           pad_.queue_draw();
                         }, false, true, at == thick_});
    widths_->Show(FileWidthWords(thick_), choices);
  }
  void Next() {
    if (strokes_.empty()) return;
    if (!placing_.get_visible()) {
      drawing_.set_visible(false);
      placing_.set_visible(true);
      outline_.Show(pdf_, page_);
      at_ = {outline_.size().x / 2, outline_.size().y / 2};
      primary()->set_label(T_("file_doc_put", "Put it here"));
      Place();
      return;
    }
    std::string points;
    for (const auto& stroke : placed_) {
      if (!points.empty()) points += ";";
      bool first = true;
      for (const PagePoint& point : stroke) {
        std::array<char, 2 * G_ASCII_DTOSTR_BUF_SIZE> text{};
        std::array<char, G_ASCII_DTOSTR_BUF_SIZE> number{};
        g_ascii_formatd(number.data(), number.size(), "%.2f", point.x);
        g_strlcat(text.data(), number.data(), text.size());
        g_strlcat(text.data(), ",", text.size());
        g_ascii_formatd(number.data(), number.size(), "%.2f", point.y);
        g_strlcat(text.data(), number.data(), text.size());
        points += (std::exchange(first, false) ? "" : " ") + std::string(text.data());
      }
    }
    add_(page_, color(), width_(), points);
    close();
  }
  // The drawing around its place, so wide as a part of the page.
  void Place() {
    double left = 1e9;
    double top = 1e9;
    double right = -1e9;
    double bottom = -1e9;
    for (const auto& stroke : strokes_) {
      for (const PagePoint& point : stroke) {
        left = std::min(left, point.x);
        top = std::min(top, point.y);
        right = std::max(right, point.x);
        bottom = std::max(bottom, point.y);
      }
    }
    const double by = outline_.size().x * share_ / std::max(1.0, right - left);
    const double middleX = (left + right) / 2;
    const double middleY = (top + bottom) / 2;
    placed_ = strokes_;
    for (auto& stroke : placed_) {
      for (PagePoint& point : stroke)
        point = {std::clamp(at_.x + (point.x - middleX) * by, 0.0, outline_.size().x),
                 std::clamp(at_.y + (point.y - middleY) * by, 0.0, outline_.size().y)};
    }
    outline_.SetDrawing(placed_, color(), width_());
  }

  const urnet::FilePdf pdf_;
  const std::function<void(int64_t, const std::string&, double, const std::string&)> add_;
  int64_t page_ = 0;
  PagePoint at_;
  double share_ = 0.4;
  size_t color_ = 4;  // black
  size_t thick_ = 1;
  Strokes strokes_;
  Strokes placed_;
  Gtk::Box drawing_{Gtk::Orientation::VERTICAL, 8};
  Gtk::DrawingArea pad_;
  Gtk::Box placing_{Gtk::Orientation::VERTICAL, 8};
  PageOutline outline_;
  ChoiceButton* colors_ = nullptr;
  ChoiceButton* widths_ = nullptr;
};

}  // namespace

// ---- the part ----------------------------------------------------------------------------

PdfPart::PdfPart(DocumentDoor door)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), door_(std::move(door)) {
  EnsureDocumentCss();
  line_.set_vexpand(true);
  pages_ = MakePages();
  if (pages_) line_.append(*pages_);
  side_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  side_.set_child(sideBox_);
  side_.set_size_request(pages_ ? kFormWidth : -1, -1);
  side_.set_hexpand(!pages_);
  sideBox_.append(form_);
  addedTitle_ = MakeSectionTitle(T_("file_doc_added", "Added, not saved"));
  sideBox_.append(*addedTitle_);
  sideBox_.append(added_);
  line_.append(side_);
  append(line_);

  toolLine_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
  toolLine_.set_hexpand(true);
  toolLine_.set_child(toolBox_);
  toolBox_.add_css_class("ur-doc-tools");
  fill_ = Gtk::make_managed<Gtk::ToggleButton>();
  fill_->add_css_class("flat");
  fill_->signal_toggled().connect([this] {
    if (setting_) return;
    folded_ = !fill_->get_active();
    DrawForm();
  });
  toolBox_.append(*fill_);
  note_ = MakeButton(ButtonKind::Text, {T_("file_doc_note", "Note"), [this] { AskNote(); }});
  toolBox_.append(*note_);
  sign_ = MakeButton(ButtonKind::Text, {T_("file_doc_sign", "Sign"), [this] { AskSign(); }});
  toolBox_.append(*sign_);
  found_ = MakeWords({}, "ur-sc-detail", false);
  found_->set_valign(Gtk::Align::CENTER);
  toolBox_.append(*found_);
}

PdfPart::~PdfPart() = default;

void PdfPart::Act(std::function<void(const DocumentDoor::Controller&)> act) {
  door_.act(std::move(act));
}

void PdfPart::Clear() {
  pdf_ = {};
  fileRevision_ = -1;
  painted_.clear();
  shape_.clear();
  folded_ = false;
  fields_.clear();
  while (auto* child = form_.get_first_child()) form_.remove(*child);
#ifdef UR_HAVE_WEBKIT
  if (pages_) webkit_web_view_load_plain_text(WEBKIT_WEB_VIEW(pages_->gobj()), "");
#endif
}

void PdfPart::SetName(const std::string& name) {
  if (pages_) kit::SetAccessibleLabel(*pages_, name);
}

void PdfPart::Show(const urnet::FileEditorView& view) {
  if (!view.document || !view.document->pdf) return;
  pdf_ = *view.document->pdf;
  editable_ = view.editable;
  if (pdf_.file_revision != fileRevision_) {
    fileRevision_ = pdf_.file_revision;
    ReadFile();
  }
  PaintWords();
  DrawForm();
  DrawAdded();
  const auto& found = view.document->found;
  found_->set_visible(found && found->page >= 0);
  if (found && found->page >= 0)
    SetWords(*found_, T_("file_doc_page", "Page") + std::string(" ") + CountText(found->page + 1));
  note_->set_sensitive(editable_);
  sign_->set_sensitive(editable_);
}

void PdfPart::ReadFile() {
#ifdef UR_HAVE_WEBKIT
  if (!pages_) return;
  door_.file([this, revision = fileRevision_,
              alive = std::weak_ptr<bool>(alive_)](const FileBytes& content) {
    if (alive.expired() || revision != fileRevision_ || content.empty()) return;
    GBytes* bytes = g_bytes_new(content.data(), content.size());
    webkit_web_view_load_bytes(WEBKIT_WEB_VIEW(pages_->gobj()), bytes, kPdf, nullptr, nullptr);
    g_bytes_unref(bytes);
  });
#endif
}

// What the form's own letters can't write is painted here, once for each text.
void PdfPart::PaintWords() {
  if (!pdf_.words) {
    painted_.clear();
    return;
  }
  const auto& words = *pdf_.words;
  const std::string now = words.text + "\n" + std::to_string(words.width) + " " +
                          std::to_string(words.height) + " " + std::to_string(words.size);
  if (now == painted_) return;
  painted_ = now;
  Act([content = PaintedWords(*this, words)](const DocumentDoor::Controller& c) {
    c.putWords(content.data(), static_cast<int32_t>(content.size()));
  });
}

void PdfPart::Fill(const std::string& name, const std::string& text) {
  Act([name, text](const DocumentDoor::Controller& c) { c.fillField(name, text); });
}

void PdfPart::DrawForm() {
  const auto& fields = ValuesOf(pdf_.fields);
  setting_ = true;
  fill_->set_label(Format(T_("file_doc_fill",
                             "Fill in ({})"), CountText(static_cast<int64_t>(fields.size()))));
  fill_->set_visible(!fields.empty());
  fill_->set_active(!folded_);
  setting_ = false;
  form_.set_visible(!fields.empty() && !folded_);
  side_.set_visible((!fields.empty() && !folded_) || !ValuesOf(pdf_.added).empty() || !pages_);

  std::string shape;
  for (const auto& field : fields)
    shape += field.name + "\n" + field.kind_id + field.on_value + (field.is_long ? "l" : "") + "\n";
  const bool makes = shape != shape_;
  if (makes) {
    shape_ = shape;
    fields_.clear();
    while (auto* child = form_.get_first_child()) form_.remove(*child);
  }
  std::map<std::string, Gtk::CheckButton*> groups;
  setting_ = true;
  for (size_t at = 0; at < fields.size(); ++at) {
    const auto& field = fields[at];
    const std::string name = Shown(field.label.empty() ? field.name : field.label);
    if (makes) {
      Field made{field.name};
      const bool ticks = field.kind_id == urnet::FilePdfFieldCheck ||
                         field.kind_id == urnet::FilePdfFieldRadio;
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
      if (!ticks) box->append(*MakeWords(name, "ur-sc-detail"));
      if (ticks) {
        const bool radio = field.kind_id == urnet::FilePdfFieldRadio;
        made.check = Gtk::make_managed<Gtk::CheckButton>(
            radio && !field.on_value.empty() ? JoinFacts({name, Shown(field.on_value)}) : name);
        if (radio) {
          // one of more: a row with a check, not the platform's ring
          const Glib::ustring words = made.check->get_label();
          auto* label = Gtk::make_managed<Gtk::Label>(words);
          label->set_xalign(0);
          label->set_wrap(true);
          urnw::kit::MakeChoice(*made.check, *label);
          urnw::kit::SetAccessibleLabel(*made.check, words);
          auto*& first = groups[field.name];
          if (first) {
            made.check->set_group(*first);
          } else {
            first = made.check;
          }
        }
        made.check->signal_toggled().connect(
            [this, check = made.check, radio, id = field.name, on = field.on_value] {
              // the one of a group that goes off says nothing: the other says what is on
              if (setting_ || (radio && !check->get_active())) return;
              Fill(id, check->get_active() ? on : std::string());
            });
        box->append(*made.check);
      } else if (field.kind_id == urnet::FilePdfFieldChoice && !field.can_type_any) {
        made.choice = Gtk::make_managed<ChoiceButton>(name);
        made.choice->set_halign(Gtk::Align::START);
        box->append(*made.choice);
      } else if (field.is_long) {
        made.lines = Gtk::make_managed<Gtk::TextView>();
        made.lines->set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
        made.lines->set_accepts_tab(false);
        made.lines->set_size_request(-1, 72);
        made.lines->add_css_class("ur-sc-field");
        kit::SetAccessibleLabel(*made.lines, name);
        made.lines->get_buffer()->signal_changed().connect(
            [this, lines = made.lines, id = field.name] {
              if (!setting_) Fill(id, lines->get_buffer()->get_text(true).raw());
            });
        box->append(*made.lines);
      } else {
        made.line = Gtk::make_managed<Gtk::Entry>();
        made.line->add_css_class("ur-sc-field");
        made.line->set_visibility(!field.is_secret);
        made.line->set_max_length(static_cast<int>(std::clamp<int64_t>(field.max_length, 0, 65535)));
        kit::SetAccessibleLabel(*made.line, name);
        made.line->signal_changed().connect([this, line = made.line, id = field.name] {
          if (!setting_) Fill(id, line->get_text().raw());
        });
        box->append(*made.line);
        if (field.kind_id == urnet::FilePdfFieldChoice) {
          // one of the form's own, or what the person types
          auto* own = Gtk::make_managed<ChoiceButton>(name);
          std::vector<Action> actions;
          for (const std::string& option : ValuesOf(field.options))
            actions.push_back({Shown(option), [line = made.line, option] { line->set_text(option); }});
          own->Show(T_("none", "None"), actions);
          own->set_halign(Gtk::Align::START);
          box->append(*own);
        }
      }
      form_.append(*box);
      fields_.push_back(made);
    }
    const Field& drawn = fields_[at];
    const bool can = editable_ && field.can_edit;
    // what the person writes in it now stays theirs
    if (drawn.line) {
      drawn.line->set_editable(can);
      if (!drawn.line->has_focus() && drawn.line->get_text().raw() != field.value)
        drawn.line->set_text(field.value);
    }
    if (drawn.lines) {
      drawn.lines->set_editable(can);
      auto buffer = drawn.lines->get_buffer();
      if (!drawn.lines->has_focus() && buffer->get_text(true).raw() != field.value)
        buffer->set_text(field.value);
    }
    if (drawn.check) {
      drawn.check->set_sensitive(can);
      drawn.check->set_active(!field.value.empty() && field.value == field.on_value);
    }
    if (drawn.choice) {
      std::vector<Action> actions;
      for (const std::string& option : ValuesOf(field.options))
        actions.push_back({Shown(option), [this, id = field.name, option] { Fill(id, option); }, false,
                           can, option == field.value});
      drawn.choice->Show(field.value.empty() ? T_("none", "None") : Shown(field.value), actions);
    }
  }
  setting_ = false;
}

void PdfPart::DrawAdded() {
  const auto& added = ValuesOf(pdf_.added);
  addedTitle_->set_visible(!added.empty());
  std::vector<std::string> keys;
  for (const auto& each : added) keys.push_back(std::to_string(each.id));
  added_.Show(keys, [&](Row& row, size_t at) {
    const auto& each = added[at];
    row.SetTitle(each.is_note ? T_("file_doc_note", "Note") : T_("file_doc_sign", "Sign"));
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetNote(JoinFacts({T_("file_doc_page", "Page") + std::string(" ") + CountText(each.page + 1),
                           Shown(each.text)}));
    row.SetAction({T_("remove", "Remove"), [this, id = each.id] {
                     Act([id](const DocumentDoor::Controller& c) { c.removeAdded(id); });
                   }});
  });
}

void PdfPart::AskNote() {
  static auto* const open = new burner::SheetSlot<NoteSheet>;
  open->Open({}, *this, pdf_,
             [this, alive = std::weak_ptr<bool>(alive_)](int64_t page, PagePoint at,
                                                         const std::string& text) {
               if (alive.expired()) return;
               Act([=](const DocumentDoor::Controller& c) { c.addNote(page, at.x, at.y, text); });
             });
}

void PdfPart::AskSign() {
  static auto* const open = new burner::SheetSlot<SignSheet>;
  open->Open({}, *this, pdf_,
             [this, alive = std::weak_ptr<bool>(alive_)](int64_t page, const std::string& color,
                                                         double width, const std::string& points) {
               if (alive.expired()) return;
               Act([=](const DocumentDoor::Controller& c) {
                 c.addDrawing(page, color, width, points);
               });
             });
}

bool PdfPart::StepBack() { return false; }

}  // namespace urnw::sidecar::bot
