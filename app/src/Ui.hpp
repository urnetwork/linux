// Shared UI helpers for the pages and their detail sheets: the brand visual
// system (the palette, in both schemes, lives in ThemePalette.hpp), a one-time
// CSS bootstrap for the card/chip/button styles, small widget factories, and
// the entrance animation helper.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include <gtkmm.h>

#include "ThemePalette.hpp"

namespace urnw {

// Post a callback onto the GTK main loop from any thread (SDK callbacks fire
// on background threads; every widget touch must marshal through here).
void PostToMain(std::function<void()> fn);

// Parse "rrggbb" / "#rrggbb" (the SDK GetColorHex format); fallback on failure.
Rgba ParseHexColor(const std::string& hex, const Rgba& fallback);
// "#rrggbb" for pango markup. A palette color is the scheme's in force, and
// the theme host recolors the span at a switch (theme::RemapMarkupColors).
std::string HexForMarkup(const Rgba& color);
// A cairo source in `color` at `alpha` (the color's own alpha dropped): a
// palette color reads as the scheme's in force.
void SetSourceRgba(const Cairo::RefPtr<Cairo::Context>& cr, const Rgba& color, double alpha);
// Lower markdown links ("[text](url)", the form the store's terms lines carry
// in every locale) to pango <a href> markup, escaping everything else.
std::string MarkdownLinksToPango(const std::string& markdown);

// Install the shared CSS (cards, chips, dots, mono values) once per display;
// named for the connect drawer it was first written for.
void EnsureDrawerCss();

// A rounded-12 tinted card (vertical box, .ur-card padding).
Gtk::Box* MakeCard(int spacing = 0);
// A capsule state chip. colorClass: "green" | "gold" | "coral" | "amber" | "muted".
// Highlighted renders solid (inverse text), idle renders tinted.
Gtk::Label* MakeChip(const std::string& text, const std::string& colorClass, bool highlighted);
// Muted caption label, left aligned.
Gtk::Label* MakeCaption(const std::string& text);
// The floating "N new" chip of a live list (.ur-newchip): an up arrow and
// `label`, which the list fills. It goes at the top center of an overlay over
// the list, hidden until the list shows it.
Gtk::Button* MakeNewChip(Gtk::Label*& label);

void RemoveAllChildren(Gtk::Box& box);
void SetPointerCursor(Gtk::Widget& widget);
// Click-to-copy text as a real button: `label`, styled by the caller, inside
// a button with the platform's chrome off (.ur-copy-text), so the text is in
// the tab order, Enter or Space copies it and a screen reader hears a button
// named by the text and described by `hint` ("Copy to Clipboard"), which is
// also its tooltip. A label alone could only be clicked.
Gtk::Button* MakeCopyTextButton(Gtk::Label& label, const Glib::ustring& hint,
                                std::function<void()> copy);
// Pop a toast on the nearest enclosing AdwToastOverlay (MainWindow wraps its
// page stack in one; the detail sheets carry their own). No-op without one.
void ShowToast(Gtk::Widget& context, const std::string& message);

// One surface's toasts, one at a time: Show dismisses the toast this slot
// showed last before popping the next on the nearest AdwToastOverlay, so a
// run of presses reads its latest confirmation rather than a queue of stale
// ones. With a button label the toast carries that button (an Undo), and
// onButton runs at most once, on the GTK thread, when it is pressed. The
// toast belongs to the overlay; the slot only remembers it weakly.
class ToastSlot {
 public:
  ToastSlot() = default;
  ~ToastSlot();
  ToastSlot(const ToastSlot&) = delete;
  ToastSlot& operator=(const ToastSlot&) = delete;

  void Show(Gtk::Widget& context, const std::string& message,
            const std::string& buttonLabel = {}, std::function<void()> onButton = {});
  void Dismiss();

 private:
  void Forget();
  void* toast_ = nullptr;  // the AdwToast shown last, cleared when it is finalized
};
// How a dialog closes when it is dismissed, by Escape or by a click outside
// it (mmm/DESIGNSTYLE.md "Dialogs close with a click outside or Escape").
struct Dismissal {
  // what its Cancel, Close or x runs; hides the window when unset
  std::function<void()> close;
  // whether it may close now; always, when unset. Only a secret shown once, an
  // open card page or a request whose answer only the dialog shows says no,
  // and the visible button stays the way out.
  std::function<bool()> allowed;
  // a step back inside the dialog that Escape takes before it closes; a click
  // outside closes it at once
  std::function<bool()> step_back;
};
// Closes the dialog on Escape and on a click outside it. Every dialog calls it
// once, before it shows (DialogDismissWiringTest finds one that doesn't).
void CloseOnDismiss(Gtk::Window& window, Dismissal dismissal = {});
// The same for an AdwMessageDialog: libadwaita brings its Escape, and the click
// gives the same close response.
void CloseOnDismiss(GtkWidget* messageDialog);
// The second half of a double click, and the repeats of a held Escape, that
// closed a dialog do nothing in `window`. The main window calls it once: it lies
// under every dialog, and the dialogs do the same among themselves.
void IgnoreDismissalEcho(Gtk::Window& window);
// A search field keeps Escape for itself (stop-search): it dismisses the dialog
// the field is in.
void DismissOnStopSearch(Gtk::SearchEntry& search);
// Keeps what the user typed into `field` when the dialog is dismissed with the
// field on screen, and puts it back when the dialog opens again in this session
// as it opened then. Never for a password, a code, a key or card data.
void KeepDraft(Gtk::Window& window, const std::string& name, Gtk::Entry& field);
void KeepDraft(Gtk::Window& window, const std::string& name, Gtk::TextView& field);
// The account signed out: its drafts go with it.
void ForgetDrafts();

// Entrance animation: fade the widget in (and slide it up by slideOffset px
// when nonzero) with a ~300ms cubic ease-out, starting after delayMs. The
// widget is hidden (opacity 0) immediately so staggered runs read as a
// sequence. Frame-clock driven; safe against widget destruction.
void AnimateEntrance(Gtk::Widget& widget, unsigned delayMs = 0, int slideOffset = 0,
                     unsigned durationMs = 300);

}  // namespace urnw
