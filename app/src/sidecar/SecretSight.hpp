// Whether what a page shows of a secret can be seen: the page is on screen, and so is its
// window. A window that is minimised, on another workspace or behind the computer's lock
// isn't, where the desktop says so. Unlike InSight this one is told at once. GTK main loop
// only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <utility>

#include <gtkmm.h>

namespace urnw::sidecar {

class SecretSight {
 public:
  SecretSight(Gtk::Widget& page, std::function<void(bool seen)> tell)
      : page_(page), tell_(std::move(tell)) {
    mapped_ = page_.signal_map().connect([this] { Follow(true); });
    unmapped_ = page_.signal_unmap().connect([this] { Follow(false); });
  }
  ~SecretSight() {
    mapped_.disconnect();
    unmapped_.disconnect();
    LetGo();
  }

  SecretSight(const SecretSight&) = delete;
  SecretSight& operator=(const SecretSight&) = delete;

  bool isSeen() const { return seen_; }

 private:
  void Follow(bool mapped) {
    LetGo();
    if (mapped) {
      GtkRoot* root = gtk_widget_get_root(page_.gobj());
      if (GTK_IS_WINDOW(root)) g_set_weak_pointer(&window_, GTK_WINDOW(root));
    }
#if GTK_CHECK_VERSION(4, 12, 0)
    if (window_) {
      suspends_ = g_signal_connect(window_, "notify::suspended",
                                   G_CALLBACK(+[](GObject*, GParamSpec*, gpointer data) {
                                     static_cast<SecretSight*>(data)->Tell(true);
                                   }),
                                   this);
    }
#endif
    Tell(mapped);
  }

  void Tell(bool mapped) {
    bool seen = mapped;
#if GTK_CHECK_VERSION(4, 12, 0)
    seen = seen && !(window_ && gtk_window_is_suspended(window_));
#endif
    if (seen == seen_) return;
    seen_ = seen;
    tell_(seen);
  }

  void LetGo() {
    if (window_ && suspends_) g_signal_handler_disconnect(window_, suspends_);
    suspends_ = 0;
    g_clear_weak_pointer(&window_);
  }

  Gtk::Widget& page_;
  const std::function<void(bool)> tell_;
  bool seen_ = false;
  GtkWindow* window_ = nullptr;  // held weakly
  gulong suspends_ = 0;
  sigc::connection mapped_;
  sigc::connection unmapped_;
};

}  // namespace urnw::sidecar
