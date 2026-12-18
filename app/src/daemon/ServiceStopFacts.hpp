// The facts of a stop of the daemon, read at its SIGTERM (ServiceStop.hpp):
// the update marker, and for this unit under systemd, systemd's state,
// logind's and the unit's job, on the system bus.
//
// Synchronous: each read on the bus waits for its answer, at most the
// settings' query_timeout_millis. main.cpp's OnTerminate calls it once, after
// the control socket stops serving and before the tunnel's teardown, while
// systemd's job for the stop is still in force. A read that fails leaves its
// fact at the value that keeps the floor.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "daemon/ServiceStop.hpp"

namespace urnw::servicestop {

StopFacts ReadStopFacts(const ServiceStopSettings& settings);

}  // namespace urnw::servicestop
