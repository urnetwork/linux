// The parts of a question that a run asks, with their choices and a field for the
// person's own words: in the run (T1, T32), and where the question is answered from what
// was left open (T36). Every word of a choice shows. Its widgets stay while what it asks
// is the same, so the focus and what is typed stay in it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnet {
struct SidecarRunQuestion;
struct SidecarRunQuestionPart;
}  // namespace urnet

namespace urnw::sidecar::bot {

class QuestionParts : public Gtk::Box {
 public:
  struct Actions {
    std::function<void(int64_t part, int64_t option, bool chosen)> choose;
    std::function<void(int64_t part, bool chosen, const std::string& text)> setOther;
  };
  explicit QuestionParts(Actions actions);

  void Set(const urnet::SidecarRunQuestion& question, bool enabled);
  // The last of the recommended answer, or null: of the last part that has one.
  Gtk::Widget* recommended() const { return recommended_; }

 private:
  struct Answer {
    Row* row = nullptr;
    bool chosen = false;
  };
  void AddPart(const urnet::SidecarRunQuestionPart& part, size_t index);

  const Actions actions_;
  std::string digest_;
  std::vector<Answer> options_;
  std::vector<AnswerField*> fields_;
  Gtk::Widget* recommended_ = nullptr;
};

}  // namespace urnw::sidecar::bot
