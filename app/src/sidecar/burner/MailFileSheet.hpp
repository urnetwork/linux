// A file that came with a message (B12): what it is, what is wrong with it, and the two ways
// on. A stranger chose its name, its type and its bytes, so nothing of it opens by itself: it
// goes where the person puts it, or to the program that this system has for it.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "sidecar/KitControls.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
class Host;
}

namespace urnw::sidecar::burner {

// Where the sdk writes a file before it is saved or opened: a folder of this app's own.
std::string MailFileDirectory();
// Removes what an app that stopped left there. Before any message is open.
void ClearMailFiles(Host& host);

class MailFileSheet : public Sheet {
 public:
  struct Ways {
    // Writes the file for this app alone. `then` is told on the main loop.
    std::function<void(std::function<void(std::optional<urnet::SidecarMailFileCopy>)> then)> read;
    std::function<void()> drop;  // and lets that copy go
    // marks the copy that the person saved as one from outside, where the system has such marks
    std::function<void(const std::string& path)> mark;
  };
  MailFileSheet(Gtk::Widget& over, const urnet::SidecarMailFile& file, Ways ways);
  ~MailFileSheet() override;

#ifdef UR_DEVELOPER_SHELL
  void PreviewFailed(const urnet::SidecarMailFileCopy& copy) { NotRead(copy); }
#endif

 private:
  enum class Step { None, Reading, Saved, NotSaved, NotRead, NotOpened };
  void Say(Step step, const std::string& words = {});
  void NotRead(const std::optional<urnet::SidecarMailFileCopy>& copy);
  void Save();
  void SaveTo(const Glib::RefPtr<Gio::File>& target);
  void Open();

  const urnet::SidecarMailFile file_;
  const Ways ways_;
  Step step_ = Step::None;
  bool reading_ = false;  // the sdk is writing it, or the system copies that
  Gtk::Label* said_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* save_ = nullptr;
  Gtk::Button* open_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace urnw::sidecar::burner
