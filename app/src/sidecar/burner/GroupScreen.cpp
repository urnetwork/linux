// A group (B16): its address, its people and the latest of its mail. Who manages it
// adds people (B17), removes them and deletes the group.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/MailRow.hpp"
#include "sidecar/burner/PeoplePicker.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Mail = urnet::SidecarMailGroupViewController;
using GroupSnapshot = urnet::SidecarMailGroupSnapshot;

Words Partial(const std::string&) {
  return {"burner_group_partial", "Some people couldn’t be added."};
}
Words Refusal(const std::string&) {
  return {"burner_unavailable", "Mail isn’t available right now."};
}

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

// Add people (B17).
class AddPeopleSheet : public Sheet {
 public:
  AddPeopleSheet(Gtk::Widget& over, std::function<void()> add)
      : Sheet(over, T_("burner_group_add_people", "Add people")) {
    column().append(picker_);
    said_ = MakeNote({});
    said_->set_margin(0);
    said_->set_visible(false);
    column().append(*said_);
    SetFoot({T_("burner_group_add_people", "Add people"), std::move(add)});
  }

  void Show(const GroupSnapshot& snapshot) {
    picker_.Show(snapshot.people, snapshot.people_list, snapshot.people_rows);
    const bool adding = snapshot.act == urnet::SidecarMailGroupActAdd;
    const bool offers = snapshot.people && snapshot.people->scope == urnet::SidecarMailPeopleTeam &&
                        snapshot.people->count > 0;
    const int64_t chosen = snapshot.people ? snapshot.people->chosen_count : 0;
    ShowSaid(*said_,
             adding ? TaskText(snapshot.task, {GroupUnconfirmed(), Partial}) : Glib::ustring());
    primary()->set_visible(offers);
    primary()->set_label(JoinFacts({T_("burner_group_add_people", "Add people"),
                                    chosen > 0 ? CountText(chosen) : std::string()}));
    const bool running = adding && Running(snapshot.task);
    SetButtonBusy(*primary(), running);
    primary()->set_sensitive(snapshot.can_add && !running);
  }
  PeoplePicker& picker() { return picker_; }

 private:
  PeoplePicker picker_;
  Gtk::Label* said_ = nullptr;
};

class GroupScreen : public Screen {
 public:
  explicit GroupScreen(const ScreenContext& context)
      : Screen(context, T_("burner_group", "Group")) {
    EnsureBurnerCss();
    said_ = column().AddNote({});
    said_->set_visible(false);
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 5);
    read_->OnRetry([this] { Act([](const Mail& group) { group.refresh(); }); });
    column().AddBlock(*read_);

    auto* card = page_->AddGroup();
    address_ = Gtk::make_managed<Row>();
    card->Add(*address_);
    people_ = Gtk::make_managed<TitleLine>("");
    page_->AddTitle(*people_);
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const Mail& group) { group.searchPersons(query); });
    });
    page_->AddBlock(*search_);
    persons_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*persons_);
    more_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const Mail& group) { group.loadMorePersons(); }); });
    page_->AddBlock(*more_);
    page_->AddTitle(T_("burner_folder_inbox", "Inbox"));
    mail_ = Gtk::make_managed<MailCard>();
    mail_->onOpen = [this](const std::string& key) {
      this->context().open({place::kMessage, key});
    };
    page_->AddCard(*mail_);
    auto* inbox = page_->AddGroup();
    all_ = Gtk::make_managed<Row>(T_("burner_category_open_inbox", "All its mail"));
    all_->OnPress([this] {
      this->context().open({place::kInbox, JoinParts({held_.address, held_.repo_id})});
    });
    inbox->Add(*all_);
  }

  void Connect() {
    group_ = &Hold<Mail, GroupSnapshot>(
        [address = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          Mail group = sidecar.openMailGroupViewController(api);
          if (group) group.showGroup(address);
          return group;
        },
        [this](const GroupSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const GroupSnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      SetMenu({});
      return;
    }
    // every snapshot is taken, for its lists are only what changed
    held_ = *snapshot;
    personRows_.Take(snapshot->person_list, snapshot->persons);
    mailRows_.Take(snapshot->mail_list, snapshot->mail);
    if (!snapshot->name.empty()) SetTitle(InSentence(snapshot->name));
    if (snapshot->deleted) {
      add_.Drop();
      ShowSaid(*said_, {});
      SetMenu({});
      drawnMenu_.Forget();
      read_->ShowMessage(T_("burner_group_deleted", "Group deleted"),
                         Action{T_("done", "Done"), [back = context().back] {
                                  const auto leave = back;
                                  leave();
                                }});
      return;
    }
    ReadWords words;
    words.empty = T_("burner_group_unavailable", "Group isn’t available.");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ViewOf(snapshot->read, words);
    read_->Show(view);
    // what adding came to is said where people are added
    ShowSaid(*said_, snapshot->people ? Glib::ustring()
                                      : TaskText(snapshot->task, {GroupUnconfirmed(), Refusal}));
    const bool manages =
        view.body == ReadBody::Content && snapshot->manages && snapshot->can_manage;
    if (drawnMenu_.Changes(manages)) {
      SetMenu(manages ? std::vector<Action>{{T_("burner_group_delete", "Delete group"),
                                             [this] { AskDelete(); }, true}}
                      : std::vector<Action>{});
    }
    address_->SetTitle(AddressText(snapshot->address));
    address_->ShowWhole();
    if (drawnAddress_.Changes(snapshot->address)) {
      address_->SetAction({T_("copy", "Copy"), [this] { CopyText(*this, held_.address); }});
    }
    people_->SetTitle(std::string(T_("burner_group_people_heading", "People")) + " " +
                      CountText(snapshot->person_count));
    people_->SetAction(manages
                           ? std::optional<Action>(Action{
                                 T_("burner_group_add_people", "Add people"),
                                 [this] { Act([](const Mail& group) { group.openAddPeople(); }); }})
                           : std::nullopt);
    DrawPersons();
    DrawMail();
    DrawAdd();
  }

 private:
  void Act(std::function<void(const Mail&)> act) {
    if (group_) group_->Act(std::move(act));
  }

  void DrawPersons() {
    search_->set_visible(held_.can_search_persons);
    std::vector<KeyedRows::Item> rows;
    for (const auto& person : personRows_.rows()) {
      const bool running = Running(held_.task) && held_.act == urnet::SidecarMailGroupActRemove &&
                           held_.act_member_id == person.key;
      const bool removes = person.can_remove && held_.can_manage && !running;
      rows.push_back(
          {person.key, std::to_string(person.version) + (running ? "r" : "") + (removes ? "m" : ""),
           [this, person, running, removes](Row& row) {
             row.SetTitle(PersonName(person));
             row.ShowWhole();
             row.SetNote(PersonLine(person));
             row.SetBusy(running);
             if (running) return;
             if (removes) {
               row.SetMenu({{T_("remove", "Remove"), [this, person] { AskRemove(person); }, true}});
             } else {
               row.SetValue("");
             }
           }});
    }
    persons_->Show(rows);
    more_->Show(personRows_.end());
  }

  void DrawMail() {
    mail_->Show(mailRows_.rows());
    const std::string state = held_.mail_read ? held_.mail_read->state : "unavailable";
    all_->SetNote(state == "empty" ? T_("burner_no_mail", "No mail here yet")
                  : state == "failed" || state == "unavailable" ? T_("load_failed",
                                                                     "Couldn't load. Check "
                                                                     "your connection and try "
                                                                     "again.")
                                                                : "");
    const auto& unread = held_.mail_unread;
    all_->SetGo(unread && (unread->count > 0 || unread->more) ? UnreadText(*unread)
                                                              : std::string());
  }

  // ---- what is asked once before it is done, of the group the person saw ----
  void AskDelete() {
    const std::string repo = held_.repo_id;
    Confirm(*this,
            {T_("burner_group_delete", "Delete group"),
             T_("burner_group_delete_line",
                "Its address stops receiving mail. Everyone keeps the mail they already have."),
             T_("burner_group_delete", "Delete group"), true},
            [this, repo, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Act([repo](const Mail& group) { group.delete_(repo); });
            });
  }

  void AskRemove(const urnet::SidecarMailPerson& person) {
    const std::string repo = held_.repo_id;
    Confirm(*this,
            {Format(T_("burner_group_remove_person_accessibility", "Remove {} from the group"),
                    PersonName(person)),
             T_("burner_group_remove_line",
                "Removing someone also ends their way in to the group’s mail."),
             T_("remove", "Remove"), true},
            [this, repo, key = person.key, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) {
                Act([key, repo](const Mail& group) { group.removePerson(key, repo); });
              }
            });
  }

  void DrawAdd() {
    if (!held_.people) {
      add_.Drop();
      return;
    }
    if (!add_.get()) {
      AddPeopleSheet& sheet =
          add_.Open([this] { Act([](const Mail& group) { group.closeAddPeople(); }); }, *this,
                    [this] { Act([](const Mail& group) { group.addChosen(); }); });
      PeoplePicker& picker = sheet.picker();
      picker.onChoose = [this](const std::string& member, bool chosen) {
        Act([member, chosen](const Mail& group) { group.choosePerson(member, chosen); });
      };
      picker.onSearch = [this](const std::string& query) {
        Act([query](const Mail& group) { group.searchPeople(query); });
      };
      picker.onMore = [this] { Act([](const Mail& group) { group.loadMorePeople(); }); };
      picker.onRefresh = [this] { Act([](const Mail& group) { group.refresh(); }); };
      picker.onTeam = [this] {
        add_.get()->close();
        OpenTeam(context());
      };
    }
    add_.get()->Show(held_);
  }

  ControllerHolder<Mail, GroupSnapshot>* group_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  GroupSnapshot held_;
  HeldRows<urnet::SidecarMailPerson> personRows_;
  HeldRows<urnet::SidecarMailRow> mailRows_;

  Gtk::Label* said_ = nullptr;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Row* address_ = nullptr;
  TitleLine* people_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows* persons_ = nullptr;
  MoreRows* more_ = nullptr;
  MailCard* mail_ = nullptr;
  Row* all_ = nullptr;
  SheetSlot<AddPeopleSheet> add_;
  Drawn<bool> drawnMenu_;
  Drawn<std::string> drawnAddress_;
};

}  // namespace

Screen* MakeGroup(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<GroupScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewGroup(const ScreenContext& context, const std::string& group) {
  auto* screen = Gtk::make_managed<GroupScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<GroupSnapshot>(group);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
