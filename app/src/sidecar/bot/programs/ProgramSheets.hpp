// The sheets over a program's page (T14): what a run of it is given, the instructions it
// is trusted with, and what refining each run means. The controller opens each, says what
// it holds, and closes it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/RunSheets.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"

namespace urnet {
struct SidecarProgramSnapshot;
}

namespace urnw::sidecar::bot {

// What the program asks for, when it must end, and Run.
class ProgramRunSheet : public LiveSheet {
 public:
  struct Acts {
    std::function<void(const std::string& name, const std::string& value)> input;
    std::function<void(int64_t atMillis)> due;  // 0 for the program's own
    std::function<void(const std::string& key)> place;
    // out of a refusal, by its way
    std::function<void(const urnet::SidecarProgramRunRefusal& refusal)> way;
    std::function<void()> start;
  };
  ProgramRunSheet(Gtk::Widget& over, Acts acts, std::function<void()> left);
  void Show(const urnet::SidecarProgramSnapshot& snapshot);

 private:
  struct Field {
    std::string name;
    FormField* line = nullptr;  // for a file or a day; a text has room to grow
    Gtk::Widget* box = nullptr;
  };
  void ShowFields(const urnet::SidecarProgramSnapshot& snapshot);
  void ShowPlaces(const urnet::SidecarProgramRunForm& form, bool starting);
  void ShowRefusal(const urnet::SidecarProgramSnapshot& snapshot);

  const Acts acts_;
  Gtk::Label* untrusted_ = nullptr;
  Gtk::Box fields_{Gtk::Orientation::VERTICAL, 16};
  std::vector<Field> held_;
  Group due_;
  Row* dueRow_ = nullptr;
  Gtk::Button* own_ = nullptr;
  int64_t dueAt_ = 0;
  std::unique_ptr<DueSheet> dueSheet_;
  Gtk::Label* placesTitle_ = nullptr;
  KeyedGroup places_;
  Gtk::Box footBox_{Gtk::Orientation::VERTICAL, 8};
  FailedLine failed_;
  Gtk::Box way_{Gtk::Orientation::VERTICAL, 0};
  std::string wayShown_;
  std::string refused_;  // which refusal was brought into view
  Foot foot_;
};

// Every agent's instructions, whole, before a run of them may act with the person's
// permissions.
class ProgramTrustSheet : public LiveSheet {
 public:
  ProgramTrustSheet(Gtk::Widget& over, ReviewFoot::Acts acts, std::function<void()> left);
  void Show(const urnet::SidecarProgramSnapshot& snapshot);

 private:
  Column agents_;
  std::string digest_;
  Gtk::Widget* loading_ = nullptr;
  ReviewFoot foot_;
};

// What refining each run costs, what it shows a provider and when it asks; or that the
// next runs are plain ones.
class ProgramRefineSheet : public LiveSheet {
 public:
  // `review` looks at the same change again.
  struct Acts {
    std::function<void(bool on, const std::string& model)> review;
    std::function<void(int64_t version)> act;
  };
  ProgramRefineSheet(Gtk::Widget& over, bool on, Acts acts, std::function<void()> left);
  void Show(const urnet::SidecarProgramSnapshot& snapshot);
  bool on() const { return on_; }

 private:
  const bool on_;
  std::string model_;
  Column terms_;
  std::string digest_;
  Gtk::Widget* loading_ = nullptr;
  ReviewFoot foot_;
};

}  // namespace urnw::sidecar::bot
