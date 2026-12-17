// SPDX-License-Identifier: MPL-2.0
#include "Ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include <adwaita.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>

#include "ThemeHost.hpp"

namespace urnw {
namespace {

// The brand visual system, in both schemes: a template whose colors are roles,
// `$name`, written out for the scheme in force (ThemePalette.hpp, ThemeHost.hpp).
// The literals left keep their color in both: the highlighted chips' bright
// fills under dark ink (the coral chip's ink is the fill ink role: #101010
// on the dark coral, 6.8:1, white on the light one). The alpha() color
// function comes from the GTK CSS parser; adw_init runs before any window
// builds.
constexpr const char* kDrawerCss = R"(
/* surfaces + text */
window.background { background-color: $page; color: $text; }
.dim-label { color: $textMuted; opacity: 1; }
.ur-label-faint { color: $textFaint; }
/* decoration, never text nor a row's arrow: empty-state illustrations */
.ur-decor { color: $decor; }
/* amber for runtime constraint warnings (kUrAmber); symbolic icons follow it */
.ur-amber { color: $amber; }
/* cards: radius 12, padding 16, the card fill and a hairline; a tappable card
   lightens on hover, one step up the ladder (in a sheet: UrTheme.cpp), its
   edge to the hovered hairline */
.ur-card { background-color: $card; border: 1px solid $hairline;
  border-radius: 12px; padding: 16px; }
.ur-card-tappable { transition: background-color 150ms ease, border-color 150ms ease; }
.ur-card-tappable:hover { background-color: $liftSelect; border-color: $hairlineHover; }
/* windows UrCardPressedBrush #2A2A2A */
.ur-card-tappable:active {
  background-color: $liftPress; border-color: $hairlineHover; }
/* the same row as a real button (in the tab order, Enter or Space picks it,
   a button to a screen reader): the button's own fill, padding and bold face
   off, so it looks like the box it replaces; the focus ring stays */
button.ur-card-tappable { background: none; box-shadow: none; padding: 0;
  min-height: 0; min-width: 0; font-weight: normal; }
/* click-to-copy text as a button: the text's own look and no chrome, a
   faint fill on hover; the focus ring stays */
button.ur-copy-text { background: none; box-shadow: none; padding: 0;
  min-height: 0; min-width: 0; font-weight: normal; border-radius: 4px; }
button.ur-copy-text:hover { background-color: alpha($line, .04); }
.ur-banner { background-color: $card; border-radius: 12px; padding: 12px; }
/* dns recommendation pill: a small left-aligned coral-tinted capsule atop the
   Custom DNS card, nudging when the applied dns settings differ from the
   recommended ones (apple ConnectStatsSections.DnsRecommendationPill). font +
   text color inherit to the dot + message labels; the dot overrides its color
   with the country hex via inline markup. */
.ur-dns-pill { font-size: 11px; font-weight: 500; color: $textBright; padding: 5px 10px;
  border-radius: 999px; background-color: alpha($coral, .15); }
/* capsule state chips */
.ur-chip { font-size: 10px; font-weight: 600; padding: 3px 7px; border-radius: 999px; }
.ur-chip-green { color: $green; background-color: alpha($green, .14); }
.ur-chip-green-hi { color: #101010; background-color: #87fb67; }
.ur-chip-gold { color: $gold; background-color: alpha($gold, .14); }
.ur-chip-gold-hi { color: #101010; background-image: linear-gradient(#FFE082, #FFC400); }
.ur-chip-coral { color: $coral; background-color: alpha($coral, .14); }
.ur-chip-coral-hi { color: $onFill; background-color: $coralFill; }
.ur-chip-amber { color: $amber; background-color: alpha($amber, .14); }
.ur-chip-amber-hi { color: #101010; background-color: #F5C242; }
.ur-chip-muted { color: $textMuted; background-color: alpha($textMuted, .16); }
.ur-chip-muted-hi { color: $onFill; background-color: $textMuted; }
/* status dots + values */
.ur-dot-on { color: $green; }
.ur-dot-off { color: alpha($decor, .4); }
.ur-value-on { color: $green; }
/* monospace values (ids, IPs, URLs, identity key hashes) */
.ur-mono-13 { font-family: monospace; font-size: 13px; font-weight: 500; }
.ur-mono-12 { font-family: monospace; font-size: 12px; }
.ur-mono-11 { font-family: monospace; font-size: 11px; }
.ur-caption-12 { font-size: 12px; }
.ur-caption-11 { font-size: 11px; }
/* the ip family status row: column labels in the pixel display face at the
   app's smallest NeueBit size (.ur-onb-neuebit-small); the tier color comes
   from .dim-label / .ur-label-faint on the label, and tweens like the apple
   row's 1s tween */
.ur-ipfamily-label { font-family: "PP NeueBit"; font-size: 16px; font-weight: bold;
  transition: color 1000ms ease; }
.ur-ipfamily-line { transition: color 1000ms ease; }
.ur-caption-10 { font-size: 10px; }
/* contract-details direction tints (send green / receive pink): arrow + rate */
.ur-fg-green { color: $green; }
.ur-fg-pink { color: $pink; }
/* the "N new" chip of the contract details and the DNS sheet's recent lookups:
   accent capsule with dark text */
button.ur-newchip { background-color: $accentFill; color: $onFill; border-radius: 999px;
  padding: 6px 12px; min-height: 0; }
button.ur-newchip:hover { background-color: $accentFillHover; }
button.ur-newchip:active { background-color: $accentFillActive; }
/* a dialog's primary action: the action blue with dark ink (#101010 on the
   dark blue, 6.0:1; white on the light one), darkening under the pointer;
   lime is for earnings (the dark-theme review) */
button.suggested-action { background-color: $accentFill; color: $onFill; }
button.suggested-action:hover { background-color: $accentFillHover; }
button.suggested-action:active { background-color: $accentFillActive; }
button.suggested-action:disabled { background-color: alpha($accentFill, .2); color: alpha(#101010, .4); }
/* danger */
/* danger: in light the red's tint is 10% at rest and 15% under the pointer,
   so its words keep 4.5:1 on it */
button.destructive-action { background-color: $dangerTint; color: $danger; }
button.destructive-action:hover { background-color: $dangerTintHover; }
button.destructive-action.flat { background: none; }
button.destructive-action.flat:hover { background-color: $dangerTintFlatHover; }
/* switches: brand blue when on */
switch:checked { background-color: $blue; }
/* usage-bar legend dots take a per-series color via inline markup; the plan
   card and upgrade sheet reuse the card system above. */
/* upgrade product option cards: the control outline, the action blue's
   border when selected */
button.ur-option { background: none; border: 2px solid $fieldLine; border-radius: 8px; padding: 14px 16px; }
button.ur-option:hover { background-color: alpha($line, .04); }
button.ur-option:checked { border-color: $accentLine; background: none; }
/* verification code entry: large centered glyphs (the mac OTP boxes) */
entry.ur-otp { font-family: monospace; font-size: 24px; letter-spacing: 12px; }
/* inline form validation text */
.ur-error-text { color: $coral; }
)";

int HexNibble(char c) {
  if ('0' <= c && c <= '9') return c - '0';
  if ('a' <= c && c <= 'f') return 10 + (c - 'a');
  if ('A' <= c && c <= 'F') return 10 + (c - 'A');
  return -1;
}

}  // namespace

void PostToMain(std::function<void()> fn) {
  // g_idle_add is documented thread-safe; the closure runs once on the GTK main loop.
  auto* heap = new std::function<void()>(std::move(fn));
  g_idle_add(
      +[](gpointer data) -> gboolean {
        auto* f = static_cast<std::function<void()>*>(data);
        (*f)();
        delete f;
        return G_SOURCE_REMOVE;
      },
      heap);
}

Rgba ParseHexColor(const std::string& hex, const Rgba& fallback) {
  std::string digits;
  digits.reserve(hex.size());
  for (char c : hex) {
    if (HexNibble(c) >= 0) digits.push_back(c);
  }
  if (digits.size() != 6) return fallback;
  auto channel = [&](size_t i) {
    return (HexNibble(digits[i]) * 16 + HexNibble(digits[i + 1])) / 255.0;
  };
  return Rgba{channel(0), channel(2), channel(4), 1.0};
}

std::string HexForMarkup(const Rgba& color) { return HexOf(color); }

void SetSourceRgba(const Cairo::RefPtr<Cairo::Context>& cr, const Rgba& color, double alpha) {
  cr->set_source_rgba(color.r, color.g, color.b, alpha);
}

std::string MarkdownLinksToPango(const std::string& markdown) {
  auto escape = [](const std::string& text) {
    char* escaped = g_markup_escape_text(text.c_str(), -1);
    std::string out = escaped ? escaped : "";
    g_free(escaped);
    return out;
  };
  std::string out;
  size_t pos = 0;
  while (pos < markdown.size()) {
    const size_t open = markdown.find('[', pos);
    if (open == std::string::npos) break;
    const size_t closeText = markdown.find(']', open);
    if (closeText == std::string::npos || closeText + 1 >= markdown.size() ||
        markdown[closeText + 1] != '(') {
      break;
    }
    const size_t closeUrl = markdown.find(')', closeText + 2);
    if (closeUrl == std::string::npos) break;
    out += escape(markdown.substr(pos, open - pos));
    const std::string text = markdown.substr(open + 1, closeText - open - 1);
    const std::string url = markdown.substr(closeText + 2, closeUrl - closeText - 2);
    out += "<a href=\"" + escape(url) + "\">" + escape(text) + "</a>";
    pos = closeUrl + 1;
  }
  out += escape(markdown.substr(pos));
  return out;
}

void EnsureDrawerCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  theme::AddStylesheet(kDrawerCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

Gtk::Box* MakeCard(int spacing) {
  auto* card = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, spacing);
  card->add_css_class("ur-card");
  return card;
}

Gtk::Label* MakeChip(const std::string& text, const std::string& colorClass, bool highlighted) {
  auto* chip = Gtk::make_managed<Gtk::Label>(text);
  chip->add_css_class("ur-chip");
  chip->add_css_class("ur-chip-" + colorClass + (highlighted ? "-hi" : ""));
  chip->set_valign(Gtk::Align::CENTER);
  return chip;
}

Gtk::Label* MakeCaption(const std::string& text) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class("dim-label");
  label->add_css_class("caption");
  label->set_xalign(0);
  return label;
}

Gtk::Button* MakeNewChip(Gtk::Label*& label) {
  auto* chip = Gtk::make_managed<Gtk::Button>();
  chip->add_css_class("ur-newchip");
  chip->set_halign(Gtk::Align::CENTER);
  chip->set_valign(Gtk::Align::START);
  chip->set_margin_top(8);
  chip->set_visible(false);
  auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
  auto* up = Gtk::make_managed<Gtk::Image>();
  up->set_from_icon_name("go-up-symbolic");
  up->set_pixel_size(10);
  content->append(*up);
  label = Gtk::make_managed<Gtk::Label>();
  content->append(*label);
  chip->set_child(*content);
  return chip;
}

void RemoveAllChildren(Gtk::Box& box) {
  while (Gtk::Widget* child = box.get_first_child()) {
    box.remove(*child);
  }
}

void SetPointerCursor(Gtk::Widget& widget) {
  gtk_widget_set_cursor_from_name(widget.gobj(), "pointer");
}

Gtk::Button* MakeCopyTextButton(Gtk::Label& label, const Glib::ustring& hint,
                                std::function<void()> copy) {
  auto* button = Gtk::make_managed<Gtk::Button>();
  button->add_css_class("ur-copy-text");
  button->set_child(label);
  button->set_tooltip_text(hint);
  SetPointerCursor(*button);
  // a button whose child is set has no name of its own: the text is the name
  gtk_accessible_update_property(GTK_ACCESSIBLE(button->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                 label.get_text().c_str(), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                 hint.c_str(), -1);
  gtk_accessible_update_state(GTK_ACCESSIBLE(label.gobj()), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
  button->signal_clicked().connect([copy = std::move(copy)] { copy(); });
  return button;
}

void ShowToast(Gtk::Widget& context, const std::string& message) {
  for (GtkWidget* widget = GTK_WIDGET(context.gobj()); widget;
       widget = gtk_widget_get_parent(widget)) {
    if (ADW_IS_TOAST_OVERLAY(widget)) {
      adw_toast_overlay_add_toast(ADW_TOAST_OVERLAY(widget), adw_toast_new(message.c_str()));
      return;
    }
  }
}

ToastSlot::~ToastSlot() { Forget(); }

void ToastSlot::Forget() {
  if (!toast_) return;
  g_object_remove_weak_pointer(G_OBJECT(toast_), &toast_);
  toast_ = nullptr;
}

void ToastSlot::Dismiss() {
  if (!toast_) return;
  AdwToast* toast = ADW_TOAST(toast_);
  Forget();
  adw_toast_dismiss(toast);
}

void ToastSlot::Show(Gtk::Widget& context, const std::string& message,
                     const std::string& buttonLabel, std::function<void()> onButton) {
  AdwToastOverlay* overlay = nullptr;
  for (GtkWidget* widget = GTK_WIDGET(context.gobj()); widget;
       widget = gtk_widget_get_parent(widget)) {
    if (ADW_IS_TOAST_OVERLAY(widget)) {
      overlay = ADW_TOAST_OVERLAY(widget);
      break;
    }
  }
  if (!overlay) return;
  Dismiss();
  AdwToast* toast = adw_toast_new(message.c_str());
  if (!buttonLabel.empty() && onButton) {
    adw_toast_set_button_label(toast, buttonLabel.c_str());
    // the closure owns the callback; "button-clicked" fires once, as the
    // button also dismisses the toast
    auto* callback = new std::function<void()>(std::move(onButton));
    g_signal_connect_data(
        toast, "button-clicked",
        G_CALLBACK(+[](AdwToast*, gpointer data) {
          (*static_cast<std::function<void()>*>(data))();
        }),
        callback,
        +[](gpointer data, GClosure*) { delete static_cast<std::function<void()>*>(data); },
        GConnectFlags(0));
  }
  toast_ = toast;
  g_object_add_weak_pointer(G_OBJECT(toast), &toast_);
  adw_toast_overlay_add_toast(overlay, toast);  // takes the toast
}

void AddEscapeToClose(Gtk::Window& window) {
  auto key = Gtk::EventControllerKey::create();
  key->signal_key_pressed().connect(
      [&window](guint keyval, guint, Gdk::ModifierType) -> bool {
        if (keyval == GDK_KEY_Escape) {
          window.set_visible(false);
          return true;
        }
        return false;
      },
      false);
  window.add_controller(key);
}

void AnimateEntrance(Gtk::Widget& widget, unsigned delayMs, int slideOffset,
                     unsigned durationMs) {
  widget.set_opacity(0);
  const int baseMargin = widget.get_margin_top();
  if (0 < slideOffset) widget.set_margin_top(baseMargin + slideOffset);

  Gtk::Widget* target = &widget;
  auto start = [target, baseMargin, slideOffset, durationMs] {
    // frame-clock driven cubic ease-out; the tick callback dies with the widget
    auto startTime = std::make_shared<gint64>(-1);
    target->add_tick_callback(
        [target, baseMargin, slideOffset, durationMs,
         startTime](const Glib::RefPtr<Gdk::FrameClock>& clock) -> bool {
          const gint64 now = clock->get_frame_time();  // µs
          if (*startTime < 0) *startTime = now;
          const double progress =
              std::min(1.0, static_cast<double>(now - *startTime) / (durationMs * 1000.0));
          const double eased = 1 - std::pow(1 - progress, 3);
          target->set_opacity(eased);
          if (0 < slideOffset) {
            target->set_margin_top(
                baseMargin + static_cast<int>(slideOffset * (1 - eased) + 0.5));
          }
          return progress < 1.0;
        });
  };
  if (delayMs == 0) {
    start();
  } else {
    // track_obj drops the timeout if the widget is destroyed before it fires
    Glib::signal_timeout().connect_once(sigc::track_obj(start, widget), delayMs);
  }
}

}  // namespace urnw

