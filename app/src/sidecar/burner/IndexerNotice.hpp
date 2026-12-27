// What every member is told of a rented computer that receives the network's mail: that there
// is one, who could read the mail there, who set it up and from when it receives. On Burner's
// home until the person said Got it, and always first on the indexer's own page. Nothing here
// calls that computer checked or secure: its company proves neither. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

// Who can read the mail of such a computer (SidecarMailReaders*), in the tone and with the
// sign of a warning, whole and in the page's own size. Null for nobody that is known of.
Gtk::Widget* MakeReadersWarning(const std::string& readers);
// The same words alone, "" for nobody.
std::string ReadersText(const std::string& readers);

class IndexerNotice : public Group {
 public:
  using Notice = urnet::SidecarMailIndexerNotice;
  // Burner's home: `open` for a press on the card, `gotIt` with the notice's key. Without
  // them it is the indexer's own page, which also says when it answered.
  struct Acts {
    std::function<void()> open;
    std::function<void(const std::string& key)> gotIt;
  };
  explicit IndexerNotice(Acts acts = {});
  // Hidden for none. `shared`: this person lets it search the mail they already have.
  void Show(const std::optional<Notice>& notice, bool shared = false);

 private:
  const Acts acts_;
  Row title_;
  Gtk::Box body_{Gtk::Orientation::VERTICAL, 8};
  Drawn<std::string> drawn_;
};

}  // namespace urnw::sidecar::burner
