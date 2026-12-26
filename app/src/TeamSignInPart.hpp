// The Team's part of a sign-in page (TeamSignIn.hpp): under the page's own way on, the
// button where the address has a Team's sign-in; over its fields, once the provider
// confirmed the person's work account, which sign-in is asked for now, and why.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>

#include <gtkmm.h>

#include "TeamSignIn.hpp"

namespace urnw {

class TeamSignInPart : public Gtk::Box {
 public:
  enum class Place { Over, Under };
  explicit TeamSignInPart(Place place);

  std::function<void()> onOpen;
  std::function<void()> onCancel;

  // Hidden while there is nothing of it on this page.
  void Show(const std::optional<team_sign_in::Shown>& now);

 private:
  const Place place_;
  Gtk::Label title_;
  Gtk::Label text_;
  Gtk::Button* open_ = nullptr;
  Gtk::Spinner busy_;
  Gtk::Label error_;
  Gtk::Button* cancel_ = nullptr;
};

}  // namespace urnw
