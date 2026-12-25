// The name for commits, asked in Left open once an agent's commit was refused for the want
// of it, and gone once there is one (T79). It isn't a thing that waits for a yes, so no
// count has it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <gtkmm.h>

#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class PersonWait : public Gtk::Box {
 public:
  explicit PersonWait(std::function<void()> choose) : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
    append(*MakeAttention(
        {T_("git_person_wait", "Name for commits"),
         T_("git_person_wait_note",
            "An agent wants to commit. Choose the name and address that your commits carry."),
         {},
         {{T_("git_person_choose", "Choose"), std::move(choose)}}}));
    set_visible(false);
  }
  void Show(const urnet::SidecarGitSnapshot* snapshot) {
    set_visible(snapshot && snapshot->ask_person_id == urnet::SidecarGitAskPersonCommit);
  }
};

}  // namespace urnw::sidecar::bot
