// A file's name, why it was found, where it is and its first lines, as one button (T43).
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <cstdint>
#include <functional>
#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// "Changed 14:02 by build-helper", with what is known of it.
std::string FileChangedWords(const std::string& writer, int64_t atMillis);

class FileCard : public Gtk::Button {
 public:
  FileCard(const urnet::FileEditorCard& card, std::function<void()> open);
};

}  // namespace urnw::sidecar::bot
