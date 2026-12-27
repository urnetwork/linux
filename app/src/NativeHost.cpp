// SPDX-License-Identifier: MPL-2.0
#include "NativeHost.hpp"

#include <string>
#include <vector>

#include "ExternalLaunch.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::native_host {

std::optional<int> RunIfStarted(int argc, char** argv) {
  if (argc < 2) return std::nullopt;
  const std::vector<std::string> arguments(argv + 1, argv + argc);
  if (!urnet::isSidecarNativeHost(arguments)) return std::nullopt;
  return static_cast<int>(
      urnet::runSidecarNativeHost(arguments, [] { return ext_launch::StartAppFromBrowser(); }));
}

}  // namespace urnw::native_host
