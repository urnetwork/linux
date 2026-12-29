// The single sign-on stack's one button (SsoStack.hpp). Google, Apple,
// Microsoft and X share it on the sign-in screen and in Account's "Add a
// sign-in method" sheet, so the four differ only in their mark and their
// label. It is the SECONDARY pill (.ur-btn .ur-btn-secondary, UrTheme.cpp:
// white, the label black in NeueBit Bold 24, radius 12, at least 48 high, full
// width) with .ur-sso-btn, the provider's mark (BrandIcon) at kSsoMarkPx
// immediately left of the label, and the two centred as one group kSsoMarkGapPx
// apart. Pressed and disabled are the pill's (the 12% press tint, opacity .38);
// a sign-in in flight disables every button of the stack alike. A service that
// the server switched off looks disabled and still takes a press, which says so.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "SsoStack.hpp"

namespace urnw {

inline constexpr int kSsoMarkPx = 18;    // the mark's square, every provider's
inline constexpr int kSsoMarkGapPx = 8;  // between the mark and the label

// One provider's button, "Sign in with <provider>" in the app's language.
Gtk::Button* MakeSsoButton(sso::Provider provider);

// "Sign-in with <provider> is off right now. ...", for the line where the
// screen shows its sign-in errors.
Glib::ustring SsoOffLine(sso::Provider provider);

// Every provider's button, made once in the stack's order (sso::kStackOrder)
// in a vertical box, `spacing` apart. Apply shows exactly the sdk's rows, in
// their order, and hides the rest; no rows hide the box. A press calls on_press
// with the button's provider, or on_off_press where the service is off.
class SsoButtonStack : public Gtk::Box {
 public:
  explicit SsoButtonStack(int spacing = 12);

  // `rows`: the sdk's (SignInMethodsFeed).
  void Apply(const std::vector<sso::Row>& rows);
  // Every button, shown or not (the sign-in screen disables them all while a
  // sign-in is in flight).
  std::vector<Gtk::Button*> Buttons() const;

  std::function<void(sso::Provider provider)> on_press;
  std::function<void(sso::Provider provider)> on_off_press;

 private:
  std::vector<std::pair<sso::Provider, Gtk::Button*>> buttons_;
  std::vector<sso::Row> rows_;
};

}  // namespace urnw
