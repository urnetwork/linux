// The page of a repository's rules for folders: who can change files in which of them.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "sidecar/Navigation.hpp"

namespace urnw::sidecar::storage {

inline constexpr const char* kRepositoryFolders = "repository_folders";

// A key has no line break, and the name comes after the first.
inline Route FoldersRoute(const std::string& key, const std::string& name) {
  return Route{kRepositoryFolders, key + "\n" + name};
}

}  // namespace urnw::sidecar::storage
