// SPDX-License-Identifier: MPL-2.0
#include "sidecar/KitControls.hpp"

#include <algorithm>
#include <clocale>
#include <utility>

#include <adwaita.h>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemePalette.hpp"
#include "Ui.hpp"
#include "sidecar/Measure.hpp"
#include "sidecar/MoreBelow.hpp"

namespace urnw::sidecar {
namespace {

namespace shipped = urnw::kit;

constexpr int kTrack = 6;
constexpr int kSegmentGap = 2;
// DESIGNSTYLE "Dialogs": 440 wide, or 560 with a form or a list
constexpr int kSheetWidth = 440;
constexpr int kFormSheetWidth = 560;
constexpr int kSheetMaxHeight = 640;
constexpr int kSheetEnd = 24;  // under its last line
// the foot's own 16 and this make the 24 of what stands over it
constexpr int kFootInset = 8;

bool HasFormOrList(const Gtk::Widget& widget) {
  GtkWidget* at = const_cast<GtkWidget*>(widget.gobj());
  if (GTK_IS_LIST_BOX(at) || GTK_IS_EDITABLE(at) || GTK_IS_TEXT_VIEW(at)) return true;
  for (const Gtk::Widget* child = widget.get_first_child(); child; child = child->get_next_sibling()) {
    if (HasFormOrList(*child)) return true;
  }
  return false;
}

void SetSource(const Cairo::RefPtr<Cairo::Context>& cr, const Rgba& color) {
  cr->set_source_rgba(color.r, color.g, color.b, color.a);
}

// A bar with round ends, `width` long from `x`.
void RoundBar(const Cairo::RefPtr<Cairo::Context>& cr, double x, double width, double height) {
  const double r = std::min(width, height) / 2;
  if (r <= 0) return;
  cr->begin_new_path();
  cr->arc(x + r, height / 2, r, G_PI / 2, 3 * G_PI / 2);
  cr->arc(x + width - r, height / 2, r, -G_PI / 2, G_PI / 2);
  cr->close_path();
}

Rgba ToneColor(Tone tone) {
  switch (tone) {
    case Tone::Neutral:
      return kUrTextFaint;
    case Tone::Info:
      return kUrElectricBlue;
    case Tone::Good:
      return kUrGreen;
    case Tone::Caution:
      return kUrAmber;
    case Tone::Danger:
      break;
  }
  return kUrCoral;
}

}  // namespace

Gtk::SearchEntry* MakeSearch(const Glib::ustring& name,
                             std::function<void(const std::string& query)> onQuery) {
  auto* entry = Gtk::make_managed<Gtk::SearchEntry>();
  entry->add_css_class("ur-sc-search");
  entry->set_placeholder_text(name);
  shipped::SetAccessibleLabel(*entry, name);
  // every edit at once: the wait before a search is the controller's
  entry->signal_changed().connect(
      [entry, onQuery = std::move(onQuery)] { onQuery(entry->get_text().raw()); });
  return entry;
}

// ---- a choice of a few -----------------------------------------------------------

Choice::Choice(const Glib::ustring& name, std::vector<Option> options,
               std::function<void(const std::string&)> onChosen)
    : options_(std::move(options)), onChosen_(std::move(onChosen)) {
  set_hexpand(true);
  ReleaseChildrenWith(*this);
  segments_.add_css_class("linked");
  segments_.add_css_class("ur-sc-segments");
  segments_.set_homogeneous(true);
  for (Gtk::Widget* form : {static_cast<Gtk::Widget*>(&segments_), static_cast<Gtk::Widget*>(&rows_)}) {
    g_object_set(form->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_RADIO_GROUP, nullptr);
    shipped::SetAccessibleLabel(*form, name);
  }
  for (size_t i = 0; i < options_.size(); ++i) {
    auto* toggle = Gtk::make_managed<Gtk::ToggleButton>(options_[i].label);
    g_object_set(toggle->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_RADIO, nullptr);
    if (i > 0) toggle->set_group(*toggles_.front());
    toggle->signal_toggled().connect([this, toggle, i] {
      if (!setting_ && toggle->get_active()) Chosen(i);
    });
    toggles_.push_back(toggle);
    segments_.append(*toggle);
    auto* row = Gtk::make_managed<Row>(options_[i].label);
    row->SetChoice(false);
    row->OnPress([this, i] { Chosen(i); });
    choices_.push_back(row);
    rows_.Add(*row);
  }
  segments_.insert_at_end(*this);
  rows_.insert_at_end(*this);
}

Choice::~Choice() { ReleaseChildren(*this); }

void Choice::Set(const std::string& id) {
  setting_ = true;
  for (size_t i = 0; i < options_.size(); ++i) {
    const bool chosen = options_[i].id == id;
    toggles_[i]->set_active(chosen);
    gtk_accessible_update_state(GTK_ACCESSIBLE(toggles_[i]->gobj()), GTK_ACCESSIBLE_STATE_CHECKED,
                                chosen ? GTK_ACCESSIBLE_TRISTATE_TRUE : GTK_ACCESSIBLE_TRISTATE_FALSE,
                                -1);
    choices_[i]->SetChoice(chosen);
  }
  setting_ = false;
}

void Choice::Chosen(size_t index) {
  const std::string id = options_[index].id;
  Set(id);
  if (onChosen_) onChosen_(id);
}

bool Choice::SegmentsFit(int width) const {
  std::vector<double> widths;
  for (const Gtk::ToggleButton* toggle : toggles_) {
    widths.push_back(MeasureOf(*toggle, Gtk::Orientation::HORIZONTAL, -1, true));
  }
  return ChoiceFits(widths, width);
}

Gtk::SizeRequestMode Choice::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void Choice::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                           int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  if (orientation == Gtk::Orientation::HORIZONTAL) {
    // as narrow as the rows go, where the segments have given way
    minimum = MeasureOf(rows_, orientation, -1, false);
    natural = std::max(minimum, MeasureOf(segments_, orientation, -1, true));
    return;
  }
  const Gtk::Widget& form =
      forSize < 0 || SegmentsFit(forSize) ? static_cast<const Gtk::Widget&>(segments_) : rows_;
  minimum = natural = MeasureOf(form, orientation, forSize, true);
}

void Choice::size_allocate_vfunc(int width, int height, int) {
  const bool fit = SegmentsFit(width);
  // the other form is not drawn, and takes neither the pointer nor the focus
  segments_.set_child_visible(fit);
  rows_.set_child_visible(!fit);
  Gtk::Widget& form = fit ? static_cast<Gtk::Widget&>(segments_) : rows_;
  form.size_allocate(Gtk::Allocation(0, 0, width, height), -1);
}

// ---- a line that wraps --------------------------------------------------------------

WrapBox::WrapBox() { ReleaseChildrenWith(*this); }

WrapBox::~WrapBox() { ReleaseChildren(*this); }

void WrapBox::Append(Gtk::Widget& child) { child.insert_at_end(*this); }

void WrapBox::Clear() {
  while (Gtk::Widget* child = get_first_child()) child->unparent();
}

int WrapBox::Wrap(int width, bool place) const {
  const bool rtl = get_direction() == Gtk::TextDirection::RTL;
  int x = 0, y = 0, line = 0;
  for (Gtk::Widget* child = const_cast<WrapBox*>(this)->get_first_child(); child;
       child = child->get_next_sibling()) {
    if (!child->get_visible()) continue;
    const int wide =
        std::max(MeasureOf(*child, Gtk::Orientation::HORIZONTAL, -1, false),
                 std::min(MeasureOf(*child, Gtk::Orientation::HORIZONTAL, -1, true), width));
    const int high = MeasureOf(*child, Gtk::Orientation::VERTICAL, wide, true);
    if (x > 0 && x + wide > width) {
      x = 0;
      y += line + kGapTight;
      line = 0;
    }
    if (place) {
      child->size_allocate(Gtk::Allocation(rtl ? width - x - wide : x, y, wide, high), -1);
    }
    x += wide + kGapTight;
    line = std::max(line, high);
  }
  return y + line;
}

Gtk::SizeRequestMode WrapBox::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void WrapBox::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                            int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  minimum = natural = 0;
  if (orientation == Gtk::Orientation::VERTICAL) {
    minimum = natural = Wrap(forSize < 0 ? G_MAXINT / 2 : forSize, false);
    return;
  }
  for (const Gtk::Widget* child = get_first_child(); child; child = child->get_next_sibling()) {
    if (!child->get_visible()) continue;
    minimum = std::max(minimum, MeasureOf(*child, orientation, -1, false));
    natural += MeasureOf(*child, orientation, -1, true) + kGapTight;
  }
  natural = std::max(minimum, natural - kGapTight);
}

void WrapBox::size_allocate_vfunc(int width, int, int) { Wrap(width, true); }

// ---- filters -----------------------------------------------------------------------

Filters::Filters(const Glib::ustring& name, std::function<void(const std::string&)> onToggle)
    : onToggle_(std::move(onToggle)) {
  set_hexpand(true);
  ReleaseChildrenWith(*this);
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_GROUP, nullptr);
  shipped::SetAccessibleLabel(*this, name);
}

void Filters::Show(const std::vector<Option>& options, const std::set<std::string>& on) {
  setting_ = true;
  // the chips stay while their ids do, so a count that changes keeps the focus
  const bool same = std::equal(options.begin(), options.end(), options_.begin(), options_.end(),
                               [](const Option& a, const Option& b) { return a.id == b.id; });
  options_ = options;
  if (!same) {
    Clear();
    chips_.clear();
    for (const Option& option : options_) {
      auto* chip = Gtk::make_managed<Gtk::ToggleButton>(option.label);
      chip->add_css_class("ur-sc-filter");
      chip->signal_toggled().connect([this, id = option.id] {
        if (!setting_) onToggle_(id);
      });
      Append(*chip);
      chips_.push_back(chip);
    }
  }
  for (size_t i = 0; i < chips_.size(); ++i) {
    if (chips_[i]->get_label() != options_[i].label) chips_[i]->set_label(options_[i].label);
    chips_[i]->set_active(on.count(options_[i].id) > 0);
  }
  setting_ = false;
}

// ---- a field that grows -----------------------------------------------------------

GrowingField::GrowingField(int most) : most_(most) {
  set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  set_propagate_natural_height(true);
  set_max_content_height(most);
  get_vadjustment()->signal_changed().connect(sigc::mem_fun(*this, &GrowingField::Laid));
}

void GrowingField::GiveWay() {
  gives_ = true;
  queue_resize();
}

// A page or a sheet that scrolls gives each thing its least. A scrolled window's is the
// height of its bar, which cuts even the first line.
void GrowingField::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum,
                                 int& natural, int& minimumBaseline, int& naturalBaseline) const {
  Gtk::ScrolledWindow::measure_vfunc(orientation, forSize, minimum, natural, minimumBaseline,
                                     naturalBaseline);
  const auto* text = dynamic_cast<const Gtk::TextView*>(get_child());
  if (orientation != Gtk::Orientation::VERTICAL || !text) return;
  // a text that wasn't laid out yet doesn't know that it has a line
  PangoLayout* first =
      gtk_widget_create_pango_layout(const_cast<GtkWidget*>(text->Gtk::Widget::gobj()), "X");
  int line = 0;
  pango_layout_get_pixel_size(first, nullptr, &line);
  g_object_unref(first);
  // the text is laid out on the body's line of 20 (Kit.cpp), which this layout knows nothing of
  line = std::max(line, static_cast<int>(std::lround(20 * TextScale())));
  line = std::min(line + text->get_top_margin() + text->get_bottom_margin(), most_);
  natural = std::max(natural, line);
  minimum = std::max(minimum, gives_ ? line : natural);
  natural = std::max(natural, minimum);
}

// A text knows its height once it is laid out at its width, which is after the field
// got its own. So the field asks again, once for each height.
void GrowingField::Laid() {
  const auto place = get_vadjustment();
  const double height = place->get_upper();
  const double cut = place->get_page_size() < height ? height : 0;
  if (cut == std::exchange(asked_, cut) || cut == 0) return;
  Glib::signal_idle().connect_once(sigc::mem_fun(*this, &GrowingField::AskRoom));
}

// ---- progress ----------------------------------------------------------------------

Progress::Progress() : Gtk::Box(Gtk::Orientation::VERTICAL, 8) {
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_PROGRESS_BAR, nullptr);
  bar_.set_content_height(kTrack);
  bar_.set_hexpand(true);
  bar_.set_draw_func(sigc::mem_fun(*this, &Progress::Draw));
  shipped::MarkDecorative(bar_);
  append(bar_);
  words_.add_css_class("ur-sc-detail");
  words_.set_xalign(0);
  words_.set_wrap(true);
  append(words_);
  append(doing_);
}

void Progress::Show(const ProgressBar& bar, const Glib::ustring& words, const Glib::ustring& doing) {
  shown_ = bar;
  bar_.queue_draw();
  shipped::SetTextOrCollapse(words_, words);
  // the dot keeps its pulse while only the words change
  auto* status = dynamic_cast<Gtk::Box*>(doing_.get_first_child());
  auto* said = status ? dynamic_cast<Gtk::Label*>(status->get_last_child()) : nullptr;
  if (!said && !doing.empty()) {
    doing_.append(*MakeStatus(Dot::Working, doing));
  } else if (said) {
    said->set_text(doing);
  }
  doing_.set_visible(!doing.empty());

  GtkAccessible* accessible = GTK_ACCESSIBLE(gobj());
  if (bar.form == ProgressBar::Form::Indefinite) {
    gtk_accessible_reset_property(accessible, GTK_ACCESSIBLE_PROPERTY_VALUE_NOW);
  } else {
    gtk_accessible_update_property(accessible, GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, 0.0,
                                   GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, 1.0,
                                   GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, bar.Share().filled, -1);
  }
  gtk_accessible_update_property(accessible, GTK_ACCESSIBLE_PROPERTY_VALUE_TEXT,
                                 JoinFacts({words.raw(), doing.raw()}).c_str(), -1);
}

void Progress::Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) const {
  if (get_direction() == Gtk::TextDirection::RTL) {
    cr->translate(width, 0);
    cr->scale(-1, 1);
  }
  const Rgba track = Rgba(kUrTextFaint).WithAlpha(0.3);
  if (shown_.form == ProgressBar::Form::Indefinite) {
    // work with no end: stripes that never move
    RoundBar(cr, 0, width, height);
    cr->clip();
    SetSource(cr, track);
    cr->paint();
    SetSource(cr, kUrElectricBlue);
    cr->set_line_width(3);
    for (int x = -height; x < width + height; x += 10) {
      cr->move_to(x, height);
      cr->line_to(x + height, 0);
    }
    cr->stroke();
    return;
  }
  const double count = static_cast<double>(shown_.parts.size());
  const double each = (width - kSegmentGap * (count - 1)) / count;
  for (size_t i = 0; i < shown_.parts.size(); ++i) {
    const ProgressPart& part = shown_.parts[i];
    const double x = static_cast<double>(i) * (each + kSegmentGap);
    cr->save();
    RoundBar(cr, x, each, height);
    cr->clip();
    SetSource(cr, track);
    cr->paint();
    SetSource(cr, kUrElectricBlue);
    cr->rectangle(x, 0, each * part.filled, height);
    cr->fill();
    // what failed is the last of what is filled
    SetSource(cr, kUrCoral);
    cr->rectangle(x + each * (part.filled - part.failed), 0, each * part.failed, height);
    cr->fill();
    cr->restore();
  }
}

Gtk::Widget* MakeCountStrip(const std::vector<std::pair<int64_t, Tone>>& counts) {
  std::vector<int64_t> values;
  for (const auto& [count, tone] : counts) values.push_back(count);
  auto* strip = Gtk::make_managed<Gtk::DrawingArea>();
  strip->set_content_height(kTrack);
  strip->set_hexpand(true);
  strip->set_valign(Gtk::Align::CENTER);
  shipped::MarkDecorative(*strip);
  strip->set_draw_func([strip, counts, shares = StripShares(values)](
                           const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    if (strip->get_direction() == Gtk::TextDirection::RTL) {
      cr->translate(width, 0);
      cr->scale(-1, 1);
    }
    RoundBar(cr, 0, width, height);
    cr->clip();
    double x = 0;
    for (size_t i = 0; i < shares.size(); ++i) {
      SetSource(cr, ToneColor(counts[i].second));
      cr->rectangle(x, 0, width * shares[i], height);
      cr->fill();
      x += width * shares[i];
    }
  });
  return strip;
}

// ---- a group that folds ---------------------------------------------------------------

FoldSection::FoldSection(const Glib::ustring& title, Gtk::Widget& rows)
    : Gtk::Box(Gtk::Orientation::VERTICAL, kGapTight), title_(title), name_(title) {
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  title_.add_css_class("ur-sc-detail");
  title_.set_xalign(0);
  title_.set_wrap(true);
  // on one line where there is room: a label that may wrap asks for less than that
  title_.set_natural_wrap_mode(Gtk::NaturalWrapMode::NONE);
  count_.add_css_class("ur-sc-detail");
  chevron_.set_from_icon_name("pan-end-symbolic");
  chevron_.add_css_class("ur-sc-chevron");
  shipped::MarkDecorative(chevron_);
  line->append(title_);
  line->append(count_);
  line->append(chevron_);
  header_.set_child(*line);
  header_.add_css_class("ur-sc-button");
  header_.add_css_class("text");
  header_.set_margin_start(8);
  header_.set_halign(Gtk::Align::START);
  header_.signal_clicked().connect([this] {
    SetOpen(!open_, true);
    if (onChosen) onChosen(open_);
  });
  append(header_);
  revealer_.set_transition_type(Gtk::RevealerTransitionType::SLIDE_DOWN);
  revealer_.set_transition_duration(200);
  revealer_.set_child(rows);
  append(revealer_);
  SetOpen(true, false);
}

void FoldSection::SetTitle(const Glib::ustring& title) {
  name_ = title;
  title_.set_text(title);
  count_.set_text({});
  shipped::SetAccessibleLabel(header_, name_);
}

void FoldSection::SetCount(int64_t count) {
  count_.set_text(CountText(count));
  shipped::SetAccessibleLabel(header_, name_ + ", " + count_.get_text());
}

void FoldSection::SetOpen(bool open, bool folds) {
  open_ = open;
  chevron_.set_visible(folds);
  chevron_.set_from_icon_name(open ? "pan-down-symbolic" : "pan-end-symbolic");
  // a name that folds nothing is a heading, and takes no press
  header_.set_can_target(folds);
  header_.set_focusable(folds);
  if (folds) {
    gtk_accessible_update_state(GTK_ACCESSIBLE(header_.gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                                open ? TRUE : FALSE, -1);
  } else {
    gtk_accessible_reset_state(GTK_ACCESSIBLE(header_.gobj()), GTK_ACCESSIBLE_STATE_EXPANDED);
  }
  revealer_.set_reveal_child(open);
}

// ---- the buttons at a sheet's end ---------------------------------------------------

namespace {
// Side by side, each as wide as the others, while every label stands on one line. Where one
// doesn't, one over the other with the primary on top (DESIGNSTYLE, "Buttons").
constexpr int kFootGap = 8;

std::vector<GtkWidget*> ShownChildren(GtkWidget* line) {
  std::vector<GtkWidget*> shown;
  for (GtkWidget* at = gtk_widget_get_first_child(line); at; at = gtk_widget_get_next_sibling(at)) {
    if (gtk_widget_should_layout(at)) shown.push_back(at);
  }
  return shown;
}

// The widest of them with its words on one line.
int Widest(const std::vector<GtkWidget*>& shown, int* least) {
  int widest = 0;
  for (GtkWidget* child : shown) {
    int minimum = 0;
    int natural = 0;
    gtk_widget_measure(child, GTK_ORIENTATION_HORIZONTAL, -1, &minimum, &natural, nullptr, nullptr);
    widest = std::max(widest, natural);
    if (least) *least = std::max(*least, minimum);
  }
  return widest;
}

int Beside(int widest, size_t count) {
  return count == 0 ? 0 : static_cast<int>(count) * widest + static_cast<int>(count - 1) * kFootGap;
}

int HeightAt(GtkWidget* child, int width) {
  int natural = 0;
  gtk_widget_measure(child, GTK_ORIENTATION_VERTICAL, width, nullptr, &natural, nullptr, nullptr);
  return natural;
}

void MeasureFoot(GtkWidget* line, GtkOrientation orientation, int forSize, int* minimum,
                 int* natural, int* minimumBaseline, int* naturalBaseline) {
  const std::vector<GtkWidget*> shown = ShownChildren(line);
  *minimumBaseline = *naturalBaseline = -1;
  if (orientation == GTK_ORIENTATION_HORIZONTAL) {
    int least = 0;
    const int widest = Widest(shown, &least);
    *minimum = least;
    *natural = Beside(widest, shown.size());
    return;
  }
  const bool beside = forSize < 0 || Beside(Widest(shown, nullptr), shown.size()) <= forSize;
  int high = 0;
  for (GtkWidget* child : shown) {
    if (beside) {
      const int count = static_cast<int>(shown.size());
      const int each = forSize < 0 ? -1 : (forSize - (count - 1) * kFootGap) / count;
      high = std::max(high, HeightAt(child, each));
    } else {
      high += HeightAt(child, forSize) + (high ? kFootGap : 0);
    }
  }
  *minimum = *natural = high;
}

void AllocateFoot(GtkWidget* line, int width, int height, int) {
  std::vector<GtkWidget*> shown = ShownChildren(line);
  if (shown.empty()) return;
  const int count = static_cast<int>(shown.size());
  if (Beside(Widest(shown, nullptr), shown.size()) <= width) {
    const int each = (width - (count - 1) * kFootGap) / count;
    const bool rtl = gtk_widget_get_direction(line) == GTK_TEXT_DIR_RTL;
    for (int i = 0; i < count; ++i) {
      const int x = i * (each + kFootGap);
      const GtkAllocation at = {rtl ? width - x - each : x, 0, each, height};
      gtk_widget_size_allocate(shown[static_cast<size_t>(i)], &at, -1);
    }
    return;
  }
  std::stable_partition(shown.begin(), shown.end(), [](GtkWidget* child) {
    return gtk_widget_has_css_class(child, "primary");
  });
  int y = 0;
  for (GtkWidget* child : shown) {
    const int high = HeightAt(child, width);
    const GtkAllocation at = {0, y, width, high};
    gtk_widget_size_allocate(child, &at, -1);
    y += high + kFootGap;
  }
}

GtkSizeRequestMode FootRequestMode(GtkWidget*) { return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH; }

// Each line of buttons in `foot`, itself included, is laid out as above.
void StackWhenTight(Gtk::Widget& foot) {
  auto* box = dynamic_cast<Gtk::Box*>(&foot);
  if (!box) return;
  size_t buttons = 0;
  size_t others = 0;
  for (Gtk::Widget* child = box->get_first_child(); child; child = child->get_next_sibling()) {
    if (dynamic_cast<Gtk::Button*>(child)) {
      ++buttons;
    } else {
      ++others;
      StackWhenTight(*child);
    }
  }
  if (buttons > 1 && others == 0 && box->get_orientation() == Gtk::Orientation::HORIZONTAL) {
    gtk_widget_set_layout_manager(
        GTK_WIDGET(box->gobj()),
        gtk_custom_layout_new(FootRequestMode, MeasureFoot, AllocateFoot));
  }
}
}  // namespace

// ---- sheets and questions ----------------------------------------------------------------

Sheet::Sheet(Gtk::Widget& over, const Glib::ustring& title) {
  add_css_class("ur-sc-sheet");
  set_title(title);
  if (auto* window = dynamic_cast<Gtk::Window*>(over.get_root())) set_transient_for(*window);
  set_modal(true);
  set_default_size(kSheetWidth, -1);
  // by what it holds as it opens; a width the person has since given it stays
  signal_show().connect([this] {
    if (get_width() == 0) {
      set_default_size(HasFormOrList(column_) ? kFormSheetWidth : kSheetWidth, -1);
    }
  });
  // Escape and a click outside do what the close button does, so a sheet that is held or
  // whose act is on its way stays. One that gives something once waits for its copy.
  CloseOnDismiss(*this, {[this] { close(); }, [this] { return once_.mayDismiss(); }});
  // the heading says the title; the bar over it has the button that closes
  auto* bar = Gtk::make_managed<Gtk::HeaderBar>();
  bar->set_title_widget(*Gtk::make_managed<Gtk::Box>());
  set_titlebar(*bar);

  auto* root = root_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  auto* heading = heading_ = Gtk::make_managed<Gtk::Label>(title);
  g_object_set(heading->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  heading->add_css_class("ur-sc-heading");
  heading->set_xalign(0);
  heading->set_wrap(true);
  heading->set_margin_start(24);
  heading->set_margin_end(24);
  heading->set_margin_top(24);  // a dialog's edge to its content, under the bar too
  heading->set_margin_bottom(16);
  root->append(*heading);
  auto* scroller = scroller_ = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_propagate_natural_height(true);
  scroller->set_max_content_height(kSheetMaxHeight);
  scroller->set_vexpand(true);
  column_.add_css_class("ur-sc-sheetwords");
  column_.set_margin_start(24);
  column_.set_margin_end(24);
  column_.set_margin_bottom(kSheetEnd);
  scroller->set_child(column_);
  auto* cover = Gtk::make_managed<Gtk::Overlay>();
  cover->set_child(*scroller);
  more_ = MakeMoreBelow([this] {
    const auto place = scroller_->get_vadjustment();
    place->set_value(place->get_upper());
  });
  more_->set_visible(false);
  cover->add_overlay(*more_);
  // over the last lines in view, and none of them in part
  placed_.push_back(cover->signal_get_child_position().connect(
      [this, cover](Gtk::Widget* child, Gdk::Rectangle& at) {
        if (child != more_) return false;
        const int width = cover->get_width();
        const int high = MeasureOf(*more_, Gtk::Orientation::VERTICAL, width, true);
        const int y = std::max(cover->get_height() - high, 0);
        const int from = std::max(static_cast<int>(WholeLinesTo(column_, *cover, y)), 0);
        at = Gdk::Rectangle(0, from, width, cover->get_height() - from);
        return true;
      },
      false));
  root->append(*cover);
  const auto place = scroller->get_vadjustment();
  placed_.push_back(place->signal_changed().connect([this] { MeasureLater(); }));
  placed_.push_back(place->signal_value_changed().connect([this, cover] {
    if (more_->get_visible()) cover->queue_allocate();
    MeasureLater();
  }));
  placed_.push_back(scroller->signal_map().connect([this] { MeasureLater(); }));
  foot_.add_css_class("ur-sc-foot");
  foot_.set_homogeneous(true);
  foot_.set_visible(false);
  root->append(foot_);
  set_child(*root);
}

Sheet::~Sheet() {
  // its parts change once more as they go, when nothing of this is left to be told
  for (sigc::connection& connection : placed_) connection.disconnect();
  accepting_.disconnect();
}

// The button is the caller's own, and may go before the sheet does.
void Sheet::Accepts(Gtk::Button* accept) {
  if (accept == accept_) return;
  accepting_.disconnect();
  accept_ = accept;
  if (accept) {
    accepting_ = accept->signal_destroy().connect([this] { accept_ = nullptr; });
  }
}

void Sheet::SetAccept(Gtk::Button& accept, const std::string& text, bool can) {
  Accepts(&accept);
  can_ = can;
  if (text != text_) {
    text_ = text;
    read_.Show(text);
    more_->set_visible(false);
    HeadWords(!text.empty());
    scroller_->get_vadjustment()->set_value(0);
    MeasureLater();
  }
  ShowAccept();
}

// A notice's title scrolls with its words, which leaves them room in a low window.
void Sheet::HeadWords(bool scrolls) {
  if (scrolls == (heading_->get_parent() == &column_)) return;
  heading_->reference();
  if (scrolls) {
    root_->remove(*heading_);
    column_.prepend(*heading_);
  } else {
    column_.remove(*heading_);
    root_->prepend(*heading_);
  }
  heading_->unreference();
  // the column has its own margins
  heading_->set_margin_start(scrolls ? 0 : 24);
  heading_->set_margin_end(scrolls ? 0 : 24);
  heading_->set_margin_bottom(scrolls ? 0 : 16);
  heading_->set_margin_top(scrolls ? 0 : 24);
  column_.set_margin_top(scrolls ? 24 : 0);
}

void Sheet::ShowAccept() {
  if (accept_) accept_->set_sensitive(can_ && (text_.empty() || !read_.isWaiting()));
}

void Sheet::MeasureLater() {
  if (!text_.empty()) measuring_.Once(*scroller_, [this] { Measure(); });
}

void Sheet::Measure() {
  if (text_.empty()) return;
  const auto place = scroller_->get_vadjustment();
  const bool wasRead = read_.isSeen();
  // the last line, not the space under it
  read_.LaidOut(place->get_value() + place->get_page_size(), place->get_upper() - kSheetEnd);
  // the arrow keys go on from where it was
  if (!read_.isMore() && more_->has_focus()) scroller_->grab_focus();
  more_->set_visible(read_.isMore());
  ShowAccept();
  if (!wasRead && read_.isSeen() && onRead) onRead();
}

void Sheet::SetHeading(const Glib::ustring& title) {
  if (heading_->get_text() == title) return;
  heading_->set_text(title);
  set_title(title);
}

void Sheet::SetFoot(const Action& primary) {
  while (auto* child = foot_.get_first_child()) foot_.remove(*child);
  Accepts(nullptr);
  auto* cancel = MakeButton(ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }});
  Action act = primary;
  if (act.approves) {
    // the press asks again: what has just changed wasn't laid out yet
    act.run = [this, run = primary.run] {
      if (isRead() && run) run();
    };
  }
  primary_ = MakeButton(ButtonKind::Primary, act);
  // a sheet of this form asks one thing: another request is another sheet
  if (act.approves) SetAccept(*primary_, "asked", act.enabled);
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  line->set_hexpand(true);
  line->set_margin_start(kFootInset);
  line->set_margin_end(kFootInset);
  for (Gtk::Button* button : {cancel, primary_}) {
    button->set_hexpand(true);
    WrapButton(*button);
    line->append(*button);
  }
  StackWhenTight(*line);
  foot_.append(*line);
  foot_.set_visible(true);
}

void Sheet::SetFoot(Gtk::Widget& foot) {
  while (auto* child = foot_.get_first_child()) foot_.remove(*child);
  Accepts(nullptr);
  primary_ = nullptr;
  foot.set_hexpand(true);
  foot.set_margin_start(kFootInset);
  foot.set_margin_end(kFootInset);
  StackWhenTight(foot);
  foot_.append(foot);
  foot_.set_visible(true);
}

LiveSheet::LiveSheet(Gtk::Widget& over, const Glib::ustring& title, std::function<void()> left)
    : Sheet(over, title), left_(std::move(left)) {
  signal_close_request().connect(
      [this] {
        if (!get_visible() || held_) return true;
        set_visible(false);
        if (left_) left_();
        return true;
      },
      false);
}

void LiveSheet::Finish() { set_visible(false); }

void LiveSheet::SetHeld(bool held) {
  held_ = held;
  set_deletable(!held);
}

GtkWidget* Confirm(Gtk::Widget& over, const Question& question, std::function<void()> confirmed,
                   std::function<void()> stayed) {
  struct Answers {
    std::function<void()> confirmed;
    std::function<void()> stayed;
  };
  auto* window = dynamic_cast<Gtk::Window*>(over.get_root());
  // the app's AdwMessageDialog idiom, its deprecation warnings silenced here only
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(window ? window->gobj() : nullptr,
                                             question.title.c_str(), question.body.c_str());
  AdwMessageDialog* message = ADW_MESSAGE_DIALOG(dialog);
  adw_message_dialog_add_responses(message, "cancel",
                                   question.stay.empty() ? T_("cancel", "Cancel")
                                                         : question.stay.c_str(),
                                   "act", question.act.c_str(), nullptr);
  adw_message_dialog_set_response_appearance(
      message, "act", question.danger ? ADW_RESPONSE_DESTRUCTIVE : ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(message, "cancel");
  gtk_widget_add_css_class(dialog, "ur-sc-ask");
  adw_message_dialog_set_close_response(message, "cancel");
  G_GNUC_END_IGNORE_DEPRECATIONS
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](GtkWidget*, const char* response, gpointer data) {
        const auto& answers = *static_cast<Answers*>(data);
        const auto& run = g_strcmp0(response, "act") == 0 ? answers.confirmed : answers.stayed;
        if (run) run();
      }),
      new Answers{std::move(confirmed), std::move(stayed)},
      +[](gpointer data, GClosure*) { delete static_cast<Answers*>(data); },
      GConnectFlags{});
  // its page may go while it asks: what it would do goes with it
  g_signal_connect_object(over.gobj(), "destroy", G_CALLBACK(gtk_window_destroy), dialog,
                          G_CONNECT_SWAPPED);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
  return dialog;
}

namespace {

// What the clipboard gets of a text; the caller's to let go.
GdkContentProvider* CopyOf(const char* text, bool secret) {
  GdkContentProvider* content = gdk_content_provider_new_typed(G_TYPE_STRING, text);
  if (!secret) return content;
  // as SeedphraseSheet's copy
  GBytes* hint = g_bytes_new_static("secret", 6);
  GdkContentProvider* parts[2] = {
      content, gdk_content_provider_new_for_bytes("x-kde-passwordManagerHint", hint)};
  g_bytes_unref(hint);
  return gdk_content_provider_new_union(parts, 2);
}

// The screen's own, for a copy that outlives the window it was made in.
GdkClipboard* Board() { return gdk_display_get_clipboard(gdk_display_get_default()); }

}  // namespace

bool CopyText(Gtk::Widget& from, const Glib::ustring& text, bool secret) {
  return CopyAndSay(
      [&] {
        GdkContentProvider* content = CopyOf(text.c_str(), secret);
        const bool took = gdk_clipboard_set_content(from.get_clipboard()->gobj(), content);
        g_object_unref(content);
        return took;
      },
      [&](const Words& words) { ShowToast(from, T_(words.key, words.english)); });
}

TimedCopy::TimedCopy() {
  // before GTK hands the clipboard to the desktop's own for after the app
  if (const auto app = Gio::Application::get_default())
    ending_ = app->signal_shutdown().connect([this] { Clear(); }, false);
}

TimedCopy::~TimedCopy() {
  ending_.disconnect();
  Clear();
}

bool TimedCopy::Put(const std::string& text, bool secret, int64_t seconds) {
  Clear();
  GdkContentProvider* content = CopyOf(text.c_str(), secret);
  const bool took = gdk_clipboard_set_content(Board(), content);
  if (took && seconds > 0) {
    content_ = content;
    over_ = Glib::signal_timeout().connect_seconds(
        [this] {
          Clear();
          return false;
        },
        static_cast<unsigned>(seconds));
  } else {
    g_object_unref(content);
  }
  return took;
}

void TimedCopy::Clear() {
  over_.disconnect();
  if (!content_) return;
  // what another copy put there since is the person's
  if (gdk_clipboard_get_content(Board()) == content_) gdk_clipboard_set_content(Board(), nullptr);
  g_object_unref(std::exchange(content_, nullptr));
}

std::string StoredSize(int64_t byteCount) {
  const lconv* locale = std::localeconv();
  std::string decimal = locale && *locale->decimal_point ? locale->decimal_point : ".";
  // glibc gives these digits a dot, which they don't have
  if (!OwnZero().empty()) decimal = "\u066B";
  return InOwnDigits(FormatStoredSize(byteCount, decimal));
}

std::string MoneyText(int64_t nanoUsd, Money form) {
  MoneyShape shape;
  const lconv* locale = std::localeconv();
  // the C locale writes no money
  if (locale && *locale->mon_decimal_point) {
    shape.decimal = locale->mon_decimal_point;
    shape.group = locale->mon_thousands_sep;
    shape.symbolFirst = locale->p_cs_precedes == 1;
    shape.spaced = locale->p_sep_by_space == 1;
  }
  return InOwnDigits(FormatMoney(nanoUsd, form, shape));
}

}  // namespace urnw::sidecar
