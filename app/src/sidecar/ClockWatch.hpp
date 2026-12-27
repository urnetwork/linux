// How far this computer's clock is off, as the sidecar measures it from the answers it gets
// (Sidecar.DeviceClock): writes are refused on a wrong clock, and who reads that the network
// can't be reached looks for the fault there. Reading it costs no request. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>

#include <sigc++/sigc++.h>

#include "sidecar/Host.hpp"

namespace urnw::sidecar {

class ClockWatch {
 public:
  // `changed` hears by how much it is ahead, below 0 behind, and 0 once it is right.
  ClockWatch(Host& host, std::function<void(int64_t aheadMillis)> changed);
  ~ClockWatch();

  ClockWatch(const ClockWatch&) = delete;
  ClockWatch& operator=(const ClockWatch&) = delete;

  // Whether the window is in sight: nothing is read otherwise.
  void SetShown(bool shown);

 private:
  void Read();
  void Heard(int64_t aheadMillis);

  Host& host_;
  const std::function<void(int64_t)> changed_;
  int64_t ahead_ = 0;
  sigc::connection attached_;
  sigc::connection timer_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace urnw::sidecar
