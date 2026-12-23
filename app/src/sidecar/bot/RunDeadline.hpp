// A run's deadline (T33): the card at the head of T1, and all of it in the run's
// details, with what the run understood, its passes, the order of its later steps,
// what was cut and the devices it works on. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnet {
struct SidecarBotRunSession;
struct SidecarRunCard;
struct SidecarRunDeadlineSnapshot;
}  // namespace urnet

namespace urnw::sidecar::bot {

// What the person may do about it. Each names the run and the revision that is shown.
struct DeadlineActions {
  std::function<void()> open;  // the run's details
  std::function<void(const std::string& run, int64_t revision)> review;
  std::function<void(const std::string& run, int64_t revision, int64_t minutes)> extend;
  std::function<void(const std::string& run, int64_t revision)> stop;
  std::function<void(const urnet::SidecarRunCard& card)> change;  // to a time to be chosen
  std::function<void(const std::string& run, int64_t revision)> removeDue;
  std::function<void(const std::string& run, int64_t revision, const std::string& step,
                     const std::string& before)>
      moveStep;
  std::function<void(const std::string& run, int64_t revision, const std::string& step)> moveBack;
};

// Whether a card has a deadline to show, or a run its intent alone.
bool HasDeadline(const urnet::SidecarRunCard& card);

class DeadlineCard : public Gtk::Box {
 public:
  explicit DeadlineCard(DeadlineActions actions);
  // Hidden where there is neither a deadline nor, while the run works, what it
  // understood by its goal.
  void Show(const urnet::SidecarRunDeadlineSnapshot* snapshot, bool running);
  // One row, whose actions are in its menu, unless it waits for the person. Seen from the
  // next Show on.
  void SetFolded(bool folded) { folded_ = folded; }

 private:
  void ShowMenu(std::vector<Action> acts);

  const DeadlineActions actions_;
  bool folded_ = false;
  std::vector<Action> menu_;  // what the row's menu does, none while it has none
  Group card_;
  Row* line_ = nullptr;
  ActionLine* acts_ = nullptr;
  FailedLine failed_;
};

// The run's details, for a sheet or a page: 8 between a heading and its card.
class RunDetails : public Gtk::Box {
 public:
  explicit RunDetails(DeadlineActions actions);
  void Show(const urnet::SidecarBotRunSession* session,
            const urnet::SidecarRunDeadlineSnapshot* snapshot);

 private:
  void Build(const urnet::SidecarBotRunSession* session,
             const urnet::SidecarRunDeadlineSnapshot* snapshot);
  void AddHeading(const Glib::ustring& title);
  void AddIntent(const urnet::SidecarRunCard& card);
  void AddWords(const Glib::ustring& title,
                const std::vector<std::pair<std::string, std::string>>& parts);
  void AddAction(Row& row, const std::string& name, const Glib::ustring& label, bool enabled,
                 std::function<void()> run);

  const DeadlineActions actions_;
  std::string digest_;
  std::map<std::string, Gtk::Widget*> buttons_;  // by what they do, to give the focus back
  Gtk::Box parts_{Gtk::Orientation::VERTICAL, 8};
  FailedLine failed_;
};

}  // namespace urnw::sidecar::bot
