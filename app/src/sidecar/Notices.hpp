// The desktop notifications of the sidecar's areas. A click opens the page one is
// about. They go with the sign-in they were posted in, and stay when the app ends.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>

#include <glibmm/ustring.h>

#include "sidecar/Navigation.hpp"

namespace urnw::sidecar {

class Host;

class Notices {
 public:
  explicit Notices(const Host& host);
  ~Notices();

  Notices(const Notices&) = delete;
  Notices& operator=(const Notices&) = delete;

  // In place of the one with this id. False where there is no desktop to tell: what is
  // told once has not been told then. A locked screen shows these words too.
  bool Post(const std::string& id, const Glib::ustring& title, const Glib::ustring& body,
            Section section, const Route& route);
  void Withdraw(const std::string& id);

 private:
  const Host& host_;
  const std::optional<uint64_t> signIn_;
  std::set<std::string> posted_;
};

}  // namespace urnw::sidecar
