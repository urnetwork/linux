// The theme host: the one writer of the scheme in force (ThemePalette.hpp).
//
// It asks libadwaita's style manager for the Appearance setting (force dark,
// force light, or follow the desktop, whose color scheme the style manager
// reads from the XDG settings portal and follows live), and takes the
// style manager's `dark` as the app's scheme, so Adwaita's own widgets
// (dialogs, popovers, menus, entries) and the app's stylesheets always agree.
//
// On a change of scheme it renders every themed stylesheet again, recolors the
// palette colors of the pango spans already on screen in every window
// (theme::RemapMarkupColors: a span's color is written once, when its markup
// is set), queues a redraw of every widget, whose drawings read the palette
// as they draw, and then tells OnSchemeChanged's listeners, for a widget that
// keeps a color it cannot read at draw time.
//
// The tray's menu is drawn by the desktop's tray host in the desktop's own
// theme; the app hands it only words.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <sigc++/sigc++.h>

#include "ThemePalette.hpp"

namespace urnw::theme {

// Follow the style manager from now on, and ask it for `appearance`. Call
// once, after adw_init and before the first widget or stylesheet.
void Start(Appearance appearance);

// The Appearance setting changed: ask the style manager for it. The scheme
// follows when its `dark` changes: at once for Dark and Light, and for Auto
// now and at every later change of the desktop's color scheme.
void ApplyAppearance(Appearance appearance);

// A themed stylesheet on the default display at `priority`: rendered for the
// scheme in force now and again at every change. `stylesheet` is a template
// (theme::RenderCss) that outlives the app: a string literal.
void AddStylesheet(const char* stylesheet, int priority);

// `changed` runs after every change of scheme, once the stylesheets are
// rendered again and the spans recolored.
sigc::connection OnSchemeChanged(sigc::slot<void()> changed);

}  // namespace urnw::theme
