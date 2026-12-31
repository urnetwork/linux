// SPDX-License-Identifier: MPL-2.0
#include "Ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <adwaita.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>

#include "DialogDismissPolicy.hpp"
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
// DESIGNSTYLE "Buttons": a button with words and no class of its own is a
// secondary, one control outline and no fill. Its provider sits under the
// app's others, so every other rule of the app wins over it.
constexpr const char* kPlainButtonCss = R"(
/* no text in the system's face, and no button bold by the theme's own rule */
window, popover, tooltip { font-family: "PP Neue Montreal"; }
button { font-weight: 400; }
button.text-button:not(.flat):not(.link) {
  background-color: transparent; background-image: none; color: $text;
  border: 1px solid $controlLine; border-radius: 12px; box-shadow: none;
  min-height: 34px; padding: 0 15px;
  font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
}
button.text-button:not(.flat):not(.link):hover { background-color: $hoverVeil; }
button.text-button:not(.flat):not(.link):active { background-color: $pressVeil; }
button.text-button:disabled { opacity: 0.38; }
/* minimal: words in blue, no fill, in the app's own text font */
button.text-button.flat {
  color: $blueText;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400;
}
)";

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
.ur-card-tappable:hover { background-color: $liftSelect; }
/* windows UrCardPressedBrush #2A2A2A */
.ur-card-tappable:active {
  background-color: $liftPress; }
/* the same row as a real button (in the tab order, Enter or Space picks it,
   a button to a screen reader): the button's own fill, padding and bold face
   off, so it looks like the box it replaces; the focus ring stays */
button.ur-card-tappable { background: none; box-shadow: none; padding: 0;
  min-height: 0; min-width: 0; font-weight: normal; }
/* click-to-copy text as a button: the text's own look and no chrome, a
   faint fill on hover; the focus ring stays */
button.ur-copy-text { background: none; box-shadow: none; padding: 0;
  min-height: 0; min-width: 0; font-weight: normal; border-radius: 8px; }
button.ur-copy-text:hover { background-color: alpha($line, .04); }
.ur-banner { background-color: $card; border-radius: 12px; padding: 16px; }
/* dns recommendation pill: a small left-aligned coral-tinted capsule atop the
   Custom DNS card, nudging when the applied dns settings differ from the
   recommended ones (apple ConnectStatsSections.DnsRecommendationPill). font +
   text color inherit to the dot + message labels; the dot overrides its color
   with the country hex via inline markup. */
.ur-dns-pill { font-size: 8.25pt; line-height: 12pt; color: $textBright; padding: 4px 12px;
  border-radius: 999px; background-color: alpha($coral, .15); }
/* capsule state chips */
.ur-chip { font-size: 8.25pt; line-height: 12pt; font-weight: 400; padding: 4px 8px; border-radius: 999px; }
.ur-chip-green { color: $green; background-color: alpha($green, .14); }
.ur-chip-green-hi { color: $onFill; background-color: $green; }
.ur-chip-gold { color: $gold; background-color: alpha($gold, .14); }
.ur-chip-gold-hi { color: $onFill; background-color: $gold; }
.ur-chip-coral { color: $coral; background-color: alpha($coral, .14); }
.ur-chip-coral-hi { color: $onFill; background-color: $danger; }
.ur-chip-amber { color: $amber; background-color: alpha($amber, .14); }
.ur-chip-amber-hi { color: $onFill; background-color: $amber; }
.ur-chip-muted { color: $textMuted; background-color: alpha($textMuted, .16); }
.ur-chip-muted-hi { color: $onFill; background-color: $textMuted; }
/* status dots + values */
.ur-dot-on { color: $green; }
.ur-dot-off { color: alpha($decor, .4); }
.ur-value-on { color: $green; }
/* monospace values (ids, IPs, URLs, identity key hashes) */
.ur-mono-13 { font-family: monospace; font-size: 9.75pt; line-height: 15pt; }
.ur-mono-12 { font-family: monospace; font-size: 9.75pt; line-height: 15pt; }
.ur-mono-11 { font-family: monospace; font-size: 8.25pt; line-height: 12pt; }
.ur-caption-12 { font-size: 9pt; line-height: 12pt; }
.ur-caption-11 { font-size: 8.25pt; line-height: 12pt; }
/* the ip family status row: column labels in the pixel display face at the
   app's smallest NeueBit size (.ur-onb-neuebit-small); the tier color comes
   from .dim-label / .ur-label-faint on the label, and tweens like the apple
   row's 1s tween */
.ur-ipfamily-label { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt;
  transition: color 1000ms ease; }
.ur-ipfamily-line { transition: color 1000ms ease; }
.ur-caption-10 { font-size: 8.25pt; line-height: 12pt; }
/* contract-details send tint (green): arrow + rate; receive reads in the primary text */
.ur-fg-green { color: $green; }
/* the "N new" chip of the contract details and the DNS sheet's recent lookups:
   accent capsule with dark text */
button.ur-newchip { background-color: $blue; color: $onFill; border-radius: 999px;
  padding: 8px 12px; min-height: 20px; }
button.ur-newchip:hover { background-color: $blueHover; }
button.ur-newchip:active { background-color: $bluePress; }
/* the primary, and the primary of a confirm that destroys */
button.suggested-action {
  background-color: $blue; color: $onFill; border: none; min-height: 36px; padding: 0 16px; }
button.suggested-action:hover { background-color: $blueHover; }
button.suggested-action:active { background-color: $bluePress; }
button.suggested-action:disabled { opacity: 0.38; }
button.destructive-action {
  background-color: $danger; color: $onFill; border: none; min-height: 36px; padding: 0 16px; }
button.destructive-action:hover { background-color: $dangerHover; }
button.destructive-action:active { background-color: $dangerPress; }
/* a row's own act that destroys is minimal: Danger words, no fill */
button.destructive-action.flat { background: none; color: $danger; min-height: 32px; padding: 0 8px; }
button.destructive-action.flat:hover { background-color: $hoverVeil; }
button.destructive-action.flat:active { background-color: $pressVeil; }
/* usage-bar legend dots take a per-series color via inline markup; the plan
   card and upgrade sheet reuse the card system above. */
/* upgrade product option cards: the control outline, the action blue's
   border when selected */
button.ur-option { background: none; border: 1px solid $controlLine; border-radius: 12px; padding: 16px; }
button.ur-option:hover { background-color: alpha($line, .04); }
button.ur-option:checked { border: 2px solid $blue; padding: 15px; background: none; }
/* verification code entry: large centered glyphs (the mac OTP boxes) */
entry.ur-otp { font-family: monospace; font-size: 15pt; line-height: 21pt; letter-spacing: 12px; }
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
  // g_idle_add_full is documented thread-safe; the closure runs once on the GTK main loop.
  auto* heap = new std::function<void()>(std::move(fn));
  // ahead of GTK's redraw: at the default idle priority an answer waits for as long as frames
  // are being drawn, which under a turning spinner and a slow renderer is without end
  g_idle_add_full(
      G_PRIORITY_HIGH_IDLE,
      +[](gpointer data) -> gboolean {
        auto* f = static_cast<std::function<void()>*>(data);
        (*f)();
        delete f;
        return G_SOURCE_REMOVE;
      },
      heap, nullptr);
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
  theme::AddStylesheet(kPlainButtonCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION - 1);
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

// ---- dismissing a dialog ------------------------------------------------------
namespace {

constexpr const char* kDismissKey = "ur-dismiss";

// One dialog's dismissal, kept with its window.
struct DismissState {
  GtkWindow* window = nullptr;
  Dismissal dismissal;
  dismiss::OutsideClick click;
  std::vector<std::function<void()>> keepDrafts;
};

// What a dismissed dialog's field held, and what it had opened with.
struct Draft {
  Glib::ustring opened;
  Glib::ustring typed;
};

std::map<std::string, Draft>& Drafts() {
  static std::map<std::string, Draft> drafts;
  return drafts;
}

// The window's, made at the first call.
DismissState& DismissStateOf(GtkWindow* window) {
  auto* state = static_cast<DismissState*>(g_object_get_data(G_OBJECT(window), kDismissKey));
  if (state == nullptr) {
    state = new DismissState;
    state->window = window;
    g_object_set_data_full(G_OBJECT(window), kDismissKey, state,
                           +[](gpointer data) { delete static_cast<DismissState*>(data); });
  }
  return *state;
}

int64_t MonotonicMs() { return g_get_monotonic_time() / 1000; }

// One of each for the app: what closes one dialog goes on in another window.
dismiss::ClosingClick& LastClosingClick() {
  static dismiss::ClosingClick click;
  return click;
}
dismiss::EscapeKey& Escape() {
  static dismiss::EscapeKey key;
  return key;
}

int DismissSetting(GtkWindow* window, const char* name) {
  int value = 0;
  g_object_get(gtk_widget_get_settings(GTK_WIDGET(window)), name, &value, nullptr);
  return value;
}

// Whether any window of the app has the focus.
bool AppActive() {
  GListModel* windows = gtk_window_get_toplevels();
  bool active = false;
  for (guint i = 0; !active && i < g_list_model_get_n_items(windows); ++i) {
    auto* window = static_cast<GtkWindow*>(g_list_model_get_item(windows, i));
    active = gtk_window_is_active(window);
    g_object_unref(window);
  }
  return active;
}

bool Allowed(const DismissState& state) {
  return !state.dismissal.allowed || state.dismissal.allowed();
}

// The window may go with its close: nothing of the state is read after it.
void RunDismissal(DismissState& state) {
  if (!Allowed(state)) return;
  for (const auto& keep : state.keepDrafts) keep();
  const std::function<void()> close = state.dismissal.close;
  close();
}

// The raw presses the dialog gets. It is modal, so GTK hands it those made on
// the windows it blocks too: they carry the other window's surface.
gboolean OnDialogPointer(GtkEventControllerLegacy*, GdkEvent* event, gpointer data) {
  auto& state = *static_cast<DismissState*>(data);
  const GdkEventType type = gdk_event_get_event_type(event);
  if (type == GDK_TOUCH_CANCEL || type == GDK_GRAB_BROKEN) {
    state.click.Cancel();
    return FALSE;
  }
  const bool down = type == GDK_BUTTON_PRESS || type == GDK_TOUCH_BEGIN;
  if (!down && type != GDK_BUTTON_RELEASE && type != GDK_TOUCH_END) return FALSE;
  const int64_t now = MonotonicMs();
  if (down && LastClosingClick().Takes(now)) {
    state.click.Cancel();
    return TRUE;
  }
  // a popover's surface belongs to the window under it
  GdkSurface* surface = gdk_event_get_surface(event);
  while (surface != nullptr && GDK_IS_POPUP(surface)) {
    surface = gdk_popup_get_parent(GDK_POPUP(surface));
  }
  const bool outside = surface != gtk_native_get_surface(GTK_NATIVE(state.window));
  double x = 0;
  double y = 0;
  gdk_event_get_position(event, &x, &y);
  if (down) {
    // the event names the buttons down before it; a remembered one would stay
    // down when its release went to the desktop (the dialog dragged by its bar)
    constexpr unsigned kOthers =
        GDK_BUTTON2_MASK | GDK_BUTTON3_MASK | GDK_BUTTON4_MASK | GDK_BUTTON5_MASK;
    const bool primary = type == GDK_TOUCH_BEGIN
                             ? gdk_touch_event_get_emulating_pointer(event)
                             : gdk_button_event_get_button(event) == GDK_BUTTON_PRIMARY &&
                                   (gdk_event_get_modifier_state(event) & kOthers) == 0;
    state.click.Active(AppActive(), now);
    state.click.Press(outside, primary, x, y, now);
  } else if (state.click.Release(outside, x, y,
                                 DismissSetting(state.window, "gtk-dnd-drag-threshold"))) {
    if (Allowed(state)) {
      LastClosingClick().Closed(DismissSetting(state.window, "gtk-double-click-time"), now);
    }
    RunDismissal(state);
  }
  return outside;
}

// Takes the repeats of a held Escape before anything in the window gets them.
void TakeEscapeRepeats(GtkWindow* window) {
  GtkEventController* key = gtk_event_controller_key_new();
  gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
  g_signal_connect(key, "key-pressed",
                   G_CALLBACK(+[](GtkEventControllerKey*, guint keyval, guint, GdkModifierType,
                                  gpointer) -> gboolean {
                     return keyval == GDK_KEY_Escape && !Escape().Press(MonotonicMs());
                   }),
                   nullptr);
  g_signal_connect(key, "key-released",
                   G_CALLBACK(+[](GtkEventControllerKey*, guint keyval, guint, GdkModifierType,
                                  gpointer) {
                     if (keyval == GDK_KEY_Escape) Escape().Release();
                   }),
                   nullptr);
  gtk_widget_add_controller(GTK_WIDGET(window), key);  // takes the controller
}

DismissState& ListenForDismissal(GtkWindow* window, Dismissal dismissal) {
  DismissState* state = &DismissStateOf(window);
  state->dismissal = std::move(dismissal);
  g_signal_connect(window, "map", G_CALLBACK(+[](GtkWidget* widget, gpointer data) {
                     static_cast<DismissState*>(data)->click.Shown(
                         AppActive(), DismissSetting(GTK_WINDOW(widget), "gtk-double-click-time"),
                         MonotonicMs());
                   }),
                   state);
  g_signal_connect(window, "notify::is-active",
                   G_CALLBACK(+[](GObject*, GParamSpec*, gpointer data) {
                     static_cast<DismissState*>(data)->click.Active(AppActive(), MonotonicMs());
                   }),
                   state);
  GtkEventController* pointer = gtk_event_controller_legacy_new();
  gtk_event_controller_set_propagation_phase(pointer, GTK_PHASE_CAPTURE);
  g_signal_connect(pointer, "event", G_CALLBACK(OnDialogPointer), state);
  gtk_widget_add_controller(GTK_WIDGET(window), pointer);  // takes the controller
  TakeEscapeRepeats(window);
  return *state;
}

// The draft goes back at the next show, after the dialog's own reset, unless
// the field now opens with something else (a link's text, a saved value).
void KeepDraftOf(Gtk::Window& window, const std::string& name, Gtk::Widget& field,
                 std::function<Glib::ustring()> read,
                 std::function<void(const Glib::ustring&)> write) {
  auto opened = std::make_shared<Glib::ustring>();
  DismissStateOf(window.gobj()).keepDrafts.push_back([name, &field, read, opened] {
    if (field.get_mapped() && read() != *opened) Drafts()[name] = Draft{*opened, read()};
  });
  window.signal_show().connect([name, read, write = std::move(write), opened] {
    *opened = read();
    const auto kept = Drafts().find(name);
    if (kept == Drafts().end()) return;
    const Draft draft = kept->second;
    Drafts().erase(kept);
    if (draft.opened == *opened) write(draft.typed);
  });
}

}  // namespace

void CloseOnDismiss(Gtk::Window& window, Dismissal dismissal) {
  if (!dismissal.close) dismissal.close = [&window] { window.set_visible(false); };
  DismissState& state = ListenForDismissal(window.gobj(), std::move(dismissal));
  // after the focused widget (the bubble phase): an open menu or an input
  // method that composes takes its Escape first
  auto key = Gtk::EventControllerKey::create();
  key->signal_key_pressed().connect(
      [&state](guint keyval, guint, Gdk::ModifierType) -> bool {
        if (keyval != GDK_KEY_Escape) return false;
        if (!state.dismissal.step_back || !state.dismissal.step_back()) RunDismissal(state);
        return true;
      },
      false);
  window.add_controller(key);
}

void CloseOnDismiss(GtkWidget* messageDialog) {
  GtkWindow* window = GTK_WINDOW(messageDialog);
  Dismissal dismissal;
  dismissal.close = [window] { gtk_window_close(window); };
  ListenForDismissal(window, std::move(dismissal));
}

void IgnoreDismissalEcho(Gtk::Window& window) {
  GtkEventController* pointer = gtk_event_controller_legacy_new();
  gtk_event_controller_set_propagation_phase(pointer, GTK_PHASE_CAPTURE);
  g_signal_connect(pointer, "event",
                   G_CALLBACK(+[](GtkEventControllerLegacy*, GdkEvent* event,
                                  gpointer) -> gboolean {
                     const GdkEventType type = gdk_event_get_event_type(event);
                     return (type == GDK_BUTTON_PRESS || type == GDK_TOUCH_BEGIN) &&
                            LastClosingClick().Takes(MonotonicMs());
                   }),
                   nullptr);
  gtk_widget_add_controller(GTK_WIDGET(window.gobj()), pointer);  // takes the controller
  TakeEscapeRepeats(window.gobj());
}

void DismissOnStopSearch(Gtk::SearchEntry& search) {
  search.signal_stop_search().connect([&search] {
    GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(search.gobj()));
    if (root == nullptr || !GTK_IS_WINDOW(root)) return;
    DismissState& state = DismissStateOf(GTK_WINDOW(root));
    if (state.dismissal.close) RunDismissal(state);
  });
}

void KeepDraft(Gtk::Window& window, const std::string& name, Gtk::Entry& field) {
  KeepDraftOf(
      window, name, field, [&field] { return field.get_text(); },
      [&field](const Glib::ustring& text) { field.set_text(text); });
}

void KeepDraft(Gtk::Window& window, const std::string& name, Gtk::TextView& field) {
  KeepDraftOf(
      window, name, field, [&field] { return field.get_buffer()->get_text(); },
      [&field](const Glib::ustring& text) { field.get_buffer()->set_text(text); });
}

void ForgetDrafts() { Drafts().clear(); }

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

