// What the page of git and the other sign-ins (T78 to T84) decides by itself, which is what
// stands over it: the controller says what may be changed, what is asked and what became of
// it. Free of GTK and of the sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

namespace urnw::sidecar::bot {

enum class GitPage {
  None,
  // the controller's questions on the way of something that is added
  OwnConnection,
  HostKey,
  FirstKey,
  WhichKey,
  UnknownQuestion,
  // a key that was just saved, on its way to a host
  KeySteps,
  // what the person opened
  Person,
  AddKey,
  Key,
  ReplaceKey,
  RemoveKey,
  AddRepository,
  Repository,
  RepositoryKey,
  RemoveRepository,
  AddHost,
  Host,
  RemoveHost,
};

// One page, and what it is about: a key's row, or a host's or a repository's name.
struct GitShown {
  GitPage page = GitPage::None;
  std::string about;

  bool operator==(const GitShown& other) const {
    return page == other.page && about == other.about;
  }
};

// The question first, then the key that goes to its host, then what the person opened.
// `question` is null for none.
inline GitShown GitShownNow(const GitShown& opened, const std::string* question, bool newKey) {
  if (question) {
    if (*question == "own_connection") return {GitPage::OwnConnection, {}};
    if (*question == "host_key") return {GitPage::HostKey, {}};
    if (*question == "no_key") return {GitPage::FirstKey, {}};
    if (*question == "key") return {GitPage::WhichKey, {}};
    // a question of a newer sdk can only be left
    return {GitPage::UnknownQuestion, {}};
  }
  if (newKey) return {GitPage::KeySteps, {}};
  return opened;
}

inline bool IsGitQuestion(GitPage page) {
  return GitPage::OwnConnection <= page && page <= GitPage::UnknownQuestion;
}

// Whether a notice says that a change was made, or that there was none to make: the form that
// asked for it closes. One that was refused, or whose answer was lost, keeps its form.
inline bool GitNoticeIsDone(std::string_view notice) {
  return !notice.empty() && notice != "refused" && notice != "check";
}

// Whether what is known of the offered address (free, not ready) goes for the one that is
// typed: only while it is the same one.
inline bool IsOfferedAddress(std::string_view typed, std::string_view offered) {
  const auto trimmed = [](std::string_view text) {
    while (!text.empty() && static_cast<unsigned char>(text.front()) <= ' ') text.remove_prefix(1);
    while (!text.empty() && static_cast<unsigned char>(text.back()) <= ' ') text.remove_suffix(1);
    return text;
  };
  const auto lower = [](char letter) {
    return 'A' <= letter && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
  };
  const std::string_view one = trimmed(typed);
  const std::string_view other = trimmed(offered);
  if (one.empty() || one.size() != other.size()) return false;
  for (size_t i = 0; i < one.size(); ++i) {
    if (lower(one[i]) != lower(other[i])) return false;
  }
  return true;
}

}  // namespace urnw::sidecar::bot
