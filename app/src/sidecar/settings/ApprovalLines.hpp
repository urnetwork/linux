// What a request holds and what approving it does (decision 1161), as its page and its
// card in a run draw them from the sdk's ids: sentences, and a line for each thing the
// request holds. The words are ApprovalWords.hpp's. Where this build has none for a
// sentence, a line or a value, the core's own stand there, so that nothing a person
// decides by is left out. Nothing here leads anywhere when it is pressed. GTK main loop
// only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

using ApprovalNotes = std::optional<urnet::SidecarApprovalNoteList>;
using ApprovalFields = std::optional<urnet::SidecarApprovalFieldList>;

// One line: what it is called, and what the request has there.
struct ApprovalLine {
  struct Value {
    std::string text;
    bool code = false;  // an id or a hash
  };
  std::string label;
  std::vector<Value> values;
  // under its label, each value as it was written: words of several lines, a list, or
  // what an agent or somebody else wrote
  bool under = false;
};
// `calendar`: of an event, or of a change of a calendar, whose account, audience and
// description are not what another request means by them.
std::vector<ApprovalLine> ApprovalLinesOf(const ApprovalFields& fields, bool calendar = false);

// A sentence, and under it what it is about, as the request has it.
struct ApprovalSentence {
  std::string words;
  std::vector<ApprovalLine> lines;
};
std::vector<ApprovalSentence> ApprovalSentencesOf(const ApprovalNotes& notes);
// Why this device takes no approval of it, and what the person can use in its place.
std::vector<ApprovalSentence> ApprovalReasonsOf(const urnet::SidecarApprovalDetail& detail);
// The sentences alone, each on a line of its own.
std::string ApprovalWordsOf(const std::vector<ApprovalSentence>& sentences);

// All that these say, to tell one request from another.
std::string ApprovalDigest(const std::vector<ApprovalLine>& lines);
std::string ApprovalDigest(const std::vector<ApprovalSentence>& sentences);

Gtk::Widget* MakeApprovalLines(const std::vector<ApprovalLine>& lines);

// The lines of a request on a card. Made again only when they changed, and hidden
// without any.
class ApprovalLinesCard : public Group {
 public:
  ApprovalLinesCard() { set_visible(false); }
  void Show(const std::vector<ApprovalLine>& lines);

 private:
  std::string shown_;
};

// Sentences in the page's own text, or, where the person must look out, in the tone for
// that. Hidden without any.
class ApprovalSentences : public Gtk::Box {
 public:
  explicit ApprovalSentences(bool warns = false);
  void Show(const std::vector<ApprovalSentence>& sentences);

 private:
  const bool warns_;
  std::string shown_;
};

}  // namespace urnw::sidecar::settings
