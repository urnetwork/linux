// The Team's access rules (TM7): the changes that wait for another admin, the check of who
// reaches what, the switch for people's own Bot sessions, and the rules in the policy's
// order. A rule, a waiting change and the check open beside the list. What the policy's
// writers named stands as they wrote it.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamCheckPart.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamRulesViewController;
using Snapshot = urnet::SidecarTeamRulesSnapshot;
using Rule = urnet::SidecarTeamAccessRuleRow;
using Change = urnet::SidecarTeamAccessChange;
using RulesChange = urnet::SidecarTeamRulesChange;
using OwnSessions = urnet::SidecarTeamOwnSessions;

// What is open beside the list: the check, a rule by its key, or a waiting change by its.
constexpr const char* kCheck = "check";
constexpr const char* kRule = "rule ";
constexpr const char* kChange = "change ";

std::string After(const std::string& open, const std::string& start) {
  return open.compare(0, start.size(), start) == 0 ? open.substr(start.size()) : std::string();
}

// What keeps the switch from being changed here.
std::string OwnSessionsReason(const std::string& id) {
  if (id == urnet::SidecarTeamOwnSessionsEnclavesOff)
    return T_("team_rules_enclaves_off",
              "The network hasn’t turned on cloud computers, which this needs.");
  if (id == urnet::SidecarTeamRulesNoPolicy)
    return T_("team_rules_no_policy",
              "The policy that every team starts with allows this. It can be changed once the "
              "team has a policy of its own.");
  return TeamReason(id);
}

// What a change of the rules does, "" for one that this app has no words for, which nobody
// may confirm here.
std::string Effect(const RulesChange& change) {
  if (change.change_id == urnet::SidecarTeamRulesOwnSessionsOn)
    return T_("team_rules_own_sessions",
              "People can open their own Bot sessions on their other devices and cloud "
              "computers.");
  if (change.change_id == urnet::SidecarTeamRulesOwnSessionsOff)
    return T_("team_rules_own_sessions_off",
              "When this is off, a person can’t watch or steer a session that runs on another of "
              "their devices or cloud computers. Their devices still sync their own sessions, so "
              "they can read them and continue them there.");
  return {};
}

// Why nothing was saved.
std::string RefusedWords(const std::string& errorId) {
  if (errorId == urnet::SidecarTeamRulesErrorDevice)
    return T_("team_rules_not_here",
              "This device can’t save the team’s access rules. Use another device.");
  if (errorId == urnet::SidecarTeamErrorRole)
    return T_("team_reason_role", "Your role doesn’t include this.");
  if (errorId == urnet::SidecarTeamOwnSessionsEnclavesOff ||
      errorId == urnet::SidecarTeamRulesNoPolicy)
    return OwnSessionsReason(errorId);
  if (errorId == urnet::SidecarViewNotBuilt) return T_("coming_soon", "Coming soon");
  return T_("storage_act_refused", "That change didn’t go through.");
}

std::string LeftOutTitle(const std::string& recordId) {
  if (recordId == "service_settings") return T_("team_rules_left_services", "Service settings");
  if (recordId == "versioning_rules")
    return T_("team_rules_left_versions", "Rules for earlier versions");
  return T_("team_rules_left_other", "Other settings");
}

// Sentences, each in a line of its own. Hidden without any.
class Sentences : public Column {
 public:
  Sentences() { set_visible(false); }
  void Show(const std::vector<std::string>& sentences) {
    set_visible(!sentences.empty());
    if (sentences == shown_) return;
    shown_ = sentences;
    Clear();
    for (const std::string& sentence : sentences) AddNote(sentence);
  }

 private:
  std::vector<std::string> shown_;
};

// One rule, all of it.
class RulePart : public Column {
 public:
  RulePart() {
    AddCard(gone_);
    AddBlock(notes_);
    AddCard(facts_);
  }
  void Show(const Rule* rule) {
    gone_.Show(rule ? "" : T_("team_role_gone", "The policy doesn’t have this any more."));
    notes_.Show(rule ? RuleNotes(*rule) : std::vector<std::string>{});
    facts_.Show(rule ? RuleFacts(*rule) : AccessFacts{});
  }

 private:
  MessageCard gone_;
  Sentences notes_;
  FactsCard facts_;
};

// A change that waits for another admin: what it does, who signed it, and when it ends.
class ChangePart : public Column {
 public:
  ChangePart() {
    AddCard(gone_);
    AddBlock(why_);
    AddCard(facts_);
    AddBlock(notes_);
    signatures_ = AddTitle({});
    AddCard(signers_);
  }
  void Show(const Change* change) {
    gone_.Show(change ? "" : T_("team_change_gone", "This change isn’t waiting anymore."));
    std::vector<std::string> why;
    if (change && !change->reason_id.empty()) why.push_back(ChangeReason(*change));
    why_.Show(why);
    facts_.Show(change ? ChangeFacts(*change) : AccessFacts{});
    notes_.Show(change ? ChangeNotes(*change) : std::vector<std::string>{});
    signatures_->set_visible(change != nullptr);
    if (change) signatures_->set_text(ChangeSignatures(*change));
    static const urnet::SidecarTeamAccessSubjectList none;
    const auto& signers = change && change->signers ? *change->signers : none;
    std::vector<std::string> keys;
    for (size_t i = 0; i < signers.size(); ++i)
      keys.push_back(std::to_string(i) + " " + signers[i].member_id + " " + signers[i].device_id);
    signers_.Show(keys, [&signers](Row& row, size_t i) {
      row.SetTitle(SignerTitle(signers[i]));
      row.ShowWhole();
      row.SetNote(SignerFacts(signers[i]));
    });
  }

 private:
  MessageCard gone_;
  Sentences why_;
  FactsCard facts_;
  Sentences notes_;
  Gtk::Label* signatures_ = nullptr;
  KeyedGroup signers_;
};

class TeamRulesScreen : public ListScreen<Controller, Snapshot, Rule> {
 public:
  explicit TeamRulesScreen(const ScreenContext& context)
      : ListScreen(context, T_("team_scope_policy", "Access rules")),
        check_([this](std::function<void(const Controller&)> action) { Act(std::move(action)); }),
        roles_(*this),
        change_(*this) {
    head().AddBlock(read());
    head().AddBlock(notes_);
    waitingTitle_ = head().AddTitle(T_("other_device_pending", "Waiting for another admin"));
    head().AddCard(waiting_);
    takes_ = head().AddNote({});
    head().AddCard(checkRow_);
    head().AddCard(own_);
    head().AddBlock(ownNotes_);
    rulesTitle_ = head().AddTitle(T_("team_rules_rules", "Rules"));
    head().AddCard(of_);
    search_ = MakeSearch(T_("team_rules_search", "Search rules"), [this](const std::string& query) {
      Act([query](const Controller& c) { c.setQuery(query); });
    });
    head().AddBlock(*search_);
    none_ = head().AddNote({});
    list().MakeCards(
        [this](Row& row, const Rule& rule) {
          row.SetTitle(RuleTitle(rule));
          // the rule's page has all of it
          row.SetNoteLines(4);
          row.SetNote(RuleLine(rule));
          row.SetGo();
          row.SetSelected(kRule + rule.key == open_);
          row.OnPress([this, key = rule.key] { OpenPage(kRule + key); });
        },
        // those that need an approval come last, and the others need nothing said
        [](const Rule& rule) -> Glib::ustring {
          return IsRequestRule(rule)
                     ? T_("team_role_rule_request", "Only after someone approves a request")
                     : "";
        });
    inner().AddBlock(check_);
    inner().AddBlock(rule_);
    inner().AddBlock(changePart_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamRulesViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    // a role's page opens its own rules
    if (!snapshot) told_ = false;
    if (snapshot && !told_) {
      told_ = true;
      if (!route().argument.empty() && !narrowed_) {
        narrowed_ = true;
        Act([role = route().argument](const Controller& c) { c.setRole(role); });
      }
    }
    const ReadWords words =
        TeamAccessReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "");
    ShowRows(snapshot, words);
    const bool shown = snapshot && ReadViewFor(snapshot, words).body == ReadBody::Content;
    now_ = shown ? *snapshot : Snapshot{};
    now_.rows.reset();  // the list has them
    ShowNotes(shown);
    ShowWaiting();
    ShowCheckRow();
    ShowOwnSessions();
    ShowRulesHead(shown);
    if (!shown) open_.clear();
    // a rule that the list no longer finds goes with it
    if (const std::string rule = After(open_, kRule);
        !rule.empty() && (!now_.query.empty() || now_.role) && !list().Find(rule))
      open_.clear();
    ShowOpen();
    ShowChoices();
    ShowChange();
  }

  // The check, a rule or a waiting change beside the list, "" for none.
  void OpenPage(const std::string& what) {
    open_ = what;
    ShowOpen();
  }

 private:
  void ShowNotes(bool shown) {
    std::vector<std::string> notes;
    if (shown && now_.read && now_.read->stale != "none" && 0 < now_.as_of_millis)
      notes.push_back(
          Format(T_("go_app_last_seen", "As of {}"), DayAndTime(now_.as_of_millis)));
    if (shown && !now_.has_policy)
      notes.push_back(T_("team_roles_default_policy",
                         "This team uses the policy that every team starts with."));
    notes_.Show(notes);
  }

  void ShowWaiting() {
    const auto& changes = ValuesOf(now_.waiting);
    std::vector<std::string> keys;
    for (const Change& change : changes) keys.push_back(change.key);
    waitingTitle_->set_visible(!changes.empty());
    waiting_.Show(keys, [this, &changes](Row& row, size_t i) {
      row.SetTitle(ChangeTitle(changes[i]));
      row.SetNote(ChangeLine(changes[i]));
      row.SetGo();
      row.SetSelected(kChange + changes[i].key == open_);
      row.OnPress([this, key = changes[i].key] { OpenPage(kChange + key); });
    });
    const bool several = !changes.empty() && 1 < now_.needed_count;
    takes_->set_visible(several);
    if (several)
      takes_->set_text(Format(T_("team_change_takes",
                                 "Changes like these need the signatures of {0} of the team’s {1} "
                                 "admins."),
                              CountText(now_.needed_count), CountText(now_.admin_count)));
  }

  // On, off, or neither, where rules let some people alone.
  void ShowOwnSessions() {
    const OwnSessions own = now_.own_sessions ? *now_.own_sessions : OwnSessions{};
    const bool some = own.state_id == urnet::SidecarTeamOwnSessionsSome;
    const std::string key = own.state_id + " " + own.edit_reason_id;
    // a menu is made anew each time that it is set
    if (!some || key != shownOwn_) {
      own_.Show(own.state_id.empty() ? std::vector<std::string>{} : std::vector<std::string>{key},
                [this, &own, some](Row& row, size_t) {
                  row.SetTitle(T_("team_rules_own_sessions",
                                  "People can open their own Bot sessions on their other devices "
                                  "and cloud computers."));
                  row.ShowWhole();
                  row.SetNoteLines(-1);
                  const auto ask = [this](bool on) {
                    Act([on](const Controller& c) { c.openOwnSessions(on); });
                  };
                  if (!some) {
                    row.SetSwitch(own.state_id == urnet::SidecarTeamOwnSessionsOn, ask);
                  } else if (own.edit_reason_id.empty()) {
                    row.SetMenu({{T_("team_rules_own_sessions_everyone", "Allow for everyone"),
                                  [ask] { ask(true); }},
                                 {T_("team_rules_own_sessions_nobody", "Turn off for everyone"),
                                  [ask] { ask(false); }}});
                  }
                  if (!own.edit_reason_id.empty())
                    row.SetOff(OwnSessionsReason(own.edit_reason_id));
                });
    }
    shownOwn_ = key;
    std::vector<std::string> notes;
    if (some)
      notes.push_back(
          T_("team_rules_own_sessions_some", "The rules let only some people do this."));
    if (!own.state_id.empty())
      notes.push_back(
          T_("team_rules_own_sessions_off",
             "When this is off, a person can’t watch or steer a session that runs on another of "
             "their devices or cloud computers. Their devices still sync their own sessions, so "
             "they can read them and continue them there."));
    ownNotes_.Show(notes);
  }

  void ShowRulesHead(bool shown) {
    const int64_t total = now_.list ? now_.list->total_count : 0;
    rulesTitle_->set_visible(shown);
    of_.Show(shown ? std::vector<std::string>{"of"} : std::vector<std::string>{},
             [this](Row& row, size_t) {
               row.SetTitle(T_("team_rules_of", "Show rules for"));
               row.SetGo(now_.role ? ChoiceTitle(*now_.role)
                                   : std::string(T_("team_rules_of_all",
                                                    "All roles, groups and tags")));
               row.OnPress([this] { ChooseRole(); });
             });
    search_->set_visible(shown &&
                         (!now_.query.empty() || KitSettings().mediumCount < total));
    none_->set_visible(shown && total == 0);
    none_->set_text(!now_.query.empty() ? T_("bot_agents_no_match", "Nothing here matches.")
                    : now_.role
                        ? T_("team_role_no_rules", "No rule lets it reach anything.")
                        : T_("team_rules_empty", "No rule lets anyone reach anything."));
  }

  // The check has the same list, so its search ends with the sheet.
  void ChooseRole() {
    AccessChoiceSheet::Asks asks;
    asks.title = T_("team_rules_of", "Show rules for");
    asks.search = T_("team_roles_search", "Search roles, groups and tags");
    asks.every = T_("team_rules_of_all", "All roles, groups and tags");
    asks.devices = false;
    asks.onSearch = [this](const std::string& query) {
      Act([query](const Controller& c) { c.setAskerQuery(query); });
    };
    asks.onChosen = [this](const std::string& key) {
      Act([key](const Controller& c) { c.setRole(key); });
    };
    roles_.Open(std::move(asks));
    ShowChoices();
  }

  void ShowChoices() {
    if (!now_.check) return;
    roles_.Show(now_.check->askers, now_.check->more_askers,
                now_.role ? now_.role->key : std::string());
  }

  // The page beside the list.
  void ShowOpen() {
    const bool checks = open_ == kCheck && now_.check;
    const std::string rule = After(open_, kRule);
    const std::string change = After(open_, kChange);
    check_.set_visible(checks);
    rule_.set_visible(!rule.empty());
    changePart_.set_visible(!change.empty());
    if (checks) {
      check_.Show(*now_.check);
      ShowFoot({check_.Run()}, check_.FootWords());
    } else {
      ShowFoot({});
    }
    Glib::ustring title = T_("team_rules_check", "Check access");
    if (!rule.empty()) {
      const Rule* found = list().Find(rule);
      rule_.Show(found);
      title = found ? RuleTitle(*found) : std::string(T_("team_scope_policy", "Access rules"));
    } else if (!change.empty()) {
      const Change* found = nullptr;
      for (const Change& waits : ValuesOf(now_.waiting)) {
        if (waits.key == change) found = &waits;
      }
      changePart_.Show(found);
      title = found ? ChangeTitle(*found)
                    : std::string(T_("other_device_pending", "Waiting for another admin"));
    } else if (!checks) {
      CloseInner();
      return;
    }
    OpenInner(open_, title, [this] { OpenPage({}); });
  }

  // The head's rows say which of them is open, as the list's do.
  void OnInner() override {
    ListScreen::OnInner();
    ShowWaiting();
    ShowCheckRow();
  }

  void ShowCheckRow() {
    checkRow_.Show(now_.check ? std::vector<std::string>{kCheck} : std::vector<std::string>{},
                   [this](Row& row, size_t) {
                     row.SetTitle(T_("team_rules_check", "Check access"));
                     row.SetGo();
                     row.SetSelected(open_ == kCheck);
                     row.OnPress([this] { OpenPage(kCheck); });
                   });
  }

  // A change of the rules, asked once with all that it adds and takes out, and then what
  // became of it.
  void ShowChange() {
    if (!now_.change) {
      change_.Show(std::nullopt);
      return;
    }
    const RulesChange& change = *now_.change;
    const std::string& step = change.state_id;
    const bool reading = step == urnet::SidecarTeamRulesStepReading;
    const bool saving = step == urnet::SidecarTeamRulesStepSaving;
    const bool asks = saving || step == urnet::SidecarTeamRulesStepConfirm;
    ActSheet::Face face;
    const int64_t id = face.id = change.id;
    face.phase = asks ? "confirm" : step;
    face.title = T_("team_rules_change", "Change the access rules?");
    if (asks || reading) {
      face.act = Action{T_("save", "Save"),
                        [this, id] { Act([id](const Controller& c) { c.confirmChange(id); }); },
                        false, asks && !saving && !Effect(change).empty()};
      face.act->approves = asks;
      face.busy = saving;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeChange(id); }); };
    if (change_.Show(face)) FillChange(change, asks, reading);
  }

  void FillChange(const RulesChange& change, bool asks, bool reading) {
    Gtk::Box& words = change_.column();
    if (reading) {
      words.append(*MakeSkeletonRows(2));
      return;
    }
    if (!asks) {
      words.append(*MakeParagraph(
          change.state_id == urnet::SidecarTeamRulesStepDone
              ? T_("team_rules_saved",
                   "Saved. Each device follows the new rules as soon as it has them.")
          : change.state_id == urnet::SidecarTeamRulesStepChanged
              ? T_("team_rules_changed",
                   "Nothing was saved. The access rules changed, or they already say this. Check "
                   "them again.")
              : RefusedWords(change.error_id)));
      return;
    }
    const std::string effect = Effect(change);
    words.append(*MakeParagraph(
        !effect.empty() ? effect
                        : std::string(T_("team_change_not_shown",
                                         "This app can’t show all of this change, so you can’t "
                                         "agree to it here. Update the app."))));
    // exactly as the policy has them
    const auto rules = [&words](const char* title, const std::optional<urnet::StringList>& list) {
      if (!list || list->empty()) return;
      words.append(*MakeSectionTitle(title));
      for (const std::string& rule : *list) words.append(*MakeCode(rule));
    };
    rules(T_("team_rules_added", "Rules added"), change.added);
    rules(T_("team_rules_removed", "Rules removed"), change.removed);
    if (!change.left_out || change.left_out->empty()) return;
    words.append(*MakeSectionTitle(T_("approval_field_left_out", "Left out")));
    std::vector<std::pair<Glib::ustring, Glib::ustring>> left;
    for (const urnet::SidecarTeamLeftOut& record : *change.left_out)
      left.emplace_back(LeftOutTitle(record.record_id),
                        record.signer ? SubjectTitle(*record.signer) : std::string());
    words.append(*MakeFacts(left));
    words.append(*MakeNote(T_("team_rules_left_out",
                              "These settings aren’t saved again, because the person who signed "
                              "them may no longer change them.")));
  }

  Snapshot now_;       // without its rows, which the list has
  std::string open_;   // beside the list, "" for nothing
  bool told_ = false;  // the controller that is open now heard whose rules to list
  bool narrowed_ = false;
  Sentences notes_;
  Gtk::Label* waitingTitle_ = nullptr;
  KeyedGroup waiting_;
  Gtk::Label* takes_ = nullptr;
  KeyedGroup checkRow_;
  KeyedGroup own_;
  std::string shownOwn_ = "?";
  Sentences ownNotes_;
  Gtk::Label* rulesTitle_ = nullptr;
  KeyedGroup of_;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  TeamCheckPart check_;
  RulePart rule_;
  ChangePart changePart_;
  AccessChoiceSheet roles_;
  ActSheet change_;
};

#ifdef UR_DEVELOPER_SHELL
Rule SampleRule(const char* key, int64_t number, const char* name, urnet::StringList from,
                urnet::StringList to, urnet::StringList ports) {
  Rule rule;
  rule.key = key;
  rule.kind_id = urnet::SidecarTeamAccessRuleGrant;
  rule.number = number;
  rule.name = name;
  rule.from = std::move(from);
  rule.to = std::move(to);
  rule.ports = std::move(ports);
  rule.allow = urnet::StringList{"connect"};
  return rule;
}

urnet::SidecarTeamAccessChoice SampleChoice(const char* key, const char* kind, const char* name) {
  urnet::SidecarTeamAccessChoice choice;
  choice.key = key;
  choice.kind_id = kind;
  (choice.kind_id == urnet::SidecarTeamAccessBuiltIn ? choice.role_id : choice.name) = name;
  return choice;
}

Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.has_policy = true;
  snapshot.needed_count = 2;
  snapshot.admin_count = 3;
  snapshot.own_sessions = OwnSessions{urnet::SidecarTeamOwnSessionsOn, ""};
  snapshot.check = urnet::SidecarTeamAccessCheck{};
  snapshot.check->protocol_id = urnet::SidecarTeamAccessTcp;
  snapshot.check->state_id = urnet::SidecarTeamAccessCheckEdit;
  urnet::SidecarTeamAccessRuleRowList rules = {
      SampleRule("1", 1, "db-for-design", {"group:design"}, {"tag:db"}, {"5432"}),
      SampleRule("2", 2, "", {"role:admin"}, {"*"}, {}),
      SampleRule("3", 1, "deploy", {"group:design"}, {"tag:web"}, {"22"})};
  rules[1].expired = true;
  rules[2].kind_id = urnet::SidecarTeamAccessRuleRequest;
  rules[2].approvers = urnet::StringList{"role:admin"};
  rules[2].approver_count = 2;
  rules[2].max_duration_millis = 8 * 60 * 60 * 1000;
  SampleRows(snapshot.list, snapshot.rows, std::move(rules));
  return snapshot;
}

Change SampleWaiting() {
  Change change;
  change.key = "1";
  change.change_id = urnet::SidecarTeamChangeRoles;
  urnet::SidecarTeamAccessRoleChange role;
  role.person = urnet::SidecarTeamAccessSubject{};
  role.person->email = "ana@northwind.example";
  role.before_role_id = urnet::SidecarTeamRoleMember;
  role.after_role_id = urnet::SidecarTeamRoleAdmin;
  change.roles = urnet::SidecarTeamAccessRoleChangeList{role};
  change.needed_before = 2;
  change.needed_after = 3;
  urnet::SidecarTeamAccessSubject signer;
  signer.email = "sam@northwind.example";
  signer.device_name = "laptop";
  signer.device_id = "1";
  signer.me = true;
  change.signers = urnet::SidecarTeamAccessSubjectList{signer};
  change.signed_count = 1;
  change.needed_count = 2;
  change.ends_millis = 1'766'200'000'000;
  change.reason_id = urnet::SidecarTeamChangeSigned;
  return change;
}

// The page with one of its own pages open, as the person's press opens it.
class OpenedRules : public TeamRulesScreen {
 public:
  using TeamRulesScreen::OpenPage;
  using TeamRulesScreen::TeamRulesScreen;
};

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample,
                            const std::string& open = {}) {
    areas.AddPreview(name, {Section::Account, {}, [sample, open](const ScreenContext& context) {
                              auto* screen = Gtk::make_managed<OpenedRules>(context);
                              screen->ShowSample(sample);
                              if (!open.empty()) screen->OpenPage(open);
                              return static_cast<Screen*>(screen);
                            }});
  };
  add("team-rules", Sample());
  Snapshot plain = Sample();
  plain.has_policy = false;
  plain.own_sessions->edit_reason_id = urnet::SidecarTeamRulesNoPolicy;
  add("team-rules-default", plain);
  Snapshot some = Sample();
  some.own_sessions->state_id = urnet::SidecarTeamOwnSessionsSome;
  some.waiting = urnet::SidecarTeamAccessChangeList{SampleWaiting()};
  add("team-rules-waiting", some);
  add("team-rules-change-waiting", some, std::string(kChange) + "1");
  add("team-rules-change-gone", Sample(), std::string(kChange) + "1");
  add("team-rule", Sample(), std::string(kRule) + "3");
  add("team-rules-check", Sample(), kCheck);
  Snapshot answered = Sample();
  urnet::SidecarTeamAccessCheck& check = *answered.check;
  check.asker = SampleChoice("group:design", urnet::SidecarTeamAccessGroup, "group:design");
  check.host = SampleChoice("db-1", urnet::SidecarTeamAccessDevice, "db-1");
  check.port = 5432;
  check.can_check = true;
  check.state_id = urnet::SidecarTeamAccessCheckDone;
  check.answer_id = urnet::SidecarTeamAccessAllowed;
  check.reason_id = urnet::SidecarTeamAccessReasonRule;
  check.rule = answered.rows->front();
  add("team-rules-check-allowed", answered, kCheck);
  check.answer_id = urnet::SidecarTeamAccessUnknown;
  check.reason_id = urnet::SidecarTeamAccessReasonShared;
  add("team-rules-check-unknown", answered, kCheck);
  Snapshot change = Sample();
  change.change = RulesChange{};
  change.change->id = 1;
  change.change->change_id = urnet::SidecarTeamRulesOwnSessionsOff;
  change.change->state_id = urnet::SidecarTeamRulesStepConfirm;
  change.change->removed = urnet::StringList{"role:member -> self: sessions"};
  add("team-rules-change", change);
  change.change->state_id = urnet::SidecarTeamRulesStepDone;
  add("team-rules-changed", change);
}
#endif

}  // namespace

void AddTeamRules(Areas& areas) {
  areas.AddScreen(kTeamRules, MakesScreen<TeamRulesScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
