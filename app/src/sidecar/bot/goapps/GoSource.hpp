// Which files a Go app is built from (T44, T73). Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::sidecar::bot {

// A file whose editor offers the build of its folder: any Go source, and the go.mod.
inline bool IsGoSource(const std::string& path) {
  const std::string name = path.substr(path.rfind('/') + 1);
  constexpr const char* kEnd = ".go";
  return name == "go.mod" || (name.size() > 3 && name.compare(name.size() - 3, 3, kEnd) == 0);
}

}  // namespace urnw::sidecar::bot
