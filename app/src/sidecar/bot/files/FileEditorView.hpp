// The sdk's file editor as ControllerHolder.hpp holds a controller: its state with each
// change, and the text only where it isn't what the person typed.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "sidecar/bot/files/DocumentView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

struct FileShown {
  int64_t version = 0;
  urnet::FileEditorView view;
  // null where the person's own text goes on
  std::shared_ptr<const urnet::FileEditorText> text;
};

class FileEditor {
 public:
  using Controller = urnet::FileEditorViewController;

  FileEditor() = default;
  // `first` runs once it has started: which file, or what to look for.
  FileEditor(Controller controller, std::function<void(const Controller&)> first)
      : controller_(std::move(controller)), first_(std::move(first)) {}

  explicit operator bool() const { return static_cast<bool>(controller_); }
  const Controller& sdk() const { return controller_; }

  auto addListener(std::function<void()> changed) const {
    return controller_.addListener(std::move(changed));
  }
  void start() const {
    held_->started = true;
    controller_.start();
    // before a file is opened: copies for other apps are made there
    if (!held_->asked) {
      const std::string folder = ElsewhereFolder();
      if (!folder.empty()) controller_.setElsewhereFolder(folder);
    }
    if (!std::exchange(held_->asked, true) && first_) first_(controller_);
  }
  void stop() const {
    held_->started = false;
    controller_.stop();
  }
  void close() const { controller_.close(); }

  std::optional<FileShown> getSnapshotSince(int64_t version) const {
    // a stopped one says that no file is open, and goes on from where it was
    if (!held_->started) return std::nullopt;
    auto view = controller_.getView();
    if (!view || view->version <= version) return std::nullopt;
    FileShown shown;
    shown.version = view->version;
    shown.view = *std::move(view);
    if (!shown.view.file) {
      held_->revision = -1;
    } else if (shown.view.text_revision != held_->revision) {
      if (auto text = controller_.getText()) {
        held_->revision = text->revision;
        shown.text = std::make_shared<const urnet::FileEditorText>(*std::move(text));
      }
    }
    return shown;
  }

 private:
  // the holder's worker alone uses it
  struct Held {
    bool started = false;
    bool asked = false;
    int64_t revision = -1;
  };
  Controller controller_;
  std::function<void(const Controller&)> first_;
  std::shared_ptr<Held> held_ = std::make_shared<Held>();
};

}  // namespace urnw::sidecar::bot
