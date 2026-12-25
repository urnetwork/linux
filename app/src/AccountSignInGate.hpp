// A page of the account behind its sign-in (AccountSignIn.hpp): while the app has none, a card
// says why and leads to it, in the page's place. The page is the same widget either way.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <gtkmm.h>

namespace urnw {

class AccountSignInGate : public Gtk::Stack {
 public:
  // `signOut` is offered on the card too, where the page behind it is the one that has it.
  AccountSignInGate(Gtk::Widget& page, std::function<void()> signIn,
                    std::function<void()> signOut = {});

  void SetNeeded(bool needed);

 private:
  Gtk::Widget& page_;
  Gtk::Box card_{Gtk::Orientation::VERTICAL, 12};
};

}  // namespace urnw
