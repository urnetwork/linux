// A file that the app hands to another program of the person's, such as an event for their
// calendar. It stands in a folder of the app's own that nobody else can read, one file for
// each `kind`: the next one takes the place of the last, since when the other program is done
// with it nobody says.
//
// Free of GTK. Off or on the main loop: a file here is a few KB.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::sidecar {

// The path of the file with `content`, which only this user can read, or "" where it
// couldn't be written. `name` is what the other program shows; anything of it that would
// lead out of the folder is taken off.
std::string HandedFile(const std::string& kind, const std::string& name,
                       const std::string& content);

}  // namespace urnw::sidecar
