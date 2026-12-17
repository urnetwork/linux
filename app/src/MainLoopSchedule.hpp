// The main loop's timer as a keyed::Schedule (KeyedFlow.hpp): `fire` runs once,
// `delayMs` from now, on the GTK main loop. The flow it arms for guards itself
// against firing after it is gone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <utility>

#include <glibmm/main.h>

#include "KeyedFlow.hpp"

namespace urnw {

inline keyed::Schedule MainLoopSchedule() {
  return [](int delayMs, std::function<void()> fire) {
    Glib::signal_timeout().connect_once(std::move(fire), static_cast<unsigned int>(delayMs));
  };
}

}  // namespace urnw
