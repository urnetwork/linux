// The single sign-on buttons of the login screen, as the server has them now
// (sdk SignInMethodsViewController).
//
// Show draws at once, from the last answer this device keeps or else every
// provider this build runs, and has the sdk ask the server once, in the
// background. Only the showing screen asks: an app that is signed in asks
// nothing. While the screen shows no button moves, comes or goes; one that the
// server switched off is greyed in its place.
//
// Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <urnetwork_sdk.hpp>

#include "SsoStack.hpp"

namespace urnw {

class SdkHost;

class SignInMethodsFeed {
 public:
  // Draws the rows, on the main loop: within Show, then after each change.
  using Draw = std::function<void(const std::vector<sso::Row>& rows)>;

  SignInMethodsFeed(SdkHost& host, Draw draw);
  ~SignInMethodsFeed();
  SignInMethodsFeed(const SignInMethodsFeed&) = delete;
  SignInMethodsFeed& operator=(const SignInMethodsFeed&) = delete;

  // The screen shows. Nothing when it did already.
  void Show();
  // The screen goes, or the network space it was opened on.
  void Close();

 private:
  void DrawNow();

  SdkHost& host_;
  Draw draw_;
  // one more for each close: a change posted before it draws nothing
  std::shared_ptr<uint64_t> closes_ = std::make_shared<uint64_t>(0);
  std::optional<urnet::SignInMethodsViewController> controller_;
  std::optional<urnet::Sub> changes_;
};

}  // namespace urnw
