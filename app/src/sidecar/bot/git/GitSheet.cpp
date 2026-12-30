// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/git/GitSheet.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/ProviderKeyRules.hpp"
#include "sidecar/bot/git/GitWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarGitViewController;

// how an address is written, not one of anybody's
constexpr const char* kAddressForm = "git@git.example:owner/name";
constexpr const char* kHostForm = "git.example";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

template <typename T, typename Is>
const T* Find(const std::vector<T>& list, Is is) {
  for (const T& one : list) {
    if (is(one)) return &one;
  }
  return nullptr;
}

const urnet::SidecarGitKey* KeyOf(const urnet::SidecarGitSnapshot& now, const std::string& key) {
  return Find(ValuesOf(now.keys), [&](const auto& one) { return one.key == key; });
}

const urnet::SidecarGitRepository* RepositoryOf(const urnet::SidecarGitSnapshot& now,
                                                const std::string& name) {
  return Find(ValuesOf(now.repositories), [&](const auto& one) { return one.name == name; });
}

const urnet::SidecarGitHost* HostOf(const urnet::SidecarGitSnapshot& now,
                                    const std::string& name) {
  return Find(ValuesOf(now.hosts), [&](const auto& one) { return one.name == name; });
}

std::string Lines(const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) text += (text.empty() ? "" : "\n") + Shown(line);
  return text;
}

// All that a page shows of a thing, so that it is made again where any of it changed.
std::string Of(const urnet::SidecarGitKey& key) {
  return GitKeyName(key) + "\n" + GitKeyLine(key) + "\n" + key.public_line + "\n" +
         (key.fingerprint ? GitFingerprintText(*key.fingerprint) : std::string()) + "\n" +
         std::to_string(key.saved_at_millis) + (key.brought ? " brought\n" : "\n") +
         Lines(ValuesOf(key.repository_names));
}

std::string Of(const urnet::SidecarGitRepository& repository) {
  return repository.address + "\n" + repository.key_name + "\n" + repository.blocked_id + "\n" +
         std::to_string(repository.allowed_at_millis) +
         (repository.cloud_computers ? " cloud" : "");
}

std::string Of(const urnet::SidecarGitHost& host) {
  std::string text = GitHostLine(host) + (host.own_connection ? " own" : "") +
                     (host.needs_own_connection ? " needs\n" : "\n") +
                     Lines(ValuesOf(host.repository_names));
  for (const auto& fingerprint : ValuesOf(host.fingerprints))
    text += "\n" + GitFingerprintText(fingerprint);
  return text;
}

std::string MadeOf(const GitShown& shown, const urnet::SidecarGitSnapshot& now) {
  std::string made = std::to_string(static_cast<int>(shown.page)) + "\n" + shown.about + "\n";
  if (now.can_change) made += "changes\n";
  if (IsGitQuestion(shown.page) && now.ask) {
    made += now.ask->host_name + "\n" + now.ask->repository_name + "\n";
    if (now.ask->fingerprint) made += GitFingerprintText(*now.ask->fingerprint);
    return made;
  }
  if (shown.page == GitPage::KeySteps && now.new_key)
    return made + Of(*now.new_key) + "\n" + now.notice_id + "\n" + now.notice_host_name;
  if (shown.page == GitPage::Key || shown.page == GitPage::RemoveKey) {
    if (const auto* key = KeyOf(now, shown.about)) made += Of(*key);
  } else if (shown.page == GitPage::Repository) {
    if (const auto* repository = RepositoryOf(now, shown.about)) made += Of(*repository);
  } else if (shown.page == GitPage::Host || shown.page == GitPage::RemoveHost) {
    if (const auto* host = HostOf(now, shown.about)) made += Of(*host);
  }
  return made;
}

}  // namespace

GitSheet::GitSheet(Gtk::Widget& over, Acts acts)
    : LiveSheet(over, {}, [this] { acts_.left(shown_.page); }), acts_(std::move(acts)) {
  column().append(body_);
  column().append(notice_);
  SetFoot(foot_);
}

void GitSheet::Show(const GitShown& shown, const Snapshot& now) {
  shown_ = shown;
  now_ = now;
  busy_ = !now.act_id.empty();
  if (std::string made = MadeOf(shown, now); made != made_) {
    made_ = std::move(made);
    making_ = true;
    Make();
    making_ = false;
  }
  // a question can't be left while its answer is on the way
  SetHeld(busy_ && IsGitQuestion(shown.page));
  // what became of the form's own act, where it wasn't done
  const std::string refusal =
      now.notice_id == urnet::SidecarGitNoticeRefused ? now.refusal_id : std::string();
  const bool inField = key_ && key_->ShowRefusal(refusal);
  notice_.Show(shown.page == GitPage::KeySteps || inField || GitNoticeIsDone(now.notice_id)
                   ? std::string()
                   : GitNoticeWords(now));
  if (email_) ShowAddress();
  if (keys_) DrawKeys(now);
  DrawCloud();
  ShowFoot();
}

void GitSheet::Edited() {
  if (making_) return;
  if (email_) ShowAddress();
  ShowFoot();
}

void GitSheet::Make() {
  const Snapshot& now = now_;
  // what the last page asked to be read is over, and its title goes back over the column
  if (!said_.empty() && foot_.primary()) SetAccept(*foot_.primary(), {}, true);
  said_.clear();
  name_ = email_ = added_ = nullptr;
  emailNote_ = nullptr;
  makes_ = nullptr;
  cloud_ = nullptr;
  makesRow_ = nullptr;
  if (key_) body_.remove(*key_);
  key_.reset();
  keys_ = nullptr;
  replaces_.clear();
  fingerprint_.clear();
  host_.clear();
  while (auto* child = body_.get_first_child()) body_.remove(*child);

  const auto newKey = [&](const std::string& name) {
    key_ = std::make_unique<KeyForm>(name, [this] { Edited(); });
    body_.append(*key_);
  };
  switch (shown_.page) {
    case GitPage::None:
      break;
    case GitPage::OwnConnection:
    case GitPage::HostKey:
    case GitPage::UnknownQuestion:
      MakeQuestion(now);
      break;
    case GitPage::FirstKey:
      SetHeading(T_("git_key_first", "First, an SSH key"));
      body_.append(*MakeParagraph(
          Format(T_("git_key_first_note", "{} opens with an SSH key, and you have none yet."),
                 InSentence(Shown(now.ask ? now.ask->repository_name : std::string())))));
      newKey({});
      break;
    case GitPage::WhichKey:
    case GitPage::RepositoryKey:
      MakeKeys(now);
      break;
    case GitPage::KeySteps:
      SetHeading(T_("git_key_steps", "Add to a host"));
      if (now.new_key)
        MakeSteps(*now.new_key, now, now.notice_host_name,
                  now.notice_id == urnet::SidecarGitNoticeKeyReplaced);
      break;
    case GitPage::Person:
      MakePerson(now);
      break;
    case GitPage::AddKey:
      SetHeading(T_("git_key_add", "Add an SSH key"));
      newKey({});
      break;
    case GitPage::ReplaceKey:
      SetHeading(T_("git_key_replace", "Replace key"));
      replaces_ = shown_.about;
      if (const Key* key = KeyOf(now, shown_.about)) newKey(key->name);
      break;
    case GitPage::Key:
      if (const Key* key = KeyOf(now, shown_.about)) MakeKey(*key, now);
      break;
    case GitPage::RemoveKey:
      if (const Key* key = KeyOf(now, shown_.about)) {
        MakeRemove(T_("git_key_remove_ask", "Remove this SSH key?"),
                   T_("git_key_remove_note",
                      "It goes from all your devices. Its public half stays at each host until "
                      "you remove it there."),
                   false, ValuesOf(key->repository_names));
      }
      break;
    case GitPage::AddRepository:
    case GitPage::AddHost:
      MakeAdd(shown_.page == GitPage::AddRepository);
      break;
    case GitPage::Repository:
      if (const Repository* repository = RepositoryOf(now, shown_.about))
        MakeRepository(*repository, now);
      break;
    case GitPage::RemoveRepository:
      MakeRemove(T_("git_repository_remove_ask", "Remove this repository?"),
                 T_("git_repository_remove_note",
                    "It stays at its host. An agent asks you again before it uses it."),
                 true, {shown_.about},
                 T_("git_repository_remove_copies",
                    "A copy in an open session stays there until you close or delete the "
                    "session."));
      break;
    case GitPage::Host:
      if (const Host* host = HostOf(now, shown_.about)) MakeHost(*host);
      break;
    case GitPage::RemoveHost:
      if (const Host* host = HostOf(now, shown_.about)) {
        MakeRemove(T_("git_host_remove_ask", "Remove this host?"),
                   T_("git_host_remove_note", "You compare its key again when you add it back."),
                   false, ValuesOf(host->repository_names));
      }
      break;
  }
}

void GitSheet::Say(const std::string& words) {
  body_.append(*MakeParagraph(words));
  said_ += words + "\n";
}

void GitSheet::SayExact(const std::string& text) {
  body_.append(*MakeCode(text));
  said_ += text + "\n";
}

// ---- what is asked on the way -----------------------------------------------------------

void GitSheet::MakeQuestion(const Snapshot& now) {
  const std::string host = now.ask ? now.ask->host_name : std::string();
  host_ = host;
  if (shown_.page == GitPage::OwnConnection) {
    SetHeading(T_("git_own_ask", "Connect directly?"));
    Say(Format(T_("git_own_note",
                  "Only this device’s own connection reaches git at {}. The host may then see "
                  "this device’s own internet address."),
               InSentence(Shown(host))));
    return;
  }
  if (shown_.page == GitPage::UnknownQuestion) {
    SetHeading(T_("git_title", "Git and sign-ins"));
    body_.append(*MakeParagraph(GitRefusalWords(urnet::SidecarGitRefusedCantRead)));
    return;
  }
  // the key a host shows for the first time, whole: comparing it is what makes the host the
  // right one, and the yes names the key that was on screen
  SetHeading(T_("git_host_key_ask", "Compare the host’s key"));
  Say(Format(T_("git_host_key_note",
                "{} shows this key for the first time. Compare it with the one on the host’s own "
                "page, or ask who runs the host."),
             InSentence(Shown(host))));
  if (!now.ask || !now.ask->fingerprint) return;
  fingerprint_ = now.ask->fingerprint->text;
  body_.append(*MakeSectionTitle(Format(T_("git_host_key_of", "{} fingerprint"),
                                        InSentence(Shown(now.ask->fingerprint->type_name)))));
  said_ += now.ask->fingerprint->type_name + "\n";
  SayExact(Shown(fingerprint_));
}

void GitSheet::MakeKeys(const Snapshot& now) {
  SetHeading(T_("git_key_choose", "Choose a key"));
  body_.append(*MakeCode(Shown(shown_.page == GitPage::RepositoryKey ? shown_.about
                               : now.ask                             ? now.ask->repository_name
                                                                     : std::string())));
  keys_ = Gtk::make_managed<KeyedGroup>();
  body_.append(*keys_);
}

void GitSheet::DrawKeys(const Snapshot& now) {
  std::vector<const Key*> keys;
  std::vector<std::string> names;
  for (const Key& key : ValuesOf(now.keys)) {
    if (key.unread) continue;
    keys.push_back(&key);
    names.push_back(key.key);
  }
  const Repository* repository =
      shown_.page == GitPage::RepositoryKey ? RepositoryOf(now, shown_.about) : nullptr;
  keys_->Show(names, [&](Row& row, size_t index) {
    const Key& key = *keys[index];
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(GitKeyName(key));
    row.SetNote(key.fingerprint ? GitFingerprintText(*key.fingerprint) : std::string());
    row.SetChoice(repository && repository->key_key == key.key);
    row.OnPress([this, id = key.key, name = repository ? repository->name : std::string()] {
      if (busy_) return;
      acts_.act([id, name](const Controller& c) {
        if (name.empty()) {
          c.chooseKey(id);
        } else {
          c.setRepositoryKey(name, id);
        }
      });
    });
    row.set_sensitive(!busy_);
  });
}

// ---- the forms --------------------------------------------------------------------------

void GitSheet::MakePerson(const Snapshot& now) {
  using Kind = account::LineField::Kind;
  SetHeading(T_("git_person", "Name and address"));
  body_.append(*MakeNote(T_("git_person_note",
                            "Your agents’ commits carry this name and address. Everyone who can "
                            "read a repository sees them.")));
  const auto& offered = now.person ? now.person : now.suggested;
  const auto field = [this](const Glib::ustring& label, Kind kind, const std::string& text) {
    auto* made = Gtk::make_managed<account::LineField>(label, kind);
    made->Fill(text);
    made->onEdit = [this](const std::string&) { Edited(); };
    made->onEnter = [this] { SavePerson(); };
    body_.append(*made);
    return made;
  };
  name_ = field(T_("name_label", "Name"), Kind::Text, offered ? offered->name : std::string());
  email_ =
      field(T_("site_app_email", "Email"), Kind::Email, offered ? offered->email : std::string());
  emailNote_ = MakeNote(T_("git_person_mail",
                           "Git hosts send a check to this address, so it must receive mail."));
  body_.append(*emailNote_);
  makesAddress_ = true;
  makes_ = Gtk::make_managed<Group>();
  makesRow_ = Gtk::make_managed<Row>(T_("git_make_address", "Make this address in Burner"));
  makesRow_->ShowWhole();
  makes_->Add(*makesRow_);
  body_.append(*makes_);
  body_.child_focus(Gtk::DirectionType::TAB_FORWARD);
}

// What is known is of the offered address alone, so it says nothing of another one.
void GitSheet::ShowAddress() {
  const std::string address =
      now_.suggested && IsOfferedAddress(email_->text(), now_.suggested->email) ? now_.address_id
                                                                                : std::string();
  const bool notReady = address == urnet::SidecarGitAddressNotReady;
  email_->SetWrong(notReady,
                   T_("git_address_not_ready", "This address can’t receive mail yet."));
  emailNote_->set_visible(!notReady);
  makes_->set_visible(address == urnet::SidecarGitAddressFree);
  makesRow_->SetSwitch(makesAddress_, [this](bool on) { makesAddress_ = on; });
}

void GitSheet::SavePerson() {
  if (busy_ || !canSend_) return;
  acts_.act([name = name_->text(), email = email_->text(), makes = makesAddress_](
                const Controller& c) { c.setPerson(name, email, makes); });
}

void GitSheet::MakeAdd(bool repository) {
  SetHeading(repository ? T_("git_repository_add", "Add a repository")
                        : T_("git_host_add", "Add a host"));
  body_.append(*MakeNote(
      repository ? T_("git_repositories_note",
                      "Your agents can read a repository on this list without asking. Each push "
                      "still asks you.")
                 : T_("git_hosts_note",
                      "You compare a host’s key once. After that, a host that shows another key "
                      "is refused.")));
  added_ = Gtk::make_managed<account::LineField>(
      repository ? T_("git_address", "SSH address") : T_("git_host", "Host"),
      account::LineField::Kind::Address);
  added_->SetPlaceholder(repository ? kAddressForm : kHostForm);
  added_->onEdit = [this](const std::string&) { Edited(); };
  added_->onEnter = [this] { Add(); };
  body_.append(*added_);
  body_.child_focus(Gtk::DirectionType::TAB_FORWARD);
}

// The controller asks for the rest, one thing at a time.
void GitSheet::Add() {
  if (busy_ || !canSend_) return;
  acts_.act([text = added_->text(),
             repository = shown_.page == GitPage::AddRepository](const Controller& c) {
    if (repository) {
      c.addRepository(text, "");
    } else {
      c.addHost(text);
    }
  });
}

void GitSheet::SendKey() {
  if (!busy_ && canSend_) key_->Send(replaces_, acts_.act);
}

// ---- one key, one repository, one host --------------------------------------------------

// How a key gets to its host: the public half to copy, and where it goes. The host's page is
// the host's own, in the person's browser.
void GitSheet::MakeSteps(const Key& key, const Snapshot& now, const std::string& host,
                         bool replaced) {
  body_.append(
      *MakeParagraph(T_("git_key_step_copy", "1. Copy the public key. It’s no secret.")));
  body_.append(*MakeCode(Shown(key.public_line)));
  body_.append(*MakeActions({{T_("copy", "Copy"), [this, line = key.public_line] {
                                CopyText(*this, line);
                              }}}));
  body_.append(*MakeParagraph(
      host.empty()
          ? std::string(T_("git_key_step_open",
                           "2. Open the SSH keys page of your account at the host."))
          : Format(T_("git_key_step_open_at", "2. Open the SSH keys page of your account at {}."),
                   InSentence(Shown(host)))));
  auto* pages = Gtk::make_managed<Group>();
  bool any = false;
  for (const Host& one : ValuesOf(now.hosts)) {
    if (one.keys_page_url.empty() || (!host.empty() && one.name != host)) continue;
    auto* row = Gtk::make_managed<Row>(Shown(one.name));
    row->ShowWhole();
    row->SetGo();
    row->OnPress([url = one.keys_page_url] { ext_launch::OpenUri(url); });
    pages->Add(*row);
    any = true;
  }
  if (any) body_.append(*pages);
  body_.append(*MakeParagraph(
      T_("git_key_step_paste", "3. Add a new key there, paste this one, and save.")));
  if (replaced)
    body_.append(*MakeParagraph(
        T_("git_key_step_old", "4. Remove the old key there. It works until you do.")));
}

void GitSheet::MakeKey(const Key& key, const Snapshot& now) {
  SetHeading(GitKeyName(key));
  if (const std::string line = GitKeyLine(key); !line.empty())
    body_.append(*MakeParagraph(line));
  if (key.unread) return;
  FactsCard::Facts facts;
  if (key.fingerprint)
    facts.push_back({T_("git_fingerprint", "Fingerprint"), GitFingerprintText(*key.fingerprint)});
  if (key.saved_at_millis > 0)
    facts.push_back({T_("git_added_at", "Added"), AgoText(key.saved_at_millis)});
  if (const auto& opens = ValuesOf(key.repository_names); !opens.empty())
    facts.push_back({T_("git_opens", "Opens"), Lines(opens)});
  auto* card = Gtk::make_managed<FactsCard>();
  card->Show(facts);
  body_.append(*card);
  if (key.brought)
    body_.append(*MakeNote(T_("git_key_brought",
                              "You brought this key, so it may be in use elsewhere too.")));
  body_.append(*MakeSectionTitle(T_("git_key_steps", "Add to a host")));
  MakeSteps(key, now, {}, false);
}

void GitSheet::MakeRepository(const Repository& repository, const Snapshot& now) {
  SetHeading(T_("programs_repository", "Repository"));
  if (!repository.blocked_id.empty())
    body_.append(*MakeParagraph(GitRefusalWords(repository.blocked_id, repository.host_name)));
  body_.append(*MakeCode(Shown(repository.address)));
  auto* group = Gtk::make_managed<Group>();
  auto* key = Gtk::make_managed<Row>(T_("git_key", "SSH key"));
  key->SetNote(Shown(repository.key_name));
  const bool chooses =
      now.can_change && Find(ValuesOf(now.keys), [](const Key& one) { return !one.unread; });
  if (chooses) {
    key->SetGo();
    key->OnPress([this] { acts_.open(GitPage::RepositoryKey, shown_.about); });
  }
  group->Add(*key);
  if (repository.allowed_at_millis > 0) {
    auto* added = Gtk::make_managed<Row>(T_("git_added_at", "Added"));
    added->SetValue(AgoText(repository.allowed_at_millis));
    group->Add(*added);
  }
  if (repository.cloud_computers || now.can_change) {
    auto* cloud = Gtk::make_managed<Row>(
        T_("git_repository_cloud", "Agents on your cloud computers too"));
    cloud->ShowWhole();
    cloud->SetNoteLines(-1);
    cloud->SetNote(T_("git_repository_cloud_note",
                      "Your SSH key never leaves your devices: one of them signs, so one has to "
                      "be online. What agents read in the cloud can reach the internet. Each push "
                      "still asks you."));
    group->Add(*cloud);
    cloud_ = cloud;
    DrawCloud();
  }
  body_.append(*group);
  body_.append(*MakeNote(T_("git_repositories_note",
                            "Your agents can read a repository on this list without asking. Each "
                            "push still asks you.")));
}

// The switch shows what the list has and never the press alone. Letting them in asks first,
// ending it doesn't: the core takes the call for the person's yes.
void GitSheet::DrawCloud() {
  const Repository* repository = RepositoryOf(now_, shown_.about);
  if (!cloud_ || !repository) return;
  cloud_->SetSwitch(repository->cloud_computers, [this, name = shown_.about](bool allowed) {
    if (allowed) DrawCloud();  // it turns once the question is answered
    if (allowed) return AskCloud();
    acts_.act([name](const Controller& c) { c.setRepositoryCloudComputers(name, false); });
  });
  cloud_->SetSaving(busy_);
  cloud_->set_sensitive(now_.can_change);
}

void GitSheet::AskCloud() {
  const Repository* repository = RepositoryOf(now_, shown_.about);
  if (busy_ || !now_.can_change || !repository) return;
  Confirm(*this,
          {T_("approval_act_git_repository_use", "Use a git repository"),
           Shown(repository->name) + "\n\n" +
               T_("approval_note_does_git_cloud",
                  "Agents on your cloud computers can read this repository from now on. What "
                  "they read there can reach the internet."),
           T_("turn_on", "Turn on")},
          [this, alive = std::weak_ptr<bool>(alive_), name = repository->name,
           address = repository->address] {
            if (alive.expired()) return;
            // the yes is for the repository that was asked about, where it can still be given
            const Repository* asked = RepositoryOf(now_, name);
            if (busy_ || !now_.can_change || !asked || asked->address != address) return;
            acts_.act([name](const Controller& c) { c.setRepositoryCloudComputers(name, true); });
          });
}

void GitSheet::MakeHost(const Host& host) {
  SetHeading(Shown(host.name));
  body_.append(*MakeParagraph(GitHostLine(host)));
  FactsCard::Facts facts;
  std::string fingerprints;
  for (const auto& fingerprint : ValuesOf(host.fingerprints))
    fingerprints += (fingerprints.empty() ? "" : "\n") + GitFingerprintText(fingerprint);
  if (!fingerprints.empty())
    facts.push_back({T_("git_fingerprint", "Fingerprint"), fingerprints});
  if (const auto& names = ValuesOf(host.repository_names); !names.empty())
    facts.push_back({T_("git_repositories", "Repositories"), Lines(names)});
  if (!facts.empty()) {
    auto* card = Gtk::make_managed<FactsCard>();
    card->Show(facts);
    body_.append(*card);
  }
  if (host.own_connection) {
    body_.append(
        *MakeNote(T_("git_own_used", "Reached by this device’s own connection.")));
  } else if (host.needs_own_connection) {
    body_.append(*MakeNote(GitRefusalWords(urnet::SidecarGitRefusedOwnConnection)));
  }
}

// Asks before a thing goes, with what stops opening without it. `isItself` says that the
// names are of the thing itself, and `after` what stays.
void GitSheet::MakeRemove(const Glib::ustring& ask, const Glib::ustring& note, bool isItself,
                          const std::vector<std::string>& names, const Glib::ustring& after) {
  SetHeading(ask);
  Say(note);
  if (!names.empty()) {
    if (!isItself) Say(T_("git_stops_opening", "This stops opening:"));
    SayExact(Lines(names));
  }
  if (!after.empty()) Say(after);
}

// ---- the foot ---------------------------------------------------------------------------

void GitSheet::ShowFoot() {
  const Snapshot& now = now_;
  const FootButton cancel{
      ButtonKind::Secondary,
      {T_("cancel", "Cancel"), [this] { close(); }, false, !(busy_ && IsGitQuestion(shown_.page))}};
  const auto act = [this](const Glib::ustring& label, std::function<void()> run,
                          bool enabled = true, bool danger = false) {
    return FootButton{ButtonKind::Primary, {label, std::move(run), danger, enabled && !busy_},
                      busy_};
  };
  const auto done = [this] {
    return FootButton{ButtonKind::Secondary, {T_("done", "Done"), [this] { close(); }}};
  };
  const auto opens = [this](const Glib::ustring& label, GitPage page, bool danger) {
    return FootButton{
        ButtonKind::Secondary,
        {label, [this, page] { acts_.open(page, shown_.about); }, danger, !busy_}};
  };
  const auto removes = [&](GitPage page) { return opens(T_("remove", "Remove"), page, true); };
  // the yes waits for the end of what is said
  const auto agrees = [this](std::function<void()> run) {
    return [this, run = std::move(run)] {
      if (isRead()) run();
    };
  };

  std::vector<FootButton> buttons = {cancel};
  switch (shown_.page) {
    case GitPage::None:
      break;
    case GitPage::OwnConnection:
      buttons.push_back(act(T_("hotspot_proxy_allow", "Allow"), agrees([this, host = host_] {
                              acts_.act([host](const Controller& c) { c.allowOwnConnection(host); });
                            })));
      break;
    case GitPage::HostKey:
      buttons.push_back(act(T_("git_host_key_yes", "It matches"),
                            agrees([this, shown = fingerprint_] {
                              acts_.act([shown](const Controller& c) { c.confirmHost(shown); });
                            }),
                            !fingerprint_.empty()));
      break;
    case GitPage::UnknownQuestion:
      buttons = {{ButtonKind::Secondary, {T_("got_it", "Got it"), [this] { close(); }}}};
      break;
    case GitPage::WhichKey:
    case GitPage::RepositoryKey:
      break;
    case GitPage::KeySteps:
      buttons = {{ButtonKind::Primary, {T_("done", "Done"), [this] { close(); }}}};
      break;
    case GitPage::Person:
      canSend_ = HasText(name_->text().c_str()) && HasText(email_->text().c_str());
      buttons.push_back(act(T_("save", "Save"), [this] { SavePerson(); }, canSend_));
      break;
    case GitPage::AddRepository:
    case GitPage::AddHost:
      canSend_ = HasText(added_->text().c_str());
      buttons.push_back(act(T_("add", "Add"), [this] { Add(); }, canSend_));
      break;
    case GitPage::FirstKey:
    case GitPage::AddKey:
    case GitPage::ReplaceKey:
      canSend_ = key_ && key_->canSend();
      buttons.push_back(act(!replaces_.empty()         ? T_("git_key_replace", "Replace key")
                            : key_ && key_->brings()   ? T_("add", "Add")
                                                        : T_("git_key_make", "Make a key"),
                            [this] { SendKey(); }, canSend_));
      break;
    case GitPage::Key: {
      const Key* key = KeyOf(now, shown_.about);
      buttons = {done()};
      if (!key || !now.can_change) break;
      buttons = {removes(GitPage::RemoveKey)};
      if (!key->unread)
        buttons.push_back(opens(T_("git_key_replace", "Replace key"), GitPage::ReplaceKey, false));
      break;
    }
    case GitPage::Repository:
      buttons = {now.can_change ? removes(GitPage::RemoveRepository) : done()};
      break;
    case GitPage::Host: {
      const Host* host = HostOf(now, shown_.about);
      buttons = {host && now.can_change && !host->known ? removes(GitPage::RemoveHost) : done()};
      break;
    }
    case GitPage::RemoveKey:
    case GitPage::RemoveRepository:
    case GitPage::RemoveHost:
      buttons.push_back(act(T_("remove", "Remove"),
                            agrees([this, page = shown_.page, about = shown_.about] {
                              acts_.act([page, about](const Controller& c) {
                                if (page == GitPage::RemoveKey) {
                                  c.removeKey(about);
                                } else if (page == GitPage::RemoveHost) {
                                  c.removeHost(about);
                                } else {
                                  c.removeRepository(about);
                                }
                              });
                            }),
                            true, true));
      break;
  }
  foot_.Show(buttons);
  if (!said_.empty() && foot_.primary()) SetAccept(*foot_.primary(), said_, !busy_);
}

}  // namespace urnw::sidecar::bot
