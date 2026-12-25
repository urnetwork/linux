// Who is in a group of the Team's access policy (TM6): its people, whom a person adds and takes
// out. It is the same draft as the access rules' (TM7), so it is reviewed and saved with them.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamRuleEditor.hpp"
#include "sidecar/account/TeamRuleWords.hpp"
#include "sidecar/account/TeamRulesChange.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamGroupViewController;
using Snapshot = urnet::SidecarTeamGroupSnapshot;
using Person = urnet::SidecarTeamGroupPersonRow;

// Why nobody can be added or taken out here.
std::string EditReason(const std::string& id) {
  return id == urnet::SidecarTeamRuleProblemDirectory
             ? T_("team_rule_bad_directory", "Your identity provider keeps this group.")
             : TeamReason(id);
}

class TeamGroupScreen : public ListScreen<Controller, Snapshot, Person> {
 public:
  explicit TeamGroupScreen(const ScreenContext& context)
      : ListScreen(context, T_("team_role_group_people", "Who is in this group")),
        adding_(*this),
        change_(*this, RulesChangeSheet::CallsOf<Controller>(
                           [this](std::function<void(const Controller&)> action) {
                             Act(std::move(action));
                           },
                           // a problem of a rule names what it is about itself
                           [](const std::string&) { return std::string(); })) {
    head().AddBlock(read());
    head().AddCard(gone_);
    why_ = head().AddNote({});
    search_ = MakeSearch(T_("team_group_search", "Search people"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setQuery(query); });
                         });
    head().AddBlock(*search_);
    none_ = head().AddNote({});
    list().MakeCards([this](Row& row, const Person& person) {
      row.SetTitle(PersonName(person.email));
      row.SetNote(JoinFacts(
          {MarkWords(person.mark_id), person.me ? T_("team_people_you", "You") : "",
           PersonId(person.email, person.member_id),
           person.gone ? T_("team_rule_person_gone", "Not in the team anymore") : "",
           AddressWords(person.address_id)}));
      row.SetNoteLines(-1);
      if (!may_) {
        row.SetValue({});
      } else if (person.mark_id.empty()) {
        row.SetAction({T_("remove", "Remove"), [this, key = person.key] {
                         Act([key](const Controller& c) { c.removePerson(key); });
                       }});
      } else {
        row.SetAction({T_("burner_undo", "Undo"), [this, key = person.key] {
                         Act([key](const Controller& c) { c.undoPerson(key); });
                       }});
      }
    });
    Open([group = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamGroupViewController(api, group);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadWords words =
        TeamAccessReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "");
    const bool shown = snapshot && ReadViewFor(snapshot, words).body == ReadBody::Content;
    const bool has = shown && snapshot->role;
    const bool may = has && snapshot->edit_reason_id.empty();
    const bool turned = may != may_;
    may_ = may;
    ShowRows(snapshot, words);
    // the rows that stay have their buttons, or lose them
    if (turned) {
      list().RedrawRows();
      SetBarAction(may ? MakeIconButton("list-add-symbolic", T_("team_group_add", "Add people"),
                                        [this] { AddPeople(); })
                       : nullptr);
    }
    if (has) SetTitle(ChoiceTitle(*snapshot->role));
    gone_.Show(shown && !has ? T_("team_role_gone", "The policy doesn’t have this any more.") : "");
    const std::string why = has ? EditReason(snapshot->edit_reason_id) : std::string();
    why_->set_text(why);
    why_->set_visible(!why.empty());
    const int64_t total = has && snapshot->list ? snapshot->list->total_count : 0;
    search_->set_visible(has &&
                         (!snapshot->query.empty() || KitSettings().mediumCount < total));
    none_->set_visible(has && total == 0);
    none_->set_text(has && !snapshot->query.empty()
                        ? T_("bot_agents_no_match", "Nothing here matches.")
                        : T_("team_group_empty", "Nobody is in this group."));
    ShowAdding(snapshot);
    ShowDraft(shown ? snapshot : nullptr);
    change_.Show(snapshot ? snapshot->change : std::nullopt);
  }

  void AddPeople() {
    PartsSheet::Asks asks;
    asks.title = T_("team_group_add", "Add people");
    asks.search = T_("team_group_search", "Search people");
    asks.onSearch = [this](const std::string& query) {
      Act([query](const Controller& c) { c.setChoices(query); });
    };
    asks.onAdd = [this](const std::string& email) {
      Act([email](const Controller& c) { c.addPerson(email); });
    };
    adding_.Open(std::move(asks));
    Act([](const Controller& c) { c.setChoices(""); });
    ShowAdding(nullptr);
  }

 private:
  void ShowAdding(const Snapshot* snapshot) {
    static const std::optional<urnet::SidecarTeamRulePartList> kNone;
    if (!snapshot) {
      adding_.Show({kNone, kNone, false, "", ""});
      return;
    }
    // who is in it already stands on the page
    adding_.Show({kNone, snapshot->choices, snapshot->more_choices,
                  T_("team_group_none", "Everyone in the team is in it already, or nobody matches."),
                  snapshot->problem ? ProblemWords(*snapshot->problem) : std::string()});
  }

  void ShowDraft(const Snapshot* snapshot) {
    const int64_t edits = snapshot && snapshot->draft ? snapshot->draft->edit_count : 0;
    if (edits <= 0) {
      ShowFoot({});
      return;
    }
    const std::string& reason = snapshot->draft->review_reason_id;
    ShowFoot(DraftFoot(*this, edits, reason,
                       [this] { Act([](const Controller& c) { c.discardDraft(); }); },
                       [this] { Act([](const Controller& c) { c.review(); }); }),
             DraftWords(edits, snapshot->draft->conflict_count, reason));
  }

  bool may_ = false;
  MessageCard gone_;
  Gtk::Label* why_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  PartsSheet adding_;
  RulesChangeSheet change_;
};

#ifdef UR_DEVELOPER_SHELL
Person SamplePerson(const char* email, const char* mark = "") {
  Person person;
  person.key = person.member_id = person.email = email;
  person.mark_id = mark;
  return person;
}

// The page with its sheet open, as the person's press opens it.
class AddingPeople : public TeamGroupScreen {
 public:
  using TeamGroupScreen::AddPeople;
  using TeamGroupScreen::TeamGroupScreen;
};

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample, bool adds = false) {
    areas.AddPreview(name, {Section::Account, {}, [sample, adds](const ScreenContext& context) {
                              auto* screen = Gtk::make_managed<AddingPeople>(context);
                              screen->ShowSample(sample);
                              if (adds) {
                                screen->AddPeople();
                                screen->ShowSample(sample);
                              }
                              return static_cast<Screen*>(screen);
                            }});
  };
  Snapshot sample;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.role = urnet::SidecarTeamAccessChoice{};
  sample.role->key = "group:design";
  sample.role->kind_id = urnet::SidecarTeamAccessGroup;
  sample.role->name = "design";
  sample.draft = urnet::SidecarTeamRulesDraftState{};
  Snapshot empty = sample;
  SampleRows(empty.list, empty.rows, urnet::SidecarTeamGroupPersonRowList{});
  add("team-group-empty", empty);
  urnet::SidecarTeamGroupPersonRowList people = {
      SamplePerson("ana@northwind.example"),
      SamplePerson("sam@northwind.example", urnet::SidecarTeamRulesMarkAdded),
      SamplePerson("lee@northwind.example", urnet::SidecarTeamRulesMarkRemoved)};
  people[0].me = true;
  people[2].gone = true;
  SampleRows(sample.list, sample.rows, std::move(people));
  sample.draft->edit_count = 2;
  add("team-group", sample);
  Snapshot adds = sample;
  urnet::SidecarTeamRulePart choice;
  choice.text = choice.name = "kim@northwind.example";
  choice.kind_id = urnet::SidecarTeamRulePartPerson;
  adds.choices = urnet::SidecarTeamRulePartList{choice};
  add("team-group-add", adds, true);
  Snapshot directory = sample;
  directory.draft->edit_count = 0;
  directory.edit_reason_id = urnet::SidecarTeamRuleProblemDirectory;
  add("team-group-directory", directory);
}
#endif

}  // namespace

void AddTeamGroup(Areas& areas) {
  areas.AddScreen(kTeamGroup, MakesScreen<TeamGroupScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
