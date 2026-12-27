// The words for what waits for an approval: the acts, kinds, lines, sentences
// and outcomes that the sdk names by id (sidecar_approval*.go). Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace urnw::sidecar::settings {

// "" for an act this build has no words for.
std::string ApprovalActWords(std::string_view action);
// What an item is, in a few words: a request's act, or the kind of another.
std::string ApprovalTitle(const std::string& kind, const std::string& action);
// The name of an act without words, "" for one that has them.
std::string UnnamedApprovalAct(const std::string& kind, const std::string& action);
// What a line of an item is called. "" for one this build has no words for.
std::string ApprovalFieldLabel(const std::string& label, bool calendar = false);
// A field's value as a person reads it: a yes or no, a time, or its own words.
std::string ApprovalFieldText(const std::string& label, const std::string& text);
// What a sentence of the page says, about the line of that name where it is about one, or
// about what a device did and when it began (sidecar_approval_notes.go). "" for one this
// build has no words for, or that lacks what it speaks of.
std::string ApprovalNoteWords(const std::string& id, const std::string& line,
                              const std::string& device = {}, const std::string& time = {});
// Which browsers letting one in signs out: the only one and the day it was last used, or how
// many there are and for how many days nobody used them. "" for any other id, and for one
// that lacks what it speaks of.
std::string SignsOutWords(const std::string& id, const std::string& device,
                          const std::string& day, int64_t count, int64_t days);
// A line's value that is one of several choices. "" for one this build has no words for.
std::string ApprovalValueWords(const std::string& id);
// What an event of a calendar write does.
std::string ApprovalOperation(const std::string& operation);
// Of a request that nobody waits for any more, as after its run ended: it stays listed and can
// still be denied, and approving it does nothing, which the second one says.
std::string ApprovalRetiredWords();
std::string ApprovalEndedWords();
// What came of the last decision, or why the open item is no longer shown. "" for
// nothing to say.
std::string ApprovalOutcome(const std::string& outcome, const std::string& text,
                            const std::string& closed);
// Why this computer was not unlocked for an approval (SidecarUnlock*), and that nothing was
// approved. "" where the person closed the prompt, who knows.
std::string ApprovalUnlockWords(const std::string& unlock);
// One way to approve it all the same (SidecarUnlockWay*). "" for one this app doesn't know.
std::string UnlockWayWords(const std::string& way);
// What stands beside Approve where the system's own prompt follows it: the code it shows.
std::string ApprovalUnlockCode(const std::string& code);

// Why this computer's approval key signed nothing, a SidecarPresenceKey* value.
std::string ApprovalKeyWords(const std::string& key);

// What stands beside Approve where the system asks for the person: the code, and what to do
// with the approval key while that is asked too.
std::string ApprovalAskWords(const std::string& code, bool key);

// That removing a device signs the app on it out of the account too, where the sdk says so.
std::string SignsOutText(const std::string& hint);

}  // namespace urnw::sidecar::settings
