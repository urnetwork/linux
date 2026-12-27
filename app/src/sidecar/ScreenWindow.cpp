// SPDX-License-Identifier: MPL-2.0
#include "sidecar/ScreenWindow.hpp"

#include <algorithm>
#include <utility>

#include "Ui.hpp"
#include "UrTheme.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Screen.hpp"

namespace urnw::sidecar {
namespace {

// the first introduction's, which it covers
constexpr int kWidth = 560;
constexpr int kHeight = 800;

}  // namespace

ScreenWindow::ScreenWindow(Gtk::Window& over, Host& host, Areas areas, const Glib::ustring& title,
                           Route first, Leave leave)
    : host_(host), notices_(host), areas_(std::move(areas)), leave_(std::move(leave)) {
  EnsureBrandCss();
  EnsureKitCss();
  set_title(title);
  set_transient_for(over);
  set_modal(true);
  set_default_size(kWidth, kHeight);
  set_hide_on_close(true);

  stack_.set_hhomogeneous(false);
  stack_.set_vhomogeneous(false);
  stack_.set_vexpand(true);
  set_child(stack_);

  auto keys = Gtk::EventControllerKey::create();
  keys->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType state) {
        const bool alt = (state & Gdk::ModifierType::ALT_MASK) == Gdk::ModifierType::ALT_MASK;
        if (key != GDK_KEY_Escape && !(alt && key == GDK_KEY_Left)) return false;
        GoBack();
        return true;
      },
      false);
  add_controller(keys);
  auto mouse = Gtk::GestureClick::create();
  mouse->set_button(8);  // the mouse's back button
  mouse->signal_pressed().connect([this](int, double, double) { GoBack(); });
  add_controller(mouse);

  Open(first);
}

ScreenWindow::~ScreenWindow() {
  dropping_.disconnect();
  // the screens before what they share
  while (Gtk::Widget* screen = stack_.get_first_child()) stack_.remove(*screen);
  screens_.clear();
}

ScreenContext ScreenWindow::ContextFor(const Route& route) {
  const std::weak_ptr<bool> alive = alive_;
  return {host_, notices_, route,
          [this, alive, leave = leave_](Route next) {
            if (alive.expired()) {
              leave(Section::Account, {std::move(next)});
            } else {
              Open(next);
            }
          },
          [this, alive, leave = leave_](Section section, std::vector<Route> routes) {
            if (alive.expired()) {
              leave(section, std::move(routes));
            } else {
              Follow(section, std::move(routes));
            }
          },
          [this, alive] {
            if (!alive.expired()) GoBack();
          },
          [this, alive](Route next, const std::string&) {
            if (!alive.expired()) Open(next);
          }};
}

void ScreenWindow::Open(const Route& route) {
  if (IsAppPage(route.screen)) {
    leave_(Section::Account, {route});
    return;
  }
  const Areas::Factory* make = areas_.Find(route.screen);
  if (!make) return;
  Screen* screen = (*make)(ContextFor(route));
  screen->SetCanGoBack(true);
  stack_.add(*screen);
  stack_.set_visible_child(*screen);
  screens_.push_back(screen);
  routes_.push_back(route);
}

void ScreenWindow::Follow(Section section, std::vector<Route> routes) {
  if (routes.empty()) routes.push_back({InfoOf(section).first});
  const bool here = std::all_of(routes.begin(), routes.end(), [this](const Route& route) {
    return !IsAppPage(route.screen) && areas_.Find(route.screen);
  });
  if (!here) {
    leave_(section, std::move(routes));
    return;
  }
  for (const Route& route : routes) Open(route);
}

void ScreenWindow::GoBack() {
  if (!screens_.empty() && screens_.back()->GoBack()) return;
  if (screens_.size() <= 1) {
    close();
    return;
  }
  closed_.push_back(screens_.back());
  screens_.pop_back();
  routes_.pop_back();
  stack_.set_visible_child(*screens_.back());
  if (dropping_.connected()) return;
  dropping_ = Glib::signal_idle().connect([this] {
    for (Screen* screen : std::exchange(closed_, {})) stack_.remove(*screen);
    return false;
  });
}

}  // namespace urnw::sidecar
