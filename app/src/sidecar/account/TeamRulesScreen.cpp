// The Team's access rules (TM7): the changes that wait for another admin, the check of who
// reaches what, the switch for people's own Bot sessions, and the rules in the policy's
// order. A rule, a waiting change and the check open beside the list, and the page that makes
// or changes a rule. What the person changed stays on this device until it was reviewed. What
// the policy's writers named stands as they wrote it.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamCheckPart.hpp"
#include "sidecar/account/TeamGroupParts.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamRuleEditor.hpp"
#include "sidecar/account/TeamRuleRules.hpp"
#include "sidecar/account/TeamRuleWords.hpp"
#include "sidecar/account/TeamRulesChange.hpp"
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
using Unlock = urnet::SidecarTeamComputerUnlock;

// What is open beside the list: the check, a rule by its key, a waiting change by its, or the
// editor.
constexpr const char* kCheck = "check";
constexpr const char* kRule = "rule ";
constexpr const char* kChange = "change ";
// the page that makes or changes a rule, for as long as the controller has one open
constexpr const char* kEditor = "editor";

std::string After(const std::string& open, const std::string& start) {
  return open.compare(0, start.size(), start) == 0 ? open.substr(start.size()) : std::string();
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

// One rule, all of it, and what the person did to it that isn't saved.
class RulePart : public Column {
 public:
  explicit RulePart(std::function<void(const std::string& key)> undo) : undo_(std::move(undo)) {
    AddCard(mark_);
    AddBlock(notes_);
    AddCard(facts_);
    commentTitle_ = AddTitle(T_("team_rule_comment", "Comment in the policy"));
    AddCard(comment_);
  }
  void Show(const Rule* rule, const RuleActs& acts) {
    const std::string mark = rule ? MarkWords(rule->mark_id) : std::string();
    std::optional<Action> undo;
    if (acts.undo)
      undo = Action{T_("burner_undo", "Undo"), [this, key = rule->key] { undo_(key); }};
    mark_.Show(!rule ? T_("team_role_gone", "The policy doesn’t have this any more.")
               : mark.empty()
                   ? std::string()
                   : mark + "\n" + T_("team_rule_unsaved", "This isn’t saved yet."),
               undo);
    std::vector<std::string> notes;
    if (rule && rule->mark_id == urnet::SidecarTeamRulesMarkMoved)
      notes.push_back(
          T_("team_rule_order", "The order of the rules changes nobody’s access."));
    if (rule && rule->mark_id == urnet::SidecarTeamRulesMarkConflict)
      notes.push_back(
          acts.keep ? T_("team_rule_conflict_changed",
                         "Someone else changed this rule too. This is your version. Theirs is in "
                         "the list as well.")
                    : T_("team_rule_conflict_removed",
                         "You removed this rule, and someone else changed it meanwhile. Their "
                         "version is still in force."));
    if (rule) {
      const std::vector<std::string> own = RuleNotes(*rule);
      notes.insert(notes.end(), own.begin(), own.end());
    }
    notes_.Show(notes);
    facts_.Show(rule ? RuleFacts(*rule) : AccessFacts{});
    commentTitle_->set_visible(rule && !rule->comment.empty());
    comment_.Show(rule ? Outside(rule->comment) : std::string());
  }

 private:
  const std::function<void(const std::string&)> undo_;
  MessageCard mark_;
  Sentences notes_;
  FactsCard facts_;
  Gtk::Label* commentTitle_ = nullptr;
  TextCard comment_{true};
};

// All that a waiting change says, which is what a signature of it is of.
std::string RequestOf(const Change& change) {
  std::string all = change.key + "\n" + ChangeTitle(change) + "\n" + ChangeSignatures(change);
  for (const auto& [name, value] : ChangeFacts(change))
    all += "\n" + name.raw() + ": " + value.raw();
  for (const std::string& note : ChangeNotes(change)) all += "\n" + note;
  all += "\n" + change.enclave_key_sha256;
  if (change.signers) {
    for (const auto& signer : *change.signers)
      all += "\n" + signer.member_id + " " + signer.device_id;
  }
  return all;
}

// A change that waits for another admin: what it does, who signed it, and when it ends.
class ChangePart : public Column {
 public:
  ChangePart() {
    AddCard(gone_);
    AddBlock(signed_);
    AddBlock(why_);
    AddCard(facts_);
    AddBlock(notes_);
    keyTitle_ = AddTitle(T_("team_change_enclave_key", "Its key"));
    AddCard(key_);
    signatures_ = AddTitle({});
    AddCard(signers_);
  }
  // `became`: what the person's signature came to, empty before there is one.
  // `losing`: who loses a role by it, which the opening for the signature reads.
  void Show(const Change* change, const std::vector<std::string>& became,
            const std::vector<std::string>& losing) {
    gone_.Show(change || !became.empty()
                   ? ""
                   : T_("team_change_gone", "This change isn’t waiting anymore."));
    signed_.Show(became);
    std::vector<std::string> why;
    if (change && became.empty()) {
      if (const std::string reason = ChangeReason(*change); !reason.empty())
        why.push_back(reason);
    }
    why_.Show(why);
    facts_.Show(change ? ChangeFacts(*change) : AccessFacts{});
    std::vector<std::string> notes = losing;
    if (change) {
      for (std::string& note : ChangeNotes(*change)) notes.push_back(std::move(note));
    }
    notes_.Show(notes);
    // to compare with what the machine's owner sees
    const std::string key = change ? change->enclave_key_sha256 : std::string();
    keyTitle_->set_visible(!key.empty());
    key_.Show(Outside(key));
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
  Sentences signed_;
  Sentences why_;
  FactsCard facts_;
  Sentences notes_;
  Gtk::Label* keyTitle_ = nullptr;
  TextCard key_{true};
  Gtk::Label* signatures_ = nullptr;
  KeyedGroup signers_;
};

// That this device took the rules over after a long time offline, and what they allow more than
// before (D-UI-101). "I've looked at it" changes no rule.
class TakenCard : public Group {
 public:
  explicit TakenCard(std::function<void(const std::string& key)> seen) : seen_(std::move(seen)) {
    set_visible(false);
  }
  void Show(const std::optional<urnet::SidecarTeamRulesTaken>& taken) {
    set_visible(taken.has_value());
    const std::string digest = taken ? nlohmann::json(*taken).dump(
                                           -1, ' ', false, nlohmann::json::error_handler_t::replace)
                                     : std::string();
    if (digest == digest_) return;
    digest_ = digest;
    Clear();
    if (!taken) return;
    auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    auto* title = MakeParagraph(
        T_("team_rules_taken_title", "This device took over the access rules"));
    title->add_css_class("ur-sc-title");
    words->append(*title);
    words->append(*MakeParagraph(
        taken->before_millis == 0
            ? std::string(T_("team_rules_taken_body_unknown",
                             "It was offline for long, so it couldn’t check every change."))
            : Format(T_("team_rules_taken_body",
                        "It was offline for long, so it couldn’t check every change since {}."),
                     DayText(taken->before_millis))));
    if (const auto& by = taken->signed_by) {
      const std::string day = DayText(taken->taken_millis);
      words->append(*MakeNote(
          by->recovery
              ? JoinFacts({T_("team_change_recovery", "With a recovery key"), day})
              : Format(T_("team_rules_taken_signed", "Signed by {0}, {1}"), SignerTitle(*by),
                       day)));
    }
    const bool gains = taken->compared && !ValuesOf(taken->gains).empty();
    words->append(*MakeParagraph(
        !taken->compared
            ? T_("team_rules_taken_unknown",
                 "It can’t tell whether they allow more than before. Read the rules below.")
        : gains ? T_("team_rules_taken_more",
                     "They allow more than the rules it had before:")
                : T_("team_rules_taken_same",
                     "They allow nothing more than the rules it had before.")));
    AddBlock(*words);
    if (gains) AddEffectRows(*this, taken->gains);
    auto* end = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    if (gains && 0 < taken->more_gain_count)
      end->append(*MakeNote(
          Format(T_("team_rules_effects_more", "Not all of them are listed. {} more"),
                 CountText(taken->more_gain_count))));
    if (taken->step_id == urnet::SidecarTeamRulesTakenFailed) {
      auto* failed = MakeParagraph(T_("team_rules_taken_failed", "Not saved. Try again."));
      failed->add_css_class("ur-sc-error");
      end->append(*failed);
    }
    Action seen{T_("team_rules_taken_seen", "I’ve looked at it"),
                [this, key = taken->key] { seen_(key); }};
    seen.enabled = taken->step_id != urnet::SidecarTeamRulesTakenWorking;
    auto* button = MakeButton(ButtonKind::Secondary, seen);
    button->set_sensitive(seen.enabled);
    WrapButton(*button);
    button->set_halign(Gtk::Align::START);
    end->append(*button);
    AddBlock(*end);
  }

 private:
  const std::function<void(const std::string&)> seen_;
  std::string digest_;
};

class TeamRulesScreen : public ListScreen<Controller, Snapshot, Rule> {
 public:
  explicit TeamRulesScreen(const ScreenContext& context)
      : ListScreen(context, T_("team_scope_policy", "Access rules")),
        check_([this](std::function<void(const Controller&)> action) { Act(std::move(action)); }),
        editor_([this](std::function<void(const Controller&)> action) { Act(std::move(action)); }),
        rule_([this](const std::string& key) {
          Act([key](const Controller& c) { c.undoRule(key); });
          LeaveDraftRow();
        }),
        taken_([this](const std::string& key) {
          Act([key](const Controller& c) { c.seeRulesTaken(key); });
        }),
        roles_(*this),
        change_(*this,
                RulesChangeSheet::CallsOf<Controller>(
                    [this](std::function<void(const Controller&)> action) {
                      Act(std::move(action));
                    },
                    [this](const std::string& key) {
                      const Rule* rule = list().Find(key);
                      return rule ? RuleTitle(*rule) : std::string();
                    })) {
    head().AddBlock(read());
    head().AddCard(taken_);
    head().AddBlock(notes_);
    waitingTitle_ = head().AddTitle(T_("other_device_pending", "Waiting for another admin"));
    head().AddCard(waiting_);
    takes_ = head().AddNote({});
    head().AddCard(checkRow_);
    head().AddCard(own_);
    head().AddBlock(ownNotes_);
    head().AddCard(unlock_);
    head().AddBlock(unlockNotes_);
    head().AddCard(start_);
    rulesTitle_ = head().AddTitle(T_("team_rules_rules", "Rules"));
    head().AddCard(of_);
    search_ = MakeSearch(T_("team_rules_search", "Search rules"), [this](const std::string& query) {
      Act([query](const Controller& c) { c.setQuery(query); });
    });
    head().AddBlock(*search_);
    none_ = head().AddNote({});
    list().SetTail(policy_);
    list().MakeCards(
        [this](Row& row, const Rule& rule) {
          row.SetTitle(RuleTitle(rule));
          // the rule's page has all of it
          row.SetNoteLines(4);
          // what isn't saved stands before what the rule says
          row.SetNote(JoinFacts({MarkWords(rule.mark_id), RuleLine(rule)}));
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
    inner().AddBlock(editor_);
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
    taken_.Show(now_.taken);
    ShowNotes(shown);
    ShowWaiting();
    ShowCheckRow();
    ShowOwnSessions();
    ShowUnlock();
    ShowRulesHead(shown);
    ShowEditing(shown);
    if (!shown) open_.clear();
    // a rule that the list no longer finds goes with it
    if (const std::string rule = After(open_, kRule);
        !rule.empty() && (!now_.query.empty() || now_.role) && !list().Find(rule))
      open_.clear();
    // the controller opens the editor and closes it, and the list follows
    if (now_.editor) {
      open_ = kEditor;
    } else if (open_ == kEditor) {
      open_.clear();
    }
    ShowOpen();
    ShowChoices();
    change_.Show(now_.change);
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

  // Whether a computer's own unlock approves what an agent on it asks for. Where only some rules
  // take it, the switch is off and says so: it changes none of them.
  void ShowUnlock() {
    const Unlock unlock = now_.computer_unlock ? *now_.computer_unlock : Unlock{};
    const bool shown = !unlock.state_id.empty();
    const bool on = unlock.state_id == urnet::SidecarTeamUnlockOn;
    // a row that was off stays off, so one that can be turned again is another
    const std::string key = unlock.state_id + " " + unlock.edit_reason_id;
    unlock_.Show(shown ? std::vector<std::string>{key} : std::vector<std::string>{},
                 [this, &unlock, on](Row& row, size_t) {
                   row.SetTitle(T_("team_rules_unlock",
                                   "People can approve what an agent on their own computer asks "
                                   "for with that computer’s unlock."));
                   row.ShowWhole();
                   row.SetNoteLines(-1);
                   row.SetSwitch(on, [this](bool wanted) {
                     Act([wanted](const Controller& c) { c.openComputerUnlock(wanted); });
                   });
                   if (!unlock.edit_reason_id.empty())
                     row.SetOff(OwnSessionsReason(unlock.edit_reason_id));
                 });
    std::vector<std::string> notes;
    if (unlock.state_id == urnet::SidecarTeamUnlockSome)
      notes.push_back(T_("team_rules_unlock_some",
                         "Some rules still take a computer’s unlock. The switch doesn’t change "
                         "them."));
    if (on && 0 < unlock.rule_count)
      notes.push_back(T_("team_rules_unlock_on_except",
                         "Some rules name their own proofs, and those take no unlock. The switch "
                         "doesn’t change them."));
    if (shown)
      notes.push_back(T_("team_rules_unlock_note",
                         "This is Windows Hello, Touch ID or the computer’s password, for one "
                         "request at a time. When it’s off, another device of the person has to "
                         "approve."));
    unlockNotes_.Show(notes);
  }

  bool MayEdit() const { return now_.read && now_.edit_reason_id.empty(); }

  // The open page has the list's button too. A change that waits to be signed has none.
  void ShowAdd() {
    const bool adds = mayAdd_ && openKey().rfind(kChange, 0) != 0;
    if (adds == adds_) return;
    adds_ = adds;
    SetBarAction(adds ? MakeIconButton("list-add-symbolic", T_("team_rules_new", "New rule"),
                                       [this] { AskForKind(); })
                      : nullptr);
  }

  // The way to a new rule, or to a policy of the Team's own first, and what of the policy the
  // page doesn't show.
  void ShowEditing(bool shown) {
    mayAdd_ = shown && MayEdit();
    ShowAdd();
    const bool starts = shown && now_.edit_reason_id == urnet::SidecarTeamRulesNoPolicy;
    start_.Show(starts ? std::vector<std::string>{"start"} : std::vector<std::string>{},
                [this](Row& row, size_t) {
                  row.SetTitle(T_("team_rules_start", "Give the team its own policy"));
                  row.ShowWhole();
                  row.SetNote(T_("team_rules_start_about",
                                 "The rules stay the same. After that they can be changed."));
                  row.SetGo();
                  row.OnPress([this] { Act([](const Controller& c) { c.startPolicy(); }); });
                });
    std::vector<std::string> notes;
    if (const std::string kept = JoinFacts(PolicyNames(now_.kept_keys)); shown && !kept.empty())
      notes.push_back(Format(T_("team_rules_kept",
                                "The policy also has parts that aren’t shown here. They stay as "
                                "they are: {}"),
                             InSentence(kept)));
    if (shown && 0 < now_.test_count)
      notes.push_back(Format(T_("team_rules_tests", "Tests that run before each save: {}"),
                             CountText(now_.test_count)));
    if (shown && now_.saved_by && 0 < now_.as_of_millis)
      notes.push_back(Format(
          T_("team_rules_saved_by", "Saved by {0}, {1}"),
          InSentence(now_.saved_by->me ? std::string(T_("team_people_you", "You"))
                                       : SubjectTitle(*now_.saved_by)),
          DayAndTime(now_.as_of_millis)));
    policy_.Show(notes);
  }

  // Whether the new rule gives access, or lets people ask for it.
  void AskForKind() {
    kinds_ = std::make_unique<LiveSheet>(*this, T_("team_rules_new", "New rule"), [] {});
    auto* card = Gtk::make_managed<Group>();
    const auto add = [this, card](const char* title, const char* note, const char* kind) {
      auto* row = Gtk::make_managed<Row>(title);
      row->ShowWhole();
      row->SetNote(note);
      row->SetGo();
      row->OnPress([this, kind] {
        kinds_->Finish();
        Act([kind](const Controller& c) { c.addRule(kind); });
      });
      card->Add(*row);
    };
    add(T_("team_rules_new_access", "Let people reach something"), "",
        urnet::SidecarTeamAccessRuleGrant);
    add(T_("team_rules_new_request", "Let people ask for access"),
        T_("team_role_rule_request", "Only after someone approves a request"),
        urnet::SidecarTeamAccessRuleRequest);
    kinds_->column().append(*card);
    kinds_->present();
  }

  // What the person wrote goes with the page, so it is asked about first.
  void LeaveEditor() {
    const auto leave = [this] { Act([](const Controller& c) { c.closeRule(); }); };
    if (!editor_.isChanged()) {
      leave();
      return;
    }
    Confirm(*this,
            {T_("team_rules_discard_title", "Discard your changes?"),
             T_("team_rules_discard_body", "The team’s access rules stay as they are."),
             T_("programs_discard", "Discard"), true},
            leave);
  }

  // A row that only the draft has goes with what was undone, and its page with it.
  void LeaveDraftRow() {
    const Rule* rule = list().Find(After(open_, kRule));
    if (rule && (rule->mark_id == urnet::SidecarTeamRulesMarkAdded ||
                 rule->mark_id == urnet::SidecarTeamRulesMarkConflict))
      OpenPage({});
  }

  // Edit at the foot, the rest in the menu.
  void ShowRuleActs(const Rule* rule, const RuleActs& acts) {
    if (acts.keep) {
      ShowFoot({{ButtonKind::Primary,
                 {T_("team_rule_keep", "Keep as a new rule"), [this, key = rule->key] {
                    Act([key](const Controller& c) { c.keepConflict(key); });
                    LeaveDraftRow();
                  }}}});
    } else if (acts.edit) {
      ShowFoot({{ButtonKind::Primary, {T_("programs_edit", "Edit"), [this, key = rule->key] {
                                         Act([key](const Controller& c) { c.editRule(key); });
                                       }}}});
    } else {
      ShowFoot({});
    }
    std::vector<Action> menu;
    std::string is;
    if (acts.move && rule->can_move) {
      menu.push_back({T_("bot_deadline_move_up", "Move up"),
                      [this, key = rule->key] {
                        Act([key](const Controller& c) { c.moveRuleUp(key); });
                      },
                      false, rule->can_move_up});
      menu.push_back({T_("team_rule_move_down", "Move down"),
                      [this, key = rule->key] {
                        Act([key](const Controller& c) { c.moveRuleDown(key); });
                      },
                      false, rule->can_move_down});
      is = std::string(rule->can_move_up ? "u" : "-") + (rule->can_move_down ? "d" : "-");
    }
    if (acts.remove) {
      menu.push_back({T_("remove", "Remove"),
                      [this, key = rule->key] {
                        Act([key](const Controller& c) { c.removeRule(key); });
                        LeaveDraftRow();
                      },
                      true});
      is += "r" + rule->key;
    }
    ShowMenu(is, menu);
  }
  // Made anew only for another one, or an open menu would close with each snapshot.
  void ShowMenu(const std::string& is, const std::vector<Action>& menu) {
    if (menu_ == is) return;
    menu_ = is;
    SetMenu(menu);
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
    const bool edits = open_ == kEditor && now_.editor;
    const std::string rule = After(open_, kRule);
    const std::string change = After(open_, kChange);
    check_.set_visible(checks);
    editor_.set_visible(edits);
    rule_.set_visible(!rule.empty());
    changePart_.set_visible(!change.empty());
    if (rule.empty()) ShowMenu({}, {});
    if (change.empty()) SetFootRequest({});
    Glib::ustring title;
    if (checks) {
      title = T_("team_rules_check", "Check access");
      check_.Show(*now_.check);
      ShowFoot({check_.Run()}, check_.FootWords());
    } else if (edits) {
      const Rule* row = list().Find(now_.editor->row_key);
      title = row ? RuleTitle(*row) : std::string(T_("team_rules_new", "New rule"));
      editor_.Show(*now_.editor);
      ShowFoot({editor_.Keep()}, editor_.FootWords());
    } else if (!rule.empty()) {
      const Rule* found = list().Find(rule);
      const RuleActs acts = found ? RuleActsOf(MayEdit(), found->mark_id, found->wanted_id)
                                  : RuleActs{};
      rule_.Show(found, acts);
      ShowRuleActs(found, acts);
      title = found ? RuleTitle(*found) : std::string(T_("team_scope_policy", "Access rules"));
    } else if (!change.empty()) {
      const Change* found = nullptr;
      for (const Change& waits : ValuesOf(now_.waiting)) {
        if (waits.key == change) found = &waits;
      }
      ShowSign(change, found);
      const auto* sign = now_.sign && now_.sign->key == change ? &*now_.sign : nullptr;
      changePart_.Show(found, became_,
                       sign ? FollowLosses(sign->losing, sign->by_sign_in)
                            : std::vector<std::string>{});
      title = found ? ChangeTitle(*found)
                    : std::string(T_("other_device_pending", "Waiting for another admin"));
    } else {
      ShowDraft();
    }
    LeaveSign(change);
    if (title.empty()) {
      CloseInner();
      return;
    }
    OpenInner(open_, title, [this] {
      if (open_ == kEditor) {
        LeaveEditor();
      } else {
        OpenPage({});
      }
    });
  }

  // What isn't saved, under the list.
  void ShowDraft() {
    const int64_t edits = now_.draft ? now_.draft->edit_count : 0;
    if (edits <= 0) {
      ShowFoot({});
      return;
    }
    const std::string& reason = now_.draft->review_reason_id;
    ShowFoot(DraftFoot(*this, edits, reason,
                       [this] { Act([](const Controller& c) { c.discardDraft(); }); },
                       [this] { Act([](const Controller& c) { c.review(); }); }),
             DraftWords(edits, now_.draft->conflict_count, reason));
  }

  // Another admin's change, which this person may sign: the whole of it stands over the
  // button, so nothing asks again.
  void ShowSign(const std::string& key, const Change* found) {
    if (becameOf_ != key) {
      becameOf_ = key;
      became_.clear();
      signError_.clear();
      asked_.clear();
    }
    const auto* sign = now_.sign && now_.sign->key == key ? &*now_.sign : nullptr;
    if (sign && sign->state_id == urnet::SidecarTeamStepDone && became_.empty()) {
      became_ = SignedWords(sign->signature_id,
                            T_("team_sign_done", "Signed. The change is in effect."),
                            found ? found->ends_millis : 0);
      Announce(*this, became_.front());
    }
    const bool may = found && found->reason_id.empty() && became_.empty();
    // what is signed is what the page says: a change that says something else is asked anew
    const std::string request = may ? RequestOf(*found) : std::string();
    bool asks = may && asked_ != request;
    if (sign && sign->state_id == urnet::SidecarTeamStepFailed && saidId_ != sign->id) {
      saidId_ = sign->id;
      signError_ = SignatureError(sign->error_id, sign->presence_id);
      Announce(*this, signError_);
      asks = may;
    }
    asked_ = request;
    if (asks) Act([key](const Controller& c) { c.openSign(key); });
    SetFootRequest(may ? request : std::string());
    if (found && found->reason_id == urnet::SidecarTeamChangeOnApprovals) {
      ShowFoot({{ButtonKind::Primary, {T_("other_device_review", "Review"), [this] {
                                         this->context().open(Route{"pending_approvals"});
                                       }}}});
      return;
    }
    if (!may) {
      ShowFoot({});
      return;
    }
    Action act{T_("team_sign", "Sign"), [this, id = sign ? sign->id : 0] {
                 signError_.clear();
                 Act([id](const Controller& c) { c.confirmSign(id); });
               }};
    act.enabled = sign && sign->state_id == urnet::SidecarTeamStepConfirm;
    act.approves = true;
    // none missing and still not in effect: an Owner's is, and the change's notes say so
    std::string comes;
    if (found->completes)
      comes = T_("team_sign_completes", "The change takes effect with your signature.");
    else if (sign && 0 < sign->missing_after)
      comes = Format(T_("team_sign_missing", "Signatures still missing after yours: {}"),
                     CountText(sign->missing_after));
    ShowFoot({{ButtonKind::Primary, act,
               sign && sign->state_id == urnet::SidecarTeamStepSending}},
             signError_.empty() ? comes : signError_);
  }

  // One that was opened goes with its page.
  void LeaveSign(const std::string& shownKey) {
    if (shownKey.empty()) {
      becameOf_.clear();
      became_.clear();
      signError_.clear();
      asked_.clear();
    }
    // one that is on its way is let be by the controller
    if (now_.sign && now_.sign->key != shownKey)
      Act([id = now_.sign->id](const Controller& c) { c.cancelSign(id); });
  }

  // The head's rows say which of them is open, as the list's do.
  void OnInner() override {
    ListScreen::OnInner();
    ShowAdd();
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
  KeyedGroup unlock_;
  Sentences unlockNotes_;
  Gtk::Label* rulesTitle_ = nullptr;
  KeyedGroup of_;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  KeyedGroup start_;
  Sentences policy_;  // under the rules: what of the policy isn't shown, and who saved it
  std::unique_ptr<LiveSheet> kinds_;
  bool mayAdd_ = false;
  bool adds_ = false;  // the bar has the way to a new rule
  std::string menu_;   // what the open rule's menu offers
  TeamCheckPart check_;
  RuleEditorPart editor_;
  RulePart rule_;
  ChangePart changePart_;
  TakenCard taken_;
  AccessChoiceSheet roles_;
  RulesChangeSheet change_;

  // the signature of the change that is open
  std::string asked_;                // all that it said as its signature was opened
  std::string becameOf_;             // the change that the next two are about
  std::vector<std::string> became_;  // what the person's signature came to
  std::string signError_;
  int64_t saidId_ = 0;  // the opening whose failure was said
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
  snapshot.computer_unlock = Unlock{urnet::SidecarTeamUnlockOff, "", 0};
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

urnet::SidecarTeamRulePart SamplePart(const char* text, const char* kind, const char* name) {
  urnet::SidecarTeamRulePart part;
  part.text = text;
  part.kind_id = kind;
  part.name = name;
  return part;
}

urnet::SidecarTeamAccessSubject SampleSubject(const char* email) {
  urnet::SidecarTeamAccessSubject subject;
  subject.member_id = subject.email = email;
  return subject;
}

urnet::SidecarTeamRuleEditor SampleEditor(const char* kind) {
  urnet::SidecarTeamRuleEditor editor;
  editor.id = 1;
  editor.kind_id = kind;
  editor.approver_count = 1;
  editor.max_duration_millis = 8 * 60 * 60 * 1000;
  editor.max_duration_choices =
      std::vector<int64_t>{60 * 60 * 1000, editor.max_duration_millis, urnet::SidecarTeamRuleNoEnd};
  for (const char* way : {"attach", "dial", "listen", "read", "route", "ssh", "write"}) {
    if (!editor.ways) editor.ways = urnet::SidecarTeamRuleWayList{};
    urnet::SidecarTeamRuleWay each;
    each.way_id = way;
    each.on = std::string(way) == "dial";
    editor.ways->push_back(each);
  }
  return editor;
}

// A person's changes that aren't saved: the list, a rule of it, the editor and the review.
template <typename Add>
void AddEditingPreviews(const Add& add) {
  Snapshot sample = Sample();
  sample.saved_by = SampleSubject("ana@northwind.example");
  sample.as_of_millis = 1'766'000'000'000;
  sample.kept_keys = urnet::StringList{"hosts", "ssh"};
  sample.test_count = 4;
  sample.draft = urnet::SidecarTeamRulesDraftState{};
  Snapshot starts = sample;
  starts.has_policy = false;
  starts.edit_reason_id = urnet::SidecarTeamRulesNoPolicy;
  add("team-rules-start", starts);
  add("team-rules-may-edit", sample);
  auto& rules = *sample.rows;
  for (Rule& rule : rules) rule.can_move = true;
  rules[0].mark_id = urnet::SidecarTeamRulesMarkChanged;
  rules[0].can_move_down = true;
  rules[1].mark_id = urnet::SidecarTeamRulesMarkConflict;
  rules[1].wanted_id = urnet::SidecarTeamRulesMarkChanged;
  rules[2].mark_id = urnet::SidecarTeamRulesMarkRemoved;
  sample.draft->edit_count = 3;
  sample.draft->conflict_count = 1;
  sample.draft->review_reason_id = urnet::SidecarTeamRulesMarkConflict;
  add("team-rules-draft", sample);
  add("team-rule-changed", sample, std::string(kRule) + "1");
  add("team-rule-conflict", sample, std::string(kRule) + "2");
  add("team-rule-removed", sample, std::string(kRule) + "3");

  Snapshot edits = Sample();
  edits.editor = SampleEditor(urnet::SidecarTeamAccessRuleGrant);
  urnet::SidecarTeamRuleProblem empty;
  empty.reason_id = urnet::SidecarTeamRuleProblemEmpty;
  edits.editor->problem = empty;
  add("team-rule-new", edits);
  edits.editor = SampleEditor(urnet::SidecarTeamAccessRuleRequest);
  edits.editor->row_key = "3";
  edits.editor->name = "deploy";
  edits.editor->note = "For releases";
  edits.editor->from = urnet::SidecarTeamRulePartList{
      SamplePart("group:design", urnet::SidecarTeamAccessGroup, "design"),
      SamplePart("user:sam@northwind.example", urnet::SidecarTeamRulePartPerson,
                 "sam@northwind.example")};
  edits.editor->to = urnet::SidecarTeamRulePartList{
      SamplePart("tag:web", urnet::SidecarTeamAccessTag, "web")};
  edits.editor->ports = urnet::SidecarTeamRulePartList{
      SamplePart("22", urnet::SidecarTeamRulePartOther, "22")};
  edits.editor->approvers = urnet::SidecarTeamRulePartList{
      SamplePart("autogroup:admin", urnet::SidecarTeamRulePartEveryone, "admin")};
  edits.editor->comment = "// asked for by the release crew";
  edits.editor->kept_keys = urnet::StringList{"srcPosture"};
  edits.editor->changed_meanwhile = true;
  edits.editor->changed = edits.editor->can_keep = true;
  add("team-rule-edit", edits);

  Snapshot review = Sample();
  RulesChange change;
  change.id = 1;
  change.change_id = urnet::SidecarTeamRulesEdits;
  change.state_id = urnet::SidecarTeamRulesStepConfirm;
  urnet::SidecarTeamRulesWarning warning;
  warning.warning_id = urnet::SidecarTeamRulesWarnYou;
  warning.hard = true;
  change.warnings = urnet::SidecarTeamRulesWarningList{warning};
  change.needs_understood = true;
  urnet::SidecarTeamRulesEffect gains;
  gains.kind_id = urnet::SidecarTeamRulesEffectReach;
  gains.who = urnet::SidecarTeamAccessSubjectList{SampleSubject("sam@northwind.example")};
  gains.who_count = 4;
  gains.to = urnet::SidecarTeamAccessSubjectList{SampleSubject("ana@northwind.example")};
  gains.to_count = 1;
  gains.ports = urnet::StringList{"22"};
  change.gains = urnet::SidecarTeamRulesEffectList{gains};
  gains.kind_id = urnet::SidecarTeamRulesEffectOwn;
  change.loses = urnet::SidecarTeamRulesEffectList{gains};
  urnet::SidecarTeamRulesPerson person;
  person.email = "sam@northwind.example";
  person.role_id = urnet::SidecarTeamRoleMember;
  person.device_count = 2;
  change.people = urnet::SidecarTeamRulesPersonList{person};
  urnet::SidecarTeamRulesChangeItem item;
  item.mark_id = urnet::SidecarTeamRulesMarkChanged;
  item.kind_id = urnet::SidecarTeamAccessRuleGrant;
  item.before = "{src: [group:design], dst: [tag:db], allow: [dial], ports: [5432]}";
  item.after = "{src: [group:design], dst: [tag:db], allow: [dial], ports: [22, 5432]}";
  change.items = urnet::SidecarTeamRulesChangeItemList{item};
  const auto record = [](const char* id, const char* email) {
    urnet::SidecarTeamLeftOut changed;
    changed.record_id = id;
    changed.signer = SampleSubject(email);
    return changed;
  };
  urnet::SidecarTeamRulesRepo moved;
  moved.repo_id = "0192f0c4-0000-7000-8000-000000000001";
  moved.added_count = 2;
  moved.removed_count = 1;
  change.repos = urnet::SidecarTeamRulesRepoList{moved};
  change.repo_count = 1;
  urnet::SidecarTeamRulePart closed;
  closed.text = "tag:enclave";
  closed.kind_id = urnet::SidecarTeamAccessTag;
  closed.name = "enclave";
  change.closed_enclaves = urnet::SidecarTeamRulePartList{closed};
  change.pending = urnet::SidecarTeamLeftOutList{record("policy.hujson", "ana@northwind.example"),
                                                 record("bridge/block", "ana@northwind.example")};
  change.left_out =
      urnet::SidecarTeamLeftOutList{record("service_settings", "lee@northwind.example")};
  review.change = change;
  add("team-rules-review", review);
  RulesChange& blocked = *review.change;
  blocked.state_id = urnet::SidecarTeamRulesStepBlocked;
  urnet::SidecarTeamRulesFailedCheck failed;
  failed.key = "0";
  failed.asker = SamplePart("group:design", urnet::SidecarTeamAccessGroup, "design");
  failed.check = "tag:db:5432#dial";
  failed.wants_allowed = true;
  blocked.failed = urnet::SidecarTeamRulesFailedCheckList{failed};
  blocked.departed = urnet::StringList{"lee@northwind.example"};
  urnet::SidecarTeamRuleProblem problem;
  problem.row_key = "1";
  problem.reason_id = urnet::SidecarTeamRuleProblemTag;
  problem.value = "tag:db";
  blocked.problems = urnet::SidecarTeamRuleProblemList{problem};
  add("team-rules-blocked", review);
  blocked.state_id = urnet::SidecarTeamRulesStepChanged;
  add("team-rules-changed-draft", review);
}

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
  plain.computer_unlock->state_id = urnet::SidecarTeamUnlockOn;
  plain.computer_unlock->edit_reason_id = urnet::SidecarTeamRulesNoPolicy;
  add("team-rules-default", plain);
  Snapshot some = Sample();
  some.own_sessions->state_id = urnet::SidecarTeamOwnSessionsSome;
  some.computer_unlock = Unlock{urnet::SidecarTeamUnlockSome, "", 2};
  some.waiting = urnet::SidecarTeamAccessChangeList{SampleWaiting()};
  add("team-rules-waiting", some);
  add("team-rules-change-waiting", some, std::string(kChange) + "1");
  Snapshot mine = some;
  Change& waits = mine.waiting->front();
  waits.reason_id.clear();
  waits.needed_count = 3;
  mine.sign = urnet::SidecarTeamChangeSign{};
  mine.sign->id = 1;
  mine.sign->key = waits.key;
  mine.sign->state_id = urnet::SidecarTeamStepConfirm;
  add("team-sign", mine, std::string(kChange) + "1");
  mine.sign->state_id = urnet::SidecarTeamStepFailed;
  mine.sign->error_id = urnet::SidecarTeamErrorPresence;
  add("team-sign-refused", mine, std::string(kChange) + "1");
  mine.sign->state_id = urnet::SidecarTeamStepDone;
  mine.sign->signature_id = urnet::SidecarTeamSignatureProposed;
  add("team-sign-done", mine, std::string(kChange) + "1");
  // the recovery code of somebody whose rights come by a role of the Team's own
  Snapshot code = mine;
  code.sign->state_id = urnet::SidecarTeamStepConfirm;
  code.sign->signature_id.clear();
  Change& asks = code.waiting->front();
  asks.change_id = urnet::SidecarTeamChangeRecoveryCode;
  asks.subject = SampleSubject("ana@northwind.example");
  asks.roles.reset();
  asks.signers.reset();
  asks.signed_count = 0;
  asks.needed_count = 1;
  asks.completes = true;
  asks.needed_before = asks.needed_after = 0;
  add("team-sign-code-first", code, std::string(kChange) + "1");
  asks.replaces = asks.compromised = true;
  add("team-sign-code", code, std::string(kChange) + "1");
  // a cloud computer that a member's agents work on, and what an older app can't name
  asks.replaces = asks.compromised = false;
  asks.change_id = urnet::SidecarTeamChangeEnclaveAdmit;
  asks.subject->device_id = "019b5a10-0000-0000-0000-00000000000c";
  asks.enclave_ends_millis = asks.ends_millis + int64_t{30} * 86'400'000;
  asks.enclave_key_sha256 = "3b7c0f5a9d2e4c61b8a7f03e5d9c1a2b4f6e8d0c7a9b1e3f5d7c9a0b2e4f6a8c";
  add("team-sign-cloud", code, std::string(kChange) + "1");
  asks.change_id = "a_later_change";
  code.sign.reset();
  add("team-sign-unknown", code, std::string(kChange) + "1");
  Snapshot back = some;
  Change& recovery = back.waiting->front();
  recovery.change_id = urnet::SidecarTeamChangeDeviceAdmit;
  recovery.subject = recovery.signers->front();
  recovery.roles.reset();
  recovery.needed_before = recovery.needed_after = 0;
  recovery.recovery_wait = recovery.recovery_owner = true;
  recovery.reason_id = urnet::SidecarTeamChangeOnApprovals;
  add("team-rules-recovery", back, std::string(kChange) + "1");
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
  change.change->can_confirm = true;
  change.change->removed = urnet::StringList{"role:member -> self: sessions"};
  add("team-rules-change", change);
  change.change->state_id = urnet::SidecarTeamRulesStepDone;
  add("team-rules-changed", change);
  Snapshot unlock = Sample();
  unlock.computer_unlock = Unlock{urnet::SidecarTeamUnlockOn, "", 2};
  add("team-rules-unlock-on", unlock);
  unlock.change = RulesChange{};
  unlock.change->id = 1;
  unlock.change->change_id = urnet::SidecarTeamRulesUnlockOff;
  unlock.change->state_id = urnet::SidecarTeamRulesStepConfirm;
  unlock.change->can_confirm = true;
  add("team-rules-unlock-ask", unlock);
  unlock.change->state_id = urnet::SidecarTeamRulesStepFailed;
  unlock.change->error_id = urnet::SidecarTeamRulesErrorTests;
  add("team-rules-unlock-tests", unlock);
  AddEditingPreviews(add);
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
