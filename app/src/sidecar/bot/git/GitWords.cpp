// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/git/GitWords.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/git/GitRules.hpp"

namespace urnw::sidecar::bot {
namespace {

static_assert(std::string_view(urnet::SidecarGitAskOwnConnection) == "own_connection" &&
              std::string_view(urnet::SidecarGitAskHostKey) == "host_key" &&
              std::string_view(urnet::SidecarGitAskNoKey) == "no_key" &&
              std::string_view(urnet::SidecarGitAskKey) == "key" &&
              std::string_view(urnet::SidecarGitNoticeRefused) == "refused" &&
              std::string_view(urnet::SidecarGitNoticeCheck) == "check");

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

std::string GitRefusalWords(const std::string& refusal, const std::string& host,
                            const std::optional<urnet::SidecarGitFingerprint>& shown) {
  if (refusal == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  const auto is = [&](const char* id) { return refusal == id; };
  if (refusal.empty()) return {};
  if (is(urnet::SidecarGitRefusedHostChanged)) {
    const std::string changed =
        Format(T_("git_refused_host_changed",
                  "{} shows another key than the one you confirmed. Ask who runs it before you "
                  "remove the old one."),
               InSentence(Shown(host)));
    return shown ? changed + "\n" + GitFingerprintText(*shown) : changed;
  }
  if (is(urnet::SidecarGitRefusedAddress))
    return T_("git_refused_address", "That isn’t a git address. Write it as git@host:owner/name.");
  if (is(urnet::SidecarGitRefusedAddressNotSsh))
    return T_("git_refused_address_not_ssh",
              "Git hosts are reached by SSH only. Write the address as git@host:owner/name.");
  if (is(urnet::SidecarGitRefusedCantRead))
    return T_("git_refused_cant_read",
              "This version can’t read what is stored here. Update URnetwork.");
  if (is(urnet::SidecarGitRefusedDevice))
    return T_("git_refused_device",
              "SSH keys can be changed only in the app on one of your own devices.");
  if (is(urnet::SidecarGitRefusedHostKnown))
    return T_("git_refused_host_known",
              "This host’s key comes with URnetwork, so there is nothing to confirm or remove.");
  if (is(urnet::SidecarGitRefusedHostUnknown))
    return T_("git_refused_host_unknown", "Confirm this host’s key first.");
  if (is(urnet::SidecarGitRefusedKeyNotPrivate))
    return T_("git_refused_key_not_private", "That isn’t a private SSH key.");
  if (is(urnet::SidecarGitRefusedKeyPassphrase))
    return T_("git_refused_key_passphrase", "This key needs its passphrase.");
  if (is(urnet::SidecarGitRefusedKeyPublic))
    return T_("git_refused_key_public",
              "That is the public half of a key. The private one is the file without .pub.");
  if (is(urnet::SidecarGitRefusedKeyWaiting))
    return T_("git_refused_key_waiting",
              "This device doesn’t have the key yet. Another of your devices gives it one while "
              "both are on.");
  if (is(urnet::SidecarGitRefusedKeyWeak))
    return T_("git_refused_key_weak", "This kind of key is too weak. Make a new one.");
  if (is(urnet::SidecarGitRefusedMaxCount))
    return T_("git_refused_max_count", "There is no room for another one. Remove one first.");
  if (is(urnet::SidecarGitRefusedName))
    return T_("git_refused_name", "Write a name and an email address, each on one line.");
  if (is(urnet::SidecarGitRefusedNetwork))
    return T_("git_refused_network", "This network can’t keep SSH keys yet.");
  if (is(urnet::SidecarGitRefusedNoKey))
    return T_("git_refused_no_key", "There is no SSH key yet.");
  if (is(urnet::SidecarGitRefusedNotEnrolled))
    return T_("git_refused_not_enrolled", "This device isn’t set up in the network yet.");
  if (is(urnet::SidecarGitRefusedNotFound))
    return T_("git_refused_not_found", "This is no longer here.");
  if (is(urnet::SidecarGitRefusedOff))
    return T_("git_refused_off", "Your team has turned off git hosts outside URnetwork.");
  if (is(urnet::SidecarGitRefusedOwnConnection))
    return T_("git_refused_own_connection",
              "Only this device’s own connection reaches this host. Add the host again to allow "
              "it.");
  if (is(urnet::SidecarGitRefusedOwnOff))
    return T_("git_refused_own_off",
              "Your team sends git through its own exit, which can’t reach this host.");
  if (is(urnet::SidecarGitRefusedOwnUnneeded))
    return T_("git_refused_own_unneeded",
              "URnetwork reaches this host without this device’s own connection.");
  if (is(urnet::SidecarGitRefusedPolicyUnread))
    return T_("git_refused_policy_unread",
              "This device hasn’t read the network’s settings yet. Try again in a moment.");
  if (is(urnet::SidecarGitRefusedUnavailable))
    return T_("git_refused_unavailable",
              "Git hosts outside URnetwork can’t be used on this device.");
  if (is(urnet::SidecarGitRefusedUnreachable))
    return T_("git_refused_unreachable", "The host can’t be reached.");
  if (is(urnet::SidecarGitRefusedWhichKey)) return T_("git_key_choose", "Choose a key");
  if (is(urnet::SidecarGitRefusedWrongPassphrase))
    return T_("git_refused_wrong_passphrase", "That isn’t the key’s passphrase.");
  return T_("something_went_wrong", "Something went wrong.");
}

std::string GitNoticeWords(const urnet::SidecarGitSnapshot& snapshot) {
  const auto is = [&](const char* id) { return snapshot.notice_id == id; };
  const std::string name = InSentence(Shown(snapshot.notice_name));
  if (is(urnet::SidecarGitNoticePersonSaved) || is(urnet::SidecarGitNoticeRepositoryKey))
    return T_("agent_prefs_saved", "Change saved");
  if (is(urnet::SidecarGitNoticePersonNoAddress))
    return T_("git_address_not_made",
              "The name is saved, but the address couldn’t be made. Make it in Burner.");
  if (is(urnet::SidecarGitNoticeKeyRemoved))
    return T_("git_key_removed", "Key removed. Remove its public half at each host too.");
  if (is(urnet::SidecarGitNoticeHostAdded) || is(urnet::SidecarGitNoticeRepositoryAdded))
    return Format(T_("git_added", "Added {}"), name);
  if (is(urnet::SidecarGitNoticeHostIsThere))
    return Format(T_("git_is_there", "{} is already on the list"), name);
  if (is(urnet::SidecarGitNoticeHostRemoved) || is(urnet::SidecarGitNoticeRepositoryRemoved))
    return Format(T_("git_removed", "Removed {}"), name);
  if (is(urnet::SidecarGitNoticeRefused)) {
    const std::string& host =
        snapshot.notice_host_name.empty() ? snapshot.notice_name : snapshot.notice_host_name;
    return GitRefusalWords(snapshot.refusal_id.empty() ? urnet::SidecarGitRefusedFailed
                                                       : snapshot.refusal_id,
                           host, snapshot.notice_fingerprint);
  }
  if (is(urnet::SidecarGitNoticeCheck))
    return T_("git_check", "The answer was lost. Look at the list before you try again.");
  return {};
}

std::string GitKeyName(const urnet::SidecarGitKey& key) {
  if (!key.name.empty()) return Shown(key.name);
  if (key.fingerprint && !key.fingerprint->type_name.empty())
    return Shown(key.fingerprint->type_name);
  return T_("git_key", "SSH key");
}

std::string GitKeyLine(const urnet::SidecarGitKey& key) {
  if (key.unread) return GitRefusalWords(urnet::SidecarGitRefusedCantRead);
  const auto& former = ValuesOf(key.former_device_names);
  if (!former.empty()) {
    if (former.front().empty()) {
      return T_("git_key_former_unnamed",
                "A device that isn’t yours any more had this key. Replace the key, then remove "
                "the old one at each host.");
    }
    return Format(T_("git_key_former",
                     "{} had this key and isn’t yours any more. Replace the key, then remove the "
                     "old one at each host."),
                  InSentence(Shown(former.front())));
  }
  return key.here ? std::string() : GitRefusalWords(urnet::SidecarGitRefusedKeyWaiting);
}

std::string GitFingerprintText(const urnet::SidecarGitFingerprint& fingerprint) {
  return Shown(fingerprint.type_name) + " " + Shown(fingerprint.text);
}

std::string GitHostLine(const urnet::SidecarGitHost& host) {
  if (host.known) return T_("git_host_known", "Comes with URnetwork");
  if (host.confirmed_at_millis > 0)
    return Format(T_("git_host_confirmed", "Confirmed {}"),
                  InSentence(AgoText(host.confirmed_at_millis)));
  return GitRefusalWords(urnet::SidecarGitRefusedHostUnknown);
}

}  // namespace urnw::sidecar::bot
