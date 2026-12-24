// The steps of a program's file and of its link (T15, T16). The whole program is
// reviewed as the page opens, so what leaves stands under its choices and changes with
// them. A smaller program takes each step in turn. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

namespace urnw::sidecar::bot {

enum class ArchiveStep { Choices, Editor, Proposal, Contents };

struct ArchiveState {
  bool forGoal = false;      // a smaller program
  bool editorTerms = false;  // what the model that makes it is sent, reviewed
  bool proposal = false;
  bool contents = false;  // what leaves, reviewed
  bool sent = false;      // the act was sent: nothing it was asked with can change
  bool done = false;

  ArchiveStep step() const {
    if (contents && (forGoal || sent)) return ArchiveStep::Contents;
    if (!forGoal) return ArchiveStep::Choices;
    if (proposal) return ArchiveStep::Proposal;
    if (editorTerms) return ArchiveStep::Editor;
    return ArchiveStep::Choices;
  }
  // Whether Back leaves the page, instead of going to the step before.
  bool leaves() const { return !forGoal || done || step() == ArchiveStep::Choices; }
};

}  // namespace urnw::sidecar::bot
