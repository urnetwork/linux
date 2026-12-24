// The steps of a program's file and of its link (T15, T16). The whole program is
// reviewed as the page opens, so what leaves stands under its choices and changes with
// them. A smaller program takes each step in turn. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <string>

namespace urnw::sidecar::bot {

// Whom a link is for, by the sdk's SidecarShare* audience. The page says what a link
// shows by this alone, and makes none while it is Unsaid: not read yet, or a word that
// this version doesn't know.
enum class LinkFor { Unsaid, Team, AnyAccount };

inline LinkFor LinkForOf(const std::string& audience) {
  if (audience == "team") return LinkFor::Team;
  if (audience == "anyone") return LinkFor::AnyAccount;
  return LinkFor::Unsaid;
}

// Whether what was reviewed may leave: a file may, and a link only once the page has said
// whom it is for.
inline bool MayLeave(bool shares, LinkFor audience) {
  return !shares || audience != LinkFor::Unsaid;
}

// Whether the person still says whom a link is for: while the network leaves a choice, and
// nothing was sent. The sdk names only those that this version knows, and none once the
// review named another.
inline bool PicksAudience(bool shares, bool sent, size_t audiences) {
  return shares && !sent && audiences > 1;
}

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
