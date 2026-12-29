// SPDX-License-Identifier: MPL-2.0
#include "SignInMethodsFeed.hpp"

#include <glib.h>

#include <exception>
#include <utility>

#include "SdkHost.hpp"
#include "Ui.hpp"

namespace urnw {

SignInMethodsFeed::SignInMethodsFeed(SdkHost& host, Draw draw)
    : host_(host), draw_(std::move(draw)) {}

SignInMethodsFeed::~SignInMethodsFeed() { Close(); }

void SignInMethodsFeed::Show() {
  if (controller_) return;
  controller_ = host_.OpenSignInMethods();
  DrawNow();
  if (!controller_) return;
  try {
    // an sdk thread: only posted, and the newest rows are read when it runs
    changes_ = controller_->addSignInMethodsListener(
        [this, closes = closes_, seen = *closes_](std::optional<urnet::SignInMethodsSnapshot>) {
          PostToMain([this, closes, seen] {
            if (*closes == seen) DrawNow();
          });
        });
    controller_->start();
  } catch (const std::exception& e) {
    g_warning("sign-in methods: the server was not asked: %s", e.what());
  }
}

void SignInMethodsFeed::Close() {
  ++*closes_;
  changes_.reset();
  if (!controller_) return;
  try {
    controller_->close();
  } catch (const std::exception& e) {
    g_warning("sign-in methods: the close failed: %s", e.what());
  }
  controller_.reset();
}

void SignInMethodsFeed::DrawNow() {
  if (controller_) {
    try {
      const auto snapshot = controller_->getSnapshot();
      if (snapshot && snapshot->Rows) {
        draw_(sso::RowsOf(*snapshot->Rows));
        return;
      }
    } catch (const std::exception& e) {
      g_warning("sign-in methods: the rows could not be read: %s", e.what());
    }
  }
  // the sdk said nothing: the screen is never without its buttons
  draw_(sso::BuildRows());
}

}  // namespace urnw
