// SPDX-License-Identifier: MPL-2.0
#include "sidecar/ComputeBar.hpp"

#include <adwaita.h>

#include <algorithm>
#include <string>
#include <vector>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"

namespace urnw::sidecar {
namespace {

// the transfer balance's bar (UsageBar.cpp, AccountPage.cpp)
constexpr int kBarHeight = 32;
constexpr double kBarRadius = 12.0;
constexpr double kPartGap = 1.0;
constexpr double kEmptyTrack = 0.35;
constexpr int kLineGap = 8;
constexpr int kDot = 8;

const ThemedRgba& ColorOf(size_t part) {
  // by ComputeBarPartOf
  static constexpr const ThemedRgba* kColors[kComputeBarParts] = {
      &kUrComputeStorageUsed, &kUrComputeStorageLeft, &kUrComputeUsed, &kUrComputeSetAside,
      &kUrDecor};
  return *kColors[part];
}

void SetSource(const Cairo::RefPtr<Cairo::Context>& cr, const Rgba& color, double alpha = 1.0) {
  cr->set_source_rgba(color.r, color.g, color.b, color.a * alpha);
}

bool HighContrast() {
  return adw_style_manager_get_high_contrast(adw_style_manager_get_default());
}

void Trace(const Cairo::RefPtr<Cairo::Context>& cr, double width, double height, double inset) {
  const double left = inset, top = inset, right = width - inset, bottom = height - inset;
  const double r = std::max(0.0, std::min(kBarRadius, height / 2.0) - inset);
  cr->begin_new_path();
  cr->arc(left + r, top + r, r, G_PI, 3 * G_PI / 2);
  cr->arc(right - r, top + r, r, 3 * G_PI / 2, 2 * G_PI);
  cr->arc(right - r, bottom - r, r, 0, G_PI / 2);
  cr->arc(left + r, bottom - r, r, G_PI / 2, G_PI);
  cr->close_path();
}

// The dot is drawn, not written: a span's color would be taken for the pink of a text
// when the scheme changes (theme::RemapMarkupColors).
Gtk::Widget* MakeKey(const Glib::ustring& words, size_t part, Gtk::Label** label = nullptr) {
  auto* key = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 6);
  key->set_margin_end(kGapTight);  // with the gap of the line, as the transfer bar's legend
  auto* dot = Gtk::make_managed<Gtk::DrawingArea>();
  dot->set_content_width(kDot);
  dot->set_content_height(kDot);
  dot->set_valign(Gtk::Align::CENTER);
  dot->set_draw_func([part](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    SetSource(cr, ColorOf(part));
    cr->arc(width / 2.0, height / 2.0, std::min(width, height) / 2.0, 0, 2 * G_PI);
    cr->fill();
  });
  kit::MarkDecorative(*dot);
  key->append(*dot);
  auto* text = Gtk::make_managed<Gtk::Label>(words);
  text->add_css_class("ur-caption");
  // on one line where that fits, and never wider than the page
  text->set_wrap(true);
  text->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  text->set_xalign(0);
  if (label) *label = text;
  kit::MarkDecorative(*text);
  key->append(*text);
  kit::MarkDecorative(*key);
  return key;
}

}  // namespace

ComputeBarDrawing::ComputeBarDrawing() : Gtk::Box(Gtk::Orientation::VERTICAL, kLineGap) {
  EnsureBrandCss();
  add_css_class("ur-compute-parts");
  bar_.set_content_height(kBarHeight);
  bar_.set_hexpand(true);
  bar_.set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    Draw(cr, width, height);
  });
  kit::MarkDecorative(bar_);
  append(bar_);

  auto* legend = Gtk::make_managed<WrapBox>();
  storageKey_ = MakeKey({}, kStorageUsed, &storageWords_);
  storageKey_->set_visible(false);
  legend->Append(*storageKey_);
  legend->Append(*MakeKey(T_("used_data_key", "Used"), kComputeUsed));
  legend->Append(*MakeKey(T_("compute_reserved", "Set aside"), kComputeSetAside));
  legend->Append(*MakeKey(T_("available_data_key", "Available"), kComputeAvailable));
  kit::MarkDecorative(*legend);
  append(*legend);
  contrast_ = g_signal_connect_swapped(adw_style_manager_get_default(), "notify::high-contrast",
                                       G_CALLBACK(gtk_widget_queue_draw), bar_.gobj());
}

ComputeBarDrawing::~ComputeBarDrawing() {
  g_signal_handler_disconnect(adw_style_manager_get_default(), contrast_);
}

void ComputeBarDrawing::Show(const ComputeBarView& view) {
  points_ = view.points;
  storageKey_->set_visible(view.storageShown);
  if (view.storageShown) {
    storageWords_->set_text(T_("compute_storage_included", "Included storage") +
                            std::string(" ") + IncludedStorageWords(view));
  }
  bar_.queue_draw();
}

void ComputeBarDrawing::Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
  const double w = width;
  const double h = std::min(height, kBarHeight);
  const bool contrast = HighContrast();
  cr->save();
  Trace(cr, w, h, 0);
  cr->clip();
  // it starts where its language does
  if (get_direction() == Gtk::TextDirection::RTL) {
    cr->translate(w, 0);
    cr->scale(-1, 1);
  }
  const std::vector<ComputeBarPart> parts =
      contrast ? ComputeBarParts(points_, w, 2 * kPartGap, 2 * kPartGap)
               : ComputeBarParts(points_, w, kPartGap);
  if (parts.empty()) {
    SetSource(cr, kUrDecor, kEmptyTrack);
    cr->paint();
  }
  for (const ComputeBarPart& part : parts) {
    if (part.right <= part.left) continue;
    SetSource(cr, ColorOf(part.index));
    cr->rectangle(part.left, 0, part.right - part.left, h);
    cr->fill();
  }
  cr->restore();
  if (!contrast) return;
  // an edge in the text's color: the track and the page are too near each other here
  Trace(cr, w, h, 0.5);
  SetSource(cr, kUrText);
  cr->set_line_width(1);
  cr->stroke();
}

std::string IncludedStorageWords(const ComputeBarView& view) {
  return Format(T_("compute_storage_used_of", "{0} of {1}"),
                InSentence(StoredSize(view.storageUsedByteCount)),
                InSentence(StoredSize(view.storageIncludedByteCount)));
}

Glib::ustring ComputeBarWords(const ComputeBarView& view) {
  const std::string name = T_("account_compute_balance", "Compute balance");
  if (view.amount == ComputeBarView::Amount::Loading) {
    return name + ", " + T_("loading", "Loading...");
  }
  if (view.amount != ComputeBarView::Amount::Money) return name;
  const std::string used = MoneyText(view.usedNanoUsd, Money::Balance);
  const std::string setAside = MoneyText(view.setAsideNanoUsd, Money::Balance);
  const std::string available = MoneyText(view.availableNanoUsd, Money::Balance);
  if (!view.storageShown) {
    return Format(T_("compute_bar_label",
                     "Compute balance: {0} used, {1} set aside, {2} available"),
                  used, setAside, available);
  }
  return Format(T_("compute_bar_label_storage",
                   "Compute balance: {0} of {1} of included storage used. Then {2} used, {3} set "
                   "aside, {4} available"),
                InSentence(StoredSize(view.storageUsedByteCount)),
                InSentence(StoredSize(view.storageIncludedByteCount)), used, setAside, available);
}

ComputeBar::ComputeBar(ComputeBarSource& source) : source_(source) {
  add_css_class("ur-compute-bar");
  set_has_frame(false);
  set_hexpand(true);

  auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kLineGap);
  kit::MarkDecorative(drawing_);
  column->append(drawing_);
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  name_.set_text(T_("account_compute_balance", "Compute balance"));
  name_.add_css_class("ur-value");
  name_.add_css_class("dim-label");
  name_.set_xalign(0);
  name_.set_hexpand(true);
  name_.set_wrap(true);
  name_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  kit::MarkDecorative(name_);
  line->append(name_);
  amount_.add_css_class("ur-value");
  kit::MarkDecorative(amount_);
  line->append(amount_);
  auto* chevron = Gtk::make_managed<Gtk::Image>();
  chevron->set_from_icon_name("go-next-symbolic");
  chevron->set_pixel_size(11);
  chevron->add_css_class("ur-label-faint");
  chevron->set_valign(Gtk::Align::CENTER);
  kit::MarkDecorative(*chevron);
  line->append(*chevron);
  kit::MarkDecorative(*line);
  column->append(*line);
  kit::MarkDecorative(*column);
  set_child(*column);

  signal_clicked().connect([this] {
    // what couldn't be read is read again on the way: the bar has no button for that
    const ComputeBarView& view = source_.view();
    if (view.amount == ComputeBarView::Amount::None && view.canRetry && source_.retry) {
      source_.retry();
    }
    if (source_.open) source_.open(*this);
  });
  changed_ = source_.signal_changed().connect([this] { Draw(); });
  Draw();
}

ComputeBar::~ComputeBar() { changed_.disconnect(); }

void ComputeBar::Draw() {
  const ComputeBarView& view = source_.view();
  set_visible(view.shown);
  drawing_.Show(view);
  const bool money = view.amount == ComputeBarView::Amount::Money;
  amount_.set_text(money ? MoneyText(view.availableNanoUsd, Money::Balance)
                   : view.amount == ComputeBarView::Amount::Loading
                       ? std::string(T_("loading", "Loading..."))
                       : std::string());
  const auto mark = [this](const char* css, bool on) {
    if (on) {
      amount_.add_css_class(css);
    } else {
      amount_.remove_css_class(css);
    }
  };
  mark("ur-danger-text", money && view.availableNanoUsd < 0);
  mark("dim-label", !money);
  kit::SetAccessibleLabel(*this, ComputeBarWords(view));
  const std::string since = money ? bot::DayOf(view.usedSinceDay) : std::string();
  set_tooltip_text(since.empty() ? std::string()
                                 : Format(T_("compute_used_since", "Used since {}"), since));
}

}  // namespace urnw::sidecar
