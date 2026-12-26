// The git repositories at the end of Storage (D-UI-145, owner decision 1176): each with the
// address that git clones, and a new one, which only the person makes. Making one goes on
// when its sheet or the page closes, and what came of it is said here then.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

// One of them, on its own page as in the list. Its name may be somebody else's words.
std::string RepositoryName(const urnet::SidecarStorageRepository& repository);
std::string RepositoryFacts(const urnet::SidecarStorageRepository& repository);
void DrawRepositoryAddress(Row& row, const urnet::SidecarStorageRepository& repository);

class Repositories {
 public:
  using State = urnet::SidecarStorageRepositories;
  struct Acts {
    // Makes one, or finishes the one of that name which this device began.
    std::function<void(const std::string& name, bool forTeam)> make;
    std::function<void()> dismiss;  // the last answer was seen
    std::function<void()> retry;
    std::function<void(const std::string& key)> open;  // the page of one that is finished
  };
  // At the end of `into`; its sheet stands over `over`.
  Repositories(Gtk::Widget& over, Column& into, Acts acts);
  ~Repositories();

  // Hidden for null, and where this device has no repositories at all.
  void Show(const State* state);

#ifdef UR_DEVELOPER_SHELL
  // The sheet as it is after `name` was asked for, or before that for "".
  void ShowNewSample(const State& state, const std::string& name);
#endif

 private:
  class NewSheet;

  void DrawRow(Row& row, const urnet::SidecarStorageRepository& repository);
  void OpenNew();

  Gtk::Widget& over_;
  const Acts acts_;
  Gtk::Label* title_ = nullptr;
  MessageCard answer_;
  HeadRead read_;
  KeyedGroup rows_;
  Gtk::Button* new_ = nullptr;
  std::unique_ptr<State> shown_;
  std::unique_ptr<NewSheet> sheet_;
};

}  // namespace urnw::sidecar::storage
