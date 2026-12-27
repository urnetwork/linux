// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/AgentAccess.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/AgentAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

// Why an answer can't go out any more. One that this version doesn't know only leaves Don't
// send, as the core says.
std::string BlockedText(const std::string& id) {
  if (id == urnet::SidecarAgentBlockedLong)
    return T_("agent_access_answer_long", "This answer is too long to send.");
  if (id == urnet::SidecarAgentBlockedEnded)
    return T_("agent_access_answer_ended",
              "Their access has ended, so it can't be sent any more.");
  return {};
}

}  // namespace

AgentAccess::AgentAccess(Gtk::Widget& over, Column& into, std::string name, Act act)
    : name_(std::move(name)), act_(std::move(act)), end_(over) {
  into.AddCard(notice_);
  // over who has access: what waits for the person's word is the first thing here
  into.AddBlock(answers_);
  title_ = into.AddTitle(T_("approval_field_access", "Access"));
  into.AddBlock(read_);
  waysTitle_ = into.AddTitle(T_("agent_access_way", "How a teammate's tasks are worked on"));
  into.AddCard(changed_);
  into.AddCard(ways_);
  bound_ = into.AddNote({});
  into.AddCard(shown_);
  said_ = into.AddNote({});
  who_ = into.AddTitle(T_("repo_access_who", "Who has access"));
  nobody_ = into.AddNote(T_("repo_access_nobody", "Nobody else has access."));
  into.AddCard(people_);
  Show(nullptr);
}

void AgentAccess::Show(const Snapshot* snapshot) {
  const Page* page = snapshot && snapshot->page && snapshot->page->name == name_
                         ? &*snapshot->page
                         : nullptr;
  const std::string read = page ? page->read_id : std::string();
  const bool shows = read == urnet::SidecarReadContent;
  const bool loads = read == urnet::SidecarReadLoading;
  notice_.Show(shows && snapshot->notice ? account::AgentAccessNotice(*snapshot->notice) : "",
               Action{T_("got_it", "Got it"), [this] {
                        act_([](const Controller& c) { c.dismissNotice(); });
                      }});
  const bool manages = shows && page->can_manage;
  static const std::vector<Waiting> noAnswers;
  ShowAnswers(manages ? ValuesOf(page->answers) : noAnswers);
  ReadView view;
  view.body = loads ? ReadBody::Loading : ReadBody::Content;
  read_.Show(view);
  ShowWays(shows ? page : nullptr);
  ShowShown(shows ? page : nullptr);
  title_->set_visible(loads || shown_.get_visible() || said_->get_visible());
  static const std::vector<Access> noAccess;
  const std::vector<Access>& people = manages ? ValuesOf(page->access) : noAccess;
  who_->set_visible(manages);
  nobody_->set_visible(manages && people.empty());
  std::vector<std::string> keys;
  for (const Access& access : people) keys.push_back(access.key);
  people_.Show(keys, [&](Row& row, size_t at) { DrawAccess(row, people[at]); });
  ShowEnd(manages && snapshot->end && !snapshot->end->is_own_access ? &*snapshot->end : nullptr);
}

// Every word under a way and the bound stand there whole: showing the session agrees to them.
void AgentAccess::ShowWays(const Page* page) {
  static const std::vector<urnet::SidecarTeamAgentWay> none;
  const auto& all = page ? ValuesOf(page->ways) : none;
  const urnet::SidecarTeamAgentWay* picked = nullptr;
  for (const auto& way : all) {
    if (way.id == page->way_id) picked = &way;
  }
  const bool chooses = page && page->can_choose_way && 1 < all.size();
  std::vector<const urnet::SidecarTeamAgentWay*> shown;
  std::vector<std::string> keys;
  for (const auto& way : all) {
    if (!chooses && &way != picked) continue;
    shown.push_back(&way);
    keys.push_back(way.id);
  }
  waysTitle_->set_visible(!shown.empty());
  changed_.Show(page && page->way_changed
                    ? T_("agent_access_way_changed",
                         "How this session is shared can't be kept as you agreed. Nothing more "
                         "is done for teammates until you look at it and show the session again.")
                    : "");
  ways_.Show(keys, [&](Row& row, size_t at) {
    const urnet::SidecarTeamAgentWay& way = *shown[at];
    const std::string harness = InSentence(account::OneLineOf(way.harness_name));
    const bool program = way.id == urnet::SidecarAgentWayProgram;
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (program) {
      row.SetTitle(Format(T_("agent_access_way_program", "By {}"), harness));
      row.SetNote(Format(T_("agent_access_way_program_note",
                            "It works on a copy: this session, and the files that git tracks in "
                            "its folder. {} gets none of its own tools for it, only ours to "
                            "read and change that copy. Your session and your files stay as "
                            "they are."),
                         harness) +
                  "\n" + account::AgentProgramTerms(way.harness_name));
    } else if (way.id == urnet::SidecarAgentWayCopy) {
      row.SetTitle(T_("agent_access_way_copy", "By URnetwork's harness"));
      row.SetNote(Format(T_("agent_access_way_copy_note",
                            "It works on a copy: this session as it is when you show it, and "
                            "the files that git tracks in its folder. {} isn't used, and your "
                            "session and your files stay as they are."),
                         harness));
    } else {
      row.SetTitle(account::OneLineOf(way.id));
      row.SetNote({});
    }
    if (!chooses) {
      row.SetValue({});
      row.OnPress({});
      return;
    }
    row.SetChoice(&way == picked);
    row.OnPress([this, id = way.id] { act_([id](const Controller& c) { c.setWay(id); }); });
  });
  const std::string bound = picked ? account::AgentBound(*picked) : std::string();
  bound_->set_text(bound);
  bound_->set_visible(!bound.empty());
}

// The switch, or in its place why there is none: the device it can be done on, or the team's
// rules.
void AgentAccess::ShowShown(const Page* page) {
  const bool can = page && page->can_manage && page->can_show;
  const bool elsewhere = page && !page->can_manage;
  shown_.Show(can         ? std::vector<std::string>{"shown"}
              : elsewhere ? std::vector<std::string>{"elsewhere"}
                          : std::vector<std::string>{},
              [&](Row& row, size_t) {
                row.SetTitle(T_("agent_access_for_team", "Show this session to the team"));
                row.ShowWhole();
                row.SetNoteLines(-1);
                if (elsewhere) {
                  row.SetNote(account::AgentOnlyOn(page->answered_on_name));
                  return;
                }
                row.SetNote(page->shown
                                ? T_("agent_access_for_team_on",
                                     "Your team sees its name and the device it runs on. "
                                     "Teammates can ask to use it, and you decide.")
                                : T_("agent_access_for_team_off",
                                     "Your team doesn't see this session."));
                if (page->way_changed) {
                  // what was agreed to is over, so this agrees anew
                  row.SetAction({T_("agent_access_way_again", "Show it like this"),
                                 [this] {
                                   act_([](const Controller& c) { c.setShown(true); });
                                 },
                                 false, !page->is_changing});
                } else {
                  row.SetSwitch(page->shown, [this](bool on) {
                    act_([on](const Controller& c) { c.setShown(on); });
                  });
                }
                row.SetBusy(page->is_changing);
              });
  std::string said;
  if (page && !elsewhere && !page->can_show &&
      page->show_reason_id == urnet::SidecarAgentShowClosed) {
    said = account::AgentAccessError(urnet::SidecarTeamAgentErrorRules, {});
  }
  said_->set_text(said);
  said_->set_visible(!said.empty());
}

// ---- the answers that wait ----

void AgentAccess::ShowAnswers(const std::vector<Waiting>& answers) {
  std::map<std::string, AnswerCard> cards = std::exchange(cards_, {});
  Gtk::Widget* before = nullptr;
  for (const Waiting& answer : answers) {
    // another text has another id, so a card never changes what is read on it
    auto held = cards.extract(answer.id);
    AnswerCard card = held ? held.mapped() : MakeAnswer(answer);
    if (before) {
      answers_.reorder_child_after(*card.group, *before);
    } else {
      answers_.reorder_child_at_start(*card.group);
    }
    before = card.group;
    const std::string blocked = BlockedText(answer.blocked_id);
    card.why->set_text(blocked);
    card.why->set_visible(!blocked.empty());
    const bool acts = answer.is_sending || answer.is_keeping;
    SetButtonBusy(*card.send, answer.is_sending);
    SetButtonBusy(*card.keep, answer.is_keeping);
    card.send->set_visible(answer.can_send || answer.is_sending);
    card.send->set_sensitive(answer.can_send && !acts);
    card.keep->set_sensitive(!acts);
    cards_.emplace(answer.id, card);
  }
  for (auto& [id, card] : cards) answers_.remove(*card.group);
  answers_.set_visible(!answers.empty());
}

// Whole and as it goes out, over two answers of the same weight: neither is chosen ahead.
AgentAccess::AnswerCard AgentAccess::MakeAnswer(const Waiting& answer) {
  const std::string person = account::AgentPerson(answer.person_name, {});
  const auto section = [](const Glib::ustring& title) { return MakeWords(title, "ur-sc-detail"); };
  AnswerCard card;
  card.group = Gtk::make_managed<Group>();
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  box->append(*MakeWords(Format(T_("agent_access_answer_ready", "{0} has an answer for {1}"),
                                InSentence(account::OneLineOf(answer.agent_name)), person)));
  box->append(*section(T_("agent_access_task", "Their task")));
  box->append(*MakeOutside("“" + answer.task_text + "”"));
  box->append(*section(T_("agent_access_answer", "Answer")));
  // the core sends it only as it is here: nothing is left out for being strange
  box->append(*MakeWords(answer.text, "ur-sc-body", true));
  card.until = MakeWords(
      answer.until_millis > 0
          ? Format(T_("agent_access_answer_until", "If you don't send it by {}, they don't "
                                                   "get it."),
                   InSentence(account::DayAndTime(answer.until_millis)))
          : std::string(),
      "ur-sc-detail");
  card.until->set_visible(answer.until_millis > 0);
  box->append(*card.until);
  card.why = MakeWords({}, "ur-sc-warned");
  box->append(*card.why);
  auto* acts = Gtk::make_managed<WrapBox>();
  card.keep = MakeButton(ButtonKind::Secondary, {T_("agent_access_answer_keep", "Don't send"),
                                                 [this, id = answer.id] {
                                                   act_([id](const Controller& c) {
                                                     c.keepAnswer(id);
                                                   });
                                                 }});
  card.send = MakeButton(ButtonKind::Secondary,
                         {Format(T_("agent_access_answer_send", "Send the answer to {}"), person),
                          [this, id = answer.id] {
                            act_([id](const Controller& c) { c.sendAnswer(id); });
                          }});
  for (Gtk::Button* button : {card.keep, card.send}) {
    WrapButton(*button);
    acts->Append(*button);
  }
  box->append(*acts);
  card.group->AddBlock(*box);
  answers_.append(*card.group);
  return card;
}

// ---- who has access ----

void AgentAccess::DrawAccess(Row& row, const Access& access) {
  const std::string who = account::OneLineOf(
      access.person_name.empty() ? access.device_name : access.person_name);
  row.ShowWhole();
  row.SetTitle(who.empty() ? account::PersonName({}) : who);
  row.SetNoteLines(-1);
  const std::string facts =
      JoinFacts({account::AgentLevelText(access.level_id), account::AgentUntil(access.until_millis),
                 access.level_id == urnet::SidecarAgentLevelPrompt && !access.limit_text.empty()
                     ? Format(T_("agent_access_spent_of", "{0} of {1} spent"),
                              InSentence(account::Outside(access.spent_text)),
                              InSentence(account::Outside(access.limit_text)))
                     : std::string(),
                 access.bound_id == urnet::SidecarAgentBoundProgram ||
                         access.bound_id == urnet::SidecarAgentBoundTime
                     ? Format(T_("agent_access_tasks_used", "{0} of {1} tasks used"),
                              CountText(access.task_used_count), CountText(access.task_count))
                     : std::string()});
  const std::string works =
      access.is_working ? std::string(T_("agent_access_works_for_them", "Working for them now"))
                        : std::string();
  row.SetNote(facts + (facts.empty() || works.empty() ? "" : "\n") + works);
  // it stays until the core says that it ended
  row.SetAction({T_("repo_access_end", "End access"),
                 [this, key = access.key] {
                   end_.Close();
                   act_([key](const Controller& c) { c.askEnd(key); });
                 },
                 true, !access.is_ending});
  row.SetBusy(access.is_ending);
}

void AgentAccess::ShowEnd(const urnet::SidecarTeamAgentEnd* end) {
  if (!end) {
    end_.Close();
    endId_ = 0;
    return;
  }
  const int64_t id = end->id;
  if (id != endId_) end_.Close();
  endId_ = id;
  if (!end_.Open(Format(T_("agent_access_end_title", "End {}'s access to this session?"),
                        account::AgentPerson(end->person_name, end->device_name)),
                 [this] { act_([](const Controller& c) { c.cancelEnd(); }); }))
    return;
  end_.column().append(*MakeParagraph(
      T_("agent_access_end_line",
         "It stops working for them, and nothing new starts. What is already being paid may "
         "still finish.")));
  end_.SetAct(T_("repo_access_end", "End access"), true);
  end_.ShowAct(true, false, [this, id] {
    act_([id](const Controller& c) { c.confirmEnd(id); });
  });
}

}  // namespace urnw::sidecar::bot
