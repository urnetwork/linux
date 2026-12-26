// Git and the other sign-ins (T78 to T84), drawn from values written here. No host, no key
// and no address in them is anybody's: the names are examples, and the keys are zeros.
// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include <string>
#include <utility>

#include "sidecar/bot/compute/ComputePreviews.hpp"
#include "sidecar/bot/git/GitArea.hpp"
#include "sidecar/bot/git/GitScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarGitSnapshot;

constexpr const char* kKnown = "known.example";
constexpr const char* kHost = "git.example";
constexpr const char* kSite = "known.example/dana/site";
constexpr const char* kNotes = "git.example/dana/notes";
constexpr const char* kZeros = "SHA256:0000000000000000000000000000000000000000000";
constexpr const char* kLine =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA Dana's key";

int64_t TwoHoursAgo() { return g_get_real_time() / 1000 - 7'200'000; }

urnet::SidecarGitFingerprint FingerprintOf(const char* type) { return {type, kZeros}; }

urnet::SidecarGitHost KnownHost() {
  urnet::SidecarGitHost host;
  host.name = kKnown;
  host.known = true;
  host.keys_page_url = "https://known.example/settings/keys";
  host.fingerprints = urnet::SidecarGitFingerprintList{FingerprintOf("Ed25519")};
  return host;
}

// A person with one key everywhere, one that this computer waits for, and one that it can't
// read.
Snapshot PageOf() {
  Snapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.can_change = true;
  sample.person = urnet::SidecarGitPerson{"Dana", "git@dana.example"};
  sample.suggested = sample.person;
  sample.address_id = urnet::SidecarGitAddressThere;

  urnet::SidecarGitKey key;
  key.key = "k1";
  key.name = "Dana's key";
  key.public_line = kLine;
  key.fingerprint = FingerprintOf("Ed25519");
  key.saved_at_millis = TwoHoursAgo();
  key.here = true;
  key.repository_names = urnet::StringList{kSite, kNotes};
  key.host_names = urnet::StringList{kKnown, kHost};
  urnet::SidecarGitKey waits;
  waits.key = "k2";
  waits.name = "Laptop";
  waits.fingerprint = FingerprintOf("RSA");
  urnet::SidecarGitKey unread;
  unread.key = "k3";
  unread.unread = true;
  sample.keys = urnet::SidecarGitKeyList{key, waits, unread};

  urnet::SidecarGitHost host;
  host.name = kHost;
  host.fingerprints = urnet::SidecarGitFingerprintList{FingerprintOf("Ed25519")};
  host.confirmed_at_millis = TwoHoursAgo();
  host.needs_own_connection = host.own_connection = true;
  host.repository_names = urnet::StringList{kNotes};
  sample.hosts = urnet::SidecarGitHostList{KnownHost(), host};

  urnet::SidecarGitRepository site;
  site.name = kSite;
  site.address = "git@known.example:dana/site.git";
  site.host_name = kKnown;
  site.key_key = "k1";
  site.key_name = "Dana's key";
  site.allowed_at_millis = TwoHoursAgo();
  urnet::SidecarGitRepository notes;
  notes.name = kNotes;
  notes.address = "git@git.example:dana/notes.git";
  notes.host_name = kHost;
  notes.key_key = "k2";
  notes.key_name = "Laptop";
  notes.allowed_at_millis = TwoHoursAgo();
  notes.blocked_id = urnet::SidecarGitRefusedKeyWaiting;
  notes.cloud_computers = true;
  sample.repositories = urnet::SidecarGitRepositoryList{site, notes};
  return sample;
}

void Refuse(Snapshot& sample, const char* refusal) {
  sample.notice_id = urnet::SidecarGitNoticeRefused;
  sample.refusal_id = refusal;
}

}  // namespace

void AddGitPreviews(Areas& areas) {
  const auto page = [&](const char* name, std::function<void(Snapshot&)> change = {},
                        const GitShown& over = {}, const std::string& brought = {}) {
    AddPage<GitScreen, Snapshot>(
        areas, name, Section::Account,
        [change = std::move(change)] {
          Snapshot sample = PageOf();
          if (change) change(sample);
          return sample;
        },
        [over, brought](GitScreen& screen, const Snapshot&) {
          if (over.page != GitPage::None) screen.ShowOver(over, brought);
        });
  };
  const auto asks = [&](const char* name, const char* question) {
    page(name, [question](Snapshot& sample) {
      urnet::SidecarGitAsk ask;
      ask.id = question;
      ask.host_name = kHost;
      ask.repository_name = kNotes;
      if (ask.id == urnet::SidecarGitAskHostKey) ask.fingerprint = FingerprintOf("Ed25519");
      sample.ask = ask;
    });
  };

  page("bot-git");
  page("bot-git-first", [](Snapshot& sample) {
    sample.person.reset();
    sample.keys.reset();
    sample.repositories.reset();
    sample.hosts = urnet::SidecarGitHostList{KnownHost()};
  });
  // the team turned it off, a commit wants the name, and a host shows another key
  page("bot-git-refused", [](Snapshot& sample) {
    sample.person.reset();
    sample.ask_person_id = urnet::SidecarGitAskPersonCommit;
    sample.off_id = urnet::SidecarGitRefusedOff;
    sample.unread_count = 2;
    Refuse(sample, urnet::SidecarGitRefusedHostChanged);
    sample.notice_name = sample.notice_host_name = kHost;
    sample.notice_fingerprint = FingerprintOf("Ed25519");
  });
  // the other sign-ins stay, whatever becomes of git
  page("bot-git-unavailable", [](Snapshot& sample) {
    sample = Snapshot{};
    sample.version = 1;
    sample.read = SampleRead<urnet::SidecarReadState>("unavailable");
    sample.read->error_id = urnet::SidecarGitRefusedNotEnrolled;
  });
  page("bot-git-name", [](Snapshot& sample) {
    sample.person.reset();
    sample.address_id = urnet::SidecarGitAddressFree;
  }, {GitPage::Person, {}});
  page("bot-git-name-not-ready", [](Snapshot& sample) {
    sample.address_id = urnet::SidecarGitAddressNotReady;
  }, {GitPage::Person, {}});
  page("bot-git-key-make", {}, {GitPage::AddKey, {}});
  page("bot-git-key-bring",
       [](Snapshot& sample) { Refuse(sample, urnet::SidecarGitRefusedWrongPassphrase); },
       {GitPage::AddKey, {}}, "id_ed25519");
  page("bot-git-key-steps", [](Snapshot& sample) {
    sample.notice_id = urnet::SidecarGitNoticeKeyReplaced;
    sample.notice_host_name = kKnown;
    sample.new_key = sample.keys->front();
  });
  page("bot-git-key", [](Snapshot& sample) {
    sample.keys->front().former_device_names = urnet::StringList{"Old phone"};
    sample.keys->front().brought = true;
  }, {GitPage::Key, "k1"});
  page("bot-git-key-remove", {}, {GitPage::RemoveKey, "k1"});
  page("bot-git-repository-add",
       [](Snapshot& sample) { Refuse(sample, urnet::SidecarGitRefusedAddressNotSsh); },
       {GitPage::AddRepository, {}});
  page("bot-git-repository", {}, {GitPage::Repository, kNotes});
  page("bot-git-repository-remove", {}, {GitPage::RemoveRepository, kNotes});
  page("bot-git-host", {}, {GitPage::Host, kHost});
  page("bot-git-host-remove", {}, {GitPage::RemoveHost, kHost});
  asks("bot-git-ask-connection", urnet::SidecarGitAskOwnConnection);
  asks("bot-git-ask-host-key", urnet::SidecarGitAskHostKey);
  asks("bot-git-ask-first-key", urnet::SidecarGitAskNoKey);
  asks("bot-git-ask-which-key", urnet::SidecarGitAskKey);
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
