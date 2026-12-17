// The GUI's half of its exemption from the tunnel (GuiExemption.hpp has the
// design and the daemon's half).
//
//   1. EnterOwnScope, first thing on the primary instance's startup and before
//      the SDK opens a socket: asks the user's systemd manager (session bus,
//      org.freedesktop.systemd1 StartTransientUnit) for a scope named by this
//      pid, urnetwork-gui-<pid>.scope in urnetwork.slice, holding this process,
//      and waits until /proc/self/cgroup says it is there. Sockets keep the
//      cgroup they were born in, so the move has to come before the SDK's.
//      A Flatpak keeps the scope flatpak made (its bus does not reach
//      systemd); a process already in its own scope (an in-place update
//      re-executes with the same pid) stays.
//   2. ExemptionHolder: a control session of its own that asks urnetworkd for
//      exempt_gui right after its hello and stays open, because the daemon
//      keeps the exemption exactly as long as the session that asked. Started
//      before the SDK and waited for briefly (kFirstAnswerWaitMillis), so in
//      the ordinary case the program is attached before the first API socket;
//      then re-checked every kCheckSeconds: a daemon restart or a dropped
//      session reconnects and asks again; a refusal is asked again at most
//      every kRefusedRetrySeconds (another uid owned the tunnel, an older
//      daemon).
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace urnw::gui_scope {

enum class ScopeResult {
  Entered,       // moved into urnetwork-gui-<pid>.scope
  AlreadyThere,  // the same pid's scope (re-executed in place)
  Flatpak,       // flatpak's own app scope stands in
  NoCgroupV2,    // no unified hierarchy: nothing to mark
  NoManager,     // no user manager on the session bus, or it refused
  Timeout,       // asked, but the move did not show in time
};

const char* ToString(ScopeResult r);

// Blocks for at most kScopeWaitMillis. Logs its outcome.
inline constexpr int kScopeWaitMillis = 2000;
ScopeResult EnterOwnScope();

// The exemption's control session (see above). Start() returns at once;
// WaitForFirstAnswer() waits up to `millis` for the first exempt_gui answer.
class ExemptionHolder {
 public:
  static constexpr int kFirstAnswerWaitMillis = 1500;
  static constexpr int kCheckSeconds = 5;
  static constexpr int kRefusedRetrySeconds = 60;

  ExemptionHolder();
  ~ExemptionHolder();
  ExemptionHolder(const ExemptionHolder&) = delete;
  ExemptionHolder& operator=(const ExemptionHolder&) = delete;

  // sdkVersion: urnet::version(), exact-match checked at hello as every
  // control session's.
  void Start(const std::string& sdkVersion);
  void WaitForFirstAnswer(int millis);
  bool Exempt() const;

 private:
  struct State;
  std::shared_ptr<State> state_;
};

}  // namespace urnw::gui_scope
