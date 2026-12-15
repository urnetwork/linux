// The daemon's runs, as the window's health poll sees them, for the sdk's
// TunnelStartBackoff (SdkHost::ObserveDaemonRun).
//
// On Linux the app never starts the tunnel again on its own: a start is always
// the user's. What starts again by itself is urnetworkd, which systemd restarts
// after it stops, at the sdk's pace (packaging/urnetworkd.service). The app
// reports each daemon run to the sdk's backoff, the same decision the apple
// and android apps report their tunnel's runs to, so that its Failing says
// when the service keeps stopping as it starts, and the connect page shows the
// vpn_tunnel_keeps_stopping line every app shows.
//
// A run starts, and connects, when a status read reaches the daemon with no
// run open. It stops when a read does not reach it, or when a read reaches it
// on a new control connection: the control client counts a connection per
// completed hello (ControlClient::SessionGeneration), and a new one means the
// daemon that held the old one is gone, which is the restart a poll can miss
// between two reads. The protocol carries no daemon process id, so the
// connection stands in for one.
//
// Pure, and main loop only: SdkHost makes the backoff's calls.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>

namespace urnw::daemon_runs {

// One health poll's read.
struct Reading {
  // the status read reached the daemon
  bool answered = false;
  // the control connection it was read on (ControlClient::SessionGeneration)
  uint64_t sessionGeneration = 0;
};

// What a read reports to the backoff, in order: the open run stopped, then a
// new run started and connected.
struct Step {
  bool stop = false;
  bool start = false;
};

class Tracker {
 public:
  Step Observe(const Reading& reading) {
    Step step;
    if (!reading.answered) {
      step.stop = runOpen_;
      runOpen_ = false;
      return step;
    }
    if (runOpen_ && reading.sessionGeneration == runGeneration_) return step;
    // a new connection over an open run: the daemon that held the old one is
    // gone, and this is another run
    step.stop = runOpen_;
    step.start = true;
    runOpen_ = true;
    runGeneration_ = reading.sessionGeneration;
    return step;
  }

  // Forgets the open run without reporting a stop: the backoff was set aside
  // (a sign-out), and the next read starts a run of its own.
  void Forget() { runOpen_ = false; }

 private:
  bool runOpen_ = false;
  uint64_t runGeneration_ = 0;
};

}  // namespace urnw::daemon_runs
