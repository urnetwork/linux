// Whether this computer has a network at all, for a page whose controller waits for one:
// without it the page says so, and goes on by itself. That the server can be reached is the
// controller's to find out. GTK main loop only, but for what reader() gives.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <utility>

#include <giomm.h>

namespace urnw::sidecar {

class NetworkWatch {
 public:
  // `changed` hears each change, and whether there is none now.
  explicit NetworkWatch(std::function<void(bool none)> changed)
      : none_(std::make_shared<std::atomic<bool>>(!monitor_->get_network_available())) {
    changes_ = monitor_->signal_network_changed().connect(
        [none = none_, changed = std::move(changed)](bool available) {
          // told again with each address and route
          if (none->exchange(!available) == available) changed(!available);
        });
  }
  ~NetworkWatch() { changes_.disconnect(); }

  NetworkWatch(const NetworkWatch&) = delete;
  NetworkWatch& operator=(const NetworkWatch&) = delete;

  // Whether there is none, on any thread: for what a controller is told as it starts.
  std::function<bool()> reader() const {
    return [none = none_] { return none->load(); };
  }

 private:
  const Glib::RefPtr<Gio::NetworkMonitor> monitor_ = Gio::NetworkMonitor::get_default();
  const std::shared_ptr<std::atomic<bool>> none_;
  sigc::connection changes_;
};

}  // namespace urnw::sidecar
