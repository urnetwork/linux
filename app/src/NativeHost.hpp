// This app's program as a browser's native host: on a computer with the app and no ur, it is
// what the browser starts for URnetwork's extension (DESIGN.md §18.8). main() asks this
// first, before a window, a log, the single instance or a link.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>

namespace urnw::native_host {

// Serves the browser until its stream ends and answers the process's exit code. Nothing for
// a program that no browser started, which goes on as the app.
std::optional<int> RunIfStarted(int argc, char** argv);

}  // namespace urnw::native_host
