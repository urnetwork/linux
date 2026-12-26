// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/RepositoryAccess.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/RepoAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::storage {
namespace {

// Who has it: the person, or where the network has no address for them, their device.
std::string WhoText(const urnet::SidecarTeamProjectAccess& access) {
  return access.person_name.empty() && !access.device_name.empty()
             ? account::Outside(access.device_name)
             : account::PersonName(access.person_name);
}

}  // namespace

RepositoryAccess::RepositoryAccess(Gtk::Widget& over, Column& into, Act act)
    : act_(std::move(act)), end_(over) {
  into.AddCard(notice_);
  title_ = into.AddTitle(T_("approval_field_access", "Access"));
  into.AddBlock(read_);
  into.AddCard(shown_);
  elsewhere_ = into.AddNote({});
  who_ = into.AddTitle(T_("repo_access_who", "Who has access"));
  nobody_ = into.AddNote(T_("repo_access_nobody", "Nobody else has access."));
  into.AddCard(people_);
  Show(nullptr);
}

void RepositoryAccess::Open(const std::string& key, const std::string& name) {
  if (key == key_ && name == name_) return;
  key_ = key;
  name_ = name;
  act_([key, name](const Controller& c) { c.openPage(key, name); });
  if (key.empty()) Show(nullptr);
}

void RepositoryAccess::Show(const Snapshot* snapshot) {
  const Page* page = !key_.empty() && snapshot && snapshot->page && snapshot->page->key == key_
                         ? &*snapshot->page
                         : nullptr;
  // another controller, as after the sidecar was attached anew, has no page open
  if (!page && snapshot && !key_.empty())
    act_([key = key_, name = name_](const Controller& c) { c.openPage(key, name); });
  const std::string read = page ? page->read_id : std::string();
  const bool loads = read == urnet::SidecarReadLoading;
  const bool shows = read == urnet::SidecarReadContent;
  notice_.Show(shows && snapshot->notice ? account::RepoAccessNotice(*snapshot->notice) : "",
               Action{T_("got_it", "Got it"), [this] {
                        act_([](const Controller& c) { c.dismissNotice(); });
                      }});
  const std::string elsewhere =
      shows && !page->can_manage ? account::RepoAnsweredOn(page->answered_on_name) : "";
  const bool manages = shows && page->can_manage;
  title_->set_visible(loads || !elsewhere.empty() || (manages && page->can_show));
  ReadView view;
  view.body = loads ? ReadBody::Loading : ReadBody::Content;
  read_.Show(view);
  elsewhere_->set_text(elsewhere);
  elsewhere_->set_visible(!elsewhere.empty());

  shown_.Show(manages && page->can_show ? std::vector<std::string>{key_}
                                        : std::vector<std::string>{},
              [&](Row& row, size_t) {
                row.SetTitle(T_("storage_repository_for_team", "Show it to your team"));
                row.ShowWhole();
                row.SetNoteLines(-1);
                row.SetNote(page->shown
                                ? T_("storage_repository_for_team_note",
                                     "They can ask you for access.")
                                : T_("repo_access_show_note",
                                     "Your team then sees its name and that it’s yours."));
                row.SetSwitch(page->shown, [this](bool on) {
                  act_([on](const Controller& c) { c.setShown(on); });
                });
                row.SetBusy(page->is_changing);
              });
  static const std::vector<Access> none;
  const std::vector<Access>& people = manages ? ValuesOf(page->access) : none;
  who_->set_visible(manages);
  nobody_->set_visible(manages && people.empty());
  std::vector<std::string> keys;
  for (const Access& access : people) keys.push_back(access.key);
  people_.Show(keys, [&](Row& row, size_t at) { DrawAccess(row, people[at]); });
  ShowEnd(manages ? page : nullptr);
}

void RepositoryAccess::DrawAccess(Row& row, const Access& access) {
  row.ShowWhole();
  row.SetTitle(WhoText(access));
  row.SetNoteLines(-1);
  row.SetNote(JoinFacts(
      {account::RepoAccessText(access.access_id), account::RepoAccessEnd(access.until_millis),
       access.one_device ? Format(T_("repo_access_one_device", "Only on {}"),
                                  InSentence(account::Outside(access.device_name)))
                         : ""}));
  // it stays until the core says that it ended
  row.SetAction({T_("repo_access_end", "End access"),
                 [this, key = access.key] {
                   end_.Close();
                   act_([key](const Controller& c) { c.askEnd(key); });
                 },
                 true, !access.is_ending});
  row.SetBusy(access.is_ending);
}

void RepositoryAccess::ShowEnd(const Page* page) {
  if (!page || !page->end || !page->end->access) {
    end_.Close();
    endId_ = 0;
    return;
  }
  const int64_t id = page->end->id;
  if (id != endId_) end_.Close();
  endId_ = id;
  if (!end_.Open(Format(T_("repo_access_end_title", "End {0}’s access to {1}?"),
                        InSentence(WhoText(*page->end->access)),
                        InSentence(account::Outside(name_))),
                 [this] { act_([](const Controller& c) { c.cancelEnd(); }); }))
    return;
  end_.column().append(*MakeParagraph(
      T_("repo_access_end_line",
         "They get nothing new from it. What they already copied stays with them. To get access "
         "again, they have to ask you.")));
  end_.SetAct(T_("repo_access_end", "End access"), true);
  end_.ShowAct(true, false, [this, id] {
    act_([id](const Controller& c) { c.confirmEnd(id); });
  });
}

}  // namespace urnw::sidecar::storage
