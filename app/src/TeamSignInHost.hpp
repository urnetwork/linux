// The sdk's side of signing in through a Team (TeamSignIn.hpp): its controller, the private
// file that waits for the browser's return, and the words.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>

#include "TeamSignIn.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::team_sign_in {

// Null where the sdk gives none.
std::unique_ptr<Calls> OpenCalls(const urnet::Api& api);

// A file of its own in the app's folder, for this person alone (0600), there only while the
// browser or the link waits.
std::unique_ptr<Store> MakeStore();

// The Team takes its provider's sign-in alone: what the person's own way answers then.
std::string RequiredText();
// "" where there is nothing to say.
std::string ErrorWords(const std::string& errorId);

}  // namespace urnw::team_sign_in
