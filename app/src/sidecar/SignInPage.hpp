// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <utility>

#include "I18n.hpp"
#include "sidecar/Page.hpp"

namespace urnw::sidecar {

// A sign-in whose page the person's own browser has. Nobody can tell that its window was
// closed, so the page here says that it waits, and opens the same page again.
inline std::string SignInPageText() {
  return T_("sign_in_finish_in_browser", "Finish signing in in your browser.");
}
inline Action OpenSignInPageAgain(std::function<void()> again) {
  return {T_("sign_in_open_page_again", "Open the page again"), std::move(again)};
}
inline std::string SignInReplacedText() {
  return T_("sign_in_replaced", "You started another sign-in, so this one ended.");
}

}  // namespace urnw::sidecar
