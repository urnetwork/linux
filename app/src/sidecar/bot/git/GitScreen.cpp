// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/git/GitScreen.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/git/GitWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarGitViewController;

// a group's last row, which adds one to it
constexpr const char* kAddKey = " add";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

ReadWords PageWords(const urnet::SidecarGitSnapshot* snapshot) {
  const std::string reason = snapshot && snapshot->read ? snapshot->read->error_id : std::string();
  const std::string failed =
      T_("load_failed", "Couldn't load. Check your connection and try again.");
  return {{}, failed, GitRefusalWords(reason)};
}

}  // namespace

GitScreen::GitScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("git_title", "Git and sign-ins"), std::move(link)),
      asksPerson_(context.route.argument == kGitPerson) {
  act_ = [this](std::function<void(const Controller&)> act) { Act(std::move(act)); };
  column().AddCard(notice_);
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });

  page_.SetUnder(0);
  page_.AddCard(off_);
  person_.SetTitle(T_("git_person", "Name and address"));
  person_.SetNoteLines(-1);
  personGroup_.Add(person_);
  page_.AddCard(personGroup_);
  page_.AddTitle(T_("git_keys", "SSH keys"));
  page_.AddCard(noKeys_);
  page_.AddCard(keys_);
  page_.AddNote(T_("git_keys_note", "One key works on all your devices. Agents never see it."));
  page_.AddTitle(T_("git_repositories", "Repositories"));
  page_.AddCard(noRepositories_);
  page_.AddCard(repositories_);
  page_.AddNote(T_("git_repositories_note",
                   "Your agents can read a repository on this list without asking. Each push "
                   "still asks you."));
  page_.AddTitle(T_("git_hosts", "Hosts"));
  page_.AddCard(hosts_);
  page_.AddNote(T_("git_hosts_note",
                   "You compare a host’s key once. After that, a host that shows another key is "
                   "refused."));
  unread_ = page_.AddNote({});
  column().AddBlock(page_);

  // the other credentials that an agent's tools use, each on the page that has it: they stay
  // whatever becomes of git
  column().AddTitle(T_("git_sign_ins", "Other sign-ins"));
  Group* others = column().AddGroup();
  const auto leads = [this, others](const Glib::ustring& name, const Route& to) {
    auto* row = Gtk::make_managed<Row>(name);
    row->SetGo();
    row->OnPress([this, to] { this->context().open(to); });
    others->Add(*row);
  };
  leads(T_("settings_connected_services", "Connected services"), Route{"connected_services"});
  leads(T_("git_provider_keys", "Provider keys"), ProviderKeysRoute());
  leads(T_("account_plans", "Plans"), PersonalPlansRoute());

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openGitViewController(api);
  });
}

void GitScreen::Draw(const Snapshot* snapshot) {
  now_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const ReadView view = ReadViewFor(snapshot, PageWords(snapshot));
  read_.Show(view);
  const bool content = snapshot && view.body == ReadBody::Content;
  page_.set_visible(content);
  if (content) DrawPage(*snapshot);

  // a form closes once what it asked for is done, and stays with its words where it wasn't
  const std::string notice = snapshot ? snapshot->notice_id : std::string();
  if (snapshot && !snapshot->act_id.empty()) heard_.clear();
  if (std::exchange(heard_, notice) != notice && GitNoticeIsDone(notice)) opened_ = {};
  if (content && snapshot->can_change && std::exchange(asksPerson_, false))
    opened_ = {GitPage::Person, {}};
  if (!content) opened_ = {};
  DrawSheet();

  // a sheet says itself what became of its act
  const bool says = snapshot && !sheet_ && !snapshot->new_key;
  notice_.Show(says ? GitNoticeWords(*snapshot) : std::string(),
               Action{T_("got_it", "Got it"),
                      [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
}

void GitScreen::DrawPage(const Snapshot& snapshot) {
  // everything can be read where nothing can be changed
  const bool changes = snapshot.can_change;
  off_.Show(GitRefusalWords(snapshot.off_id));

  person_.SetNote(snapshot.person
                      ? Shown(snapshot.person->name) + "\n" + Shown(snapshot.person->email)
                      : std::string(T_("git_person_none", "Not set")));
  if (!snapshot.person && !snapshot.ask_person_id.empty()) {
    person_.SetChip(T_("git_person_needed", "Needed"), Tone::Caution);
  } else if (changes) {
    person_.SetGo();
  } else {
    person_.SetValue({});
  }
  person_.OnPress(changes ? std::function<void()>([this] { OpenPage(GitPage::Person); })
                          : std::function<void()>());

  const auto show = [&](KeyedGroup& group, std::vector<std::string> names, GitPage page,
                        const Glib::ustring& add, GitPage addPage,
                        const std::function<void(Row& row, size_t index)>& draw) {
    const size_t count = names.size();
    if (changes) names.push_back(kAddKey);
    group.Show(names, [&](Row& row, size_t index) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (index == count) {
        row.SetTitle(add);
        row.SetGo();
        row.OnPress([this, addPage] { OpenPage(addPage); });
        return;
      }
      draw(row, index);
      row.SetGo();
      row.OnPress([this, page, name = names[index]] { OpenPage(page, name); });
      row.SetBusy(!snapshot.act_id.empty() && snapshot.act_key == names[index]);
    });
  };

  const auto& keys = ValuesOf(snapshot.keys);
  std::vector<std::string> names;
  for (const auto& key : keys) names.push_back(key.key);
  noKeys_.Show(keys.empty() ? GitRefusalWords(urnet::SidecarGitRefusedNoKey) : std::string());
  show(keys_, names, GitPage::Key, T_("git_key_add", "Add an SSH key"), GitPage::AddKey,
       [&](Row& row, size_t index) {
         const std::string line = GitKeyLine(keys[index]);
         row.SetTitle(GitKeyName(keys[index]));
         row.SetNote(!line.empty()             ? line
                     : keys[index].fingerprint ? GitFingerprintText(*keys[index].fingerprint)
                                               : std::string());
       });

  // the host and the path whole: two repositories differ at the end of the name
  const auto& repositories = ValuesOf(snapshot.repositories);
  names.clear();
  for (const auto& repository : repositories) names.push_back(repository.name);
  noRepositories_.Show(
      repositories.empty()
          ? std::string(T_("git_repositories_none",
                           "No repository yet. An agent asks you before it uses one."))
          : std::string());
  show(repositories_, names, GitPage::Repository, T_("git_repository_add", "Add a repository"),
       GitPage::AddRepository, [&](Row& row, size_t index) {
         row.SetTitle(Shown(repositories[index].name));
         row.SetNote(GitRefusalWords(repositories[index].blocked_id,
                                     repositories[index].host_name));
       });

  const auto& hosts = ValuesOf(snapshot.hosts);
  names.clear();
  for (const auto& host : hosts) names.push_back(host.name);
  show(hosts_, names, GitPage::Host, T_("git_host_add", "Add a host"), GitPage::AddHost,
       [&](Row& row, size_t index) {
         const auto& host = hosts[index];
         row.SetTitle(Shown(host.name));
         row.SetNote(host.needs_own_connection && !host.own_connection
                         ? GitRefusalWords(urnet::SidecarGitRefusedOwnConnection)
                         : GitHostLine(host));
       });

  unread_->set_visible(snapshot.unread_count > 0);
  SetWords(*unread_,
           Format(TN_("git_unread_count", "This version can’t read {} entry. Update URnetwork.",
                      "This version can’t read {} entries. Update URnetwork.",
                      static_cast<unsigned long>(snapshot.unread_count)),
                  CountText(snapshot.unread_count)));
}

// ---- what stands over the page ----------------------------------------------------------

void GitScreen::OpenPage(GitPage page, const std::string& about) {
  // what is said of the last act isn't said of this one
  Act([](const Controller& c) { c.dismissNotice(); });
  if (now_) {
    now_->notice_id.clear();
    now_->refusal_id.clear();
  }
  // one that was closed, and that nothing has let go of yet
  if (sheet_ && !sheet_->get_visible()) sheet_.reset();
  opened_ = {page, about};
  DrawSheet();
}

// Closed by the person. What was refused was read there.
void GitScreen::Left(GitPage page) {
  opened_ = {};
  Act([asked = IsGitQuestion(page)](const Controller& c) {
    if (asked) c.cancelAsk();
    c.dismissNotice();
  });
}

// One that went meanwhile, here or on another device, has nothing to show.
bool GitScreen::IsThere(const GitShown& shown) const {
  const auto has = [&](const auto& list, auto name) {
    return std::any_of(list.begin(), list.end(),
                       [&](const auto& one) { return name(one) == shown.about; });
  };
  switch (shown.page) {
    case GitPage::None:
      return false;
    case GitPage::Key:
    case GitPage::ReplaceKey:
    case GitPage::RemoveKey:
      return has(ValuesOf(now_->keys), [](const auto& one) { return one.key; });
    case GitPage::Repository:
    case GitPage::RepositoryKey:
    case GitPage::RemoveRepository:
      return has(ValuesOf(now_->repositories), [](const auto& one) { return one.name; });
    case GitPage::Host:
    case GitPage::RemoveHost:
      return has(ValuesOf(now_->hosts), [](const auto& one) { return one.name; });
    default:
      return true;
  }
}

void GitScreen::DrawSheet() {
  GitShown shown;
  if (now_)
    shown = GitShownNow(opened_, now_->ask ? &now_->ask->id : nullptr, now_->new_key.has_value());
  const bool shows = now_ && IsThere(shown);
  // closed by the person, and something else is asked before the end of that was heard of
  if (shows && sheet_ && !sheet_->get_visible() && !sheet_->isPage(shown)) sheet_.reset();
  Keep(
      sheet_, shows,
      [this] {
        return std::make_unique<GitSheet>(
            *this, GitSheet::Acts{act_,
                                  // from a button of the sheet, which its next page takes away
                                  [this](GitPage page, const std::string& about) {
                                    Glib::signal_idle().connect_once(sigc::track_object(
                                        [this, page, about] { OpenPage(page, about); }, *this));
                                  },
                                  [this](GitPage page) { Left(page); }});
      },
      [&](GitSheet& sheet) { sheet.Show(shown, *now_); });
}

#ifdef UR_DEVELOPER_SHELL
void GitScreen::ShowOver(const GitShown& shown, const std::string& brought) {
  opened_ = shown;
  DrawSheet();
  if (sheet_ && sheet_->keyForm() && !brought.empty()) {
    sheet_->keyForm()->ShowBrought(brought);
    sheet_->Show(shown, *now_);
  }
}
#endif

}  // namespace urnw::sidecar::bot
