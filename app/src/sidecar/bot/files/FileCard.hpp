// A file as its search found it (T43): its name, why it was found, where it is and who
// changed it, and its first lines once the person asked for them. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// "Changed 14:02 by build-helper on laptop", with what is known of it.
std::string FileChangedWords(const urnet::FileEditorCard& card);
std::string FileChangedWords(const urnet::FileEditorFile& file);
std::string FileChangedWords(const urnet::FileEditorConflict& conflict);

class FileCard : public Gtk::Box {
 public:
  struct Acts {
    std::function<void()> open;
    std::function<void(const std::string& messageId)> openMail;
    // its first lines show now, or no longer; without it they stand as `shown` says, and a
    // press on the card opens the file, as in an answer
    std::function<void(bool shown)> onShown;
  };
  // `reads`: the contents are still looked in, so its lines are still to come. A press on
  // the card shows them, and one on those opens the file; a file with none opens at once.
  FileCard(const urnet::FileEditorCard& card, bool reads, bool shown, const Acts& acts);
};

}  // namespace urnw::sidecar::bot
