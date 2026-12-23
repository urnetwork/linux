// The words for what waits for an approval: the acts, kinds, fields and outcomes
// the sdk names by id (sidecar_approvals*.go). An id this build has no words for
// keeps its own name. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

namespace urnw::sidecar::settings {

// "" for an act this build has no words for.
std::string ApprovalActWords(std::string_view action);
// What an item is, in a few words: a request's act, or the kind of another.
std::string ApprovalTitle(const std::string& kind, const std::string& action);
// The name of an act without words, "" for one that has them.
std::string UnnamedApprovalAct(const std::string& kind, const std::string& action);
std::string ApprovalFieldLabel(const std::string& label);
// A field's value as a person reads it: a yes or no, a time, or its own words.
std::string ApprovalFieldText(const std::string& label, const std::string& text);
// What an event of a calendar write does.
std::string ApprovalOperation(const std::string& operation);
// What came of the last decision, or why the open item is no longer shown. "" for
// nothing to say.
std::string ApprovalOutcome(const std::string& outcome, const std::string& text,
                            const std::string& closed);

}  // namespace urnw::sidecar::settings
