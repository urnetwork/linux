// Tells when a page comes into sight and when it left it, for the controllers behind it.
//
// A window that changes its form takes the page out of one place and puts it into
// another, which unmaps and maps it. That is no leave and isn't told as one: a
// controller's stop clears what it shows only once, a key say. A page whose window is
// covered, minimised or without the focus stays mapped, and goes on. One whose window was
// closed has left.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <utility>

#include <gtkmm.h>

namespace urnw::sidecar {

class InSight {
 public:
  // `tell` may be told again that it is in sight, and never of a leave before the main
  // loop went round once.
  InSight(Gtk::Widget& page, std::function<void(bool)> tell) : page_(page), tell_(std::move(tell)) {
    mapped_ = page_.signal_map().connect([this] {
      leaves_.disconnect();
      tell_(true);
    });
    unmapped_ = page_.signal_unmap().connect([this] {
      leaves_.disconnect();
      leaves_ = Glib::signal_idle().connect([this] {
        if (!page_.get_mapped()) tell_(false);
        return false;
      });
    });
  }
  ~InSight() {
    for (sigc::connection* connection : {&mapped_, &unmapped_, &leaves_}) connection->disconnect();
  }

  InSight(const InSight&) = delete;
  InSight& operator=(const InSight&) = delete;

 private:
  Gtk::Widget& page_;
  const std::function<void(bool)> tell_;
  sigc::connection mapped_;
  sigc::connection unmapped_;
  sigc::connection leaves_;
};

}  // namespace urnw::sidecar
