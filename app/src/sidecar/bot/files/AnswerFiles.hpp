// The files that the answers of a session name (T43), for the rows of its transcript:
// asked of the sdk once for a text, off the main loop. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/ControllerHolder.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// The editor's controller as something that only answers. It shows no file itself, so it
// is never started.
class FileNames {
 public:
  using Controller = urnet::FileEditorViewController;
  struct Snapshot {
    int64_t version = 0;
  };

  FileNames() = default;
  explicit FileNames(Controller controller) : controller_(std::move(controller)) {}

  explicit operator bool() const { return static_cast<bool>(controller_); }
  const Controller& sdk() const { return controller_; }
  auto addListener(std::function<void()> changed) const {
    return controller_.addListener(std::move(changed));
  }
  void start() const {}
  void stop() const {}
  void close() const { controller_.close(); }
  // once, as another person's may have opened
  std::optional<Snapshot> getSnapshotSince(int64_t version) const {
    return version < 1 ? std::optional(Snapshot{1}) : std::nullopt;
  }

 private:
  Controller controller_;
};

class AnswerFiles {
 public:
  using Holder = ControllerHolder<FileNames, FileNames::Snapshot>;
  using Files = std::vector<urnet::FileEditorNamed>;

  explicit AnswerFiles(Loops loops) : loops_(std::move(loops)) {}

  void SetHolder(Holder* holder) { holder_ = holder; }
  // Another sign-in, or another session: what was read is not of it.
  void Clear() {
    *serial_ += 1;
    read_.clear();
    order_.clear();
    asked_.clear();
  }

  // Null until they are read, which `came` tells.
  const Files* Of(const std::string& text, const std::string& agent, std::function<void()> came) {
    if (const auto held = read_.find(text); held != read_.end()) return &held->second;
    if (!holder_ || agent.empty() || text.empty()) return nullptr;
    auto& waiting = asked_[text];
    waiting.push_back(std::move(came));
    if (waiting.size() > 1) return nullptr;
    holder_->Act([this, text, agent, main = loops_.main, serial = *serial_,
                  now = std::weak_ptr<int64_t>(serial_)](const FileNames& names) {
      auto files = names.sdk().namedFiles(text, agent);
      main([this, text, serial, now, files = files ? *std::move(files) : Files()]() mutable {
        // this object is there as long as its number is
        const auto held = now.lock();
        if (held && *held == serial) Take(text, std::move(files));
      });
    });
    return nullptr;
  }

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const std::string& text, Files files) { Take(text, std::move(files)); }
#endif

 private:
  static constexpr size_t kKept = 256;  // more than a window of a transcript has

  void Take(const std::string& text, Files files) {
    if (read_.emplace(text, std::move(files)).second) order_.push_back(text);
    if (order_.size() > kKept) {
      read_.erase(order_.front());
      order_.pop_front();
    }
    const auto waiting = asked_.extract(text);
    if (waiting.empty()) return;
    for (const auto& came : waiting.mapped()) came();
  }

  const Loops loops_;
  Holder* holder_ = nullptr;
  const std::shared_ptr<int64_t> serial_ = std::make_shared<int64_t>(0);
  std::map<std::string, Files> read_;
  std::deque<std::string> order_;
  std::map<std::string, std::vector<std::function<void()>>> asked_;
};

}  // namespace urnw::sidecar::bot
