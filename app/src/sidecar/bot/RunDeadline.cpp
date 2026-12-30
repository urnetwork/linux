// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunDeadline.hpp"

#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int64_t kMinute = 60'000;
constexpr int64_t kShortExtension = 15;
constexpr int64_t kLongExtension = 60;

using Deadline = urnet::SidecarRunDeadlineSnapshot;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// When the run is due and who said so: the person, or the agent's own proposal.
std::string DueWords(const urnet::SidecarRunCard& card) {
  if (card.due_millis <= 0) return T_("bot_deadline_none", "No deadline");
  std::string from;
  if (card.due_from == urnet::SidecarRunDuePerson) from = T_("bot_agents_you", "You");
  if (card.due_from == urnet::SidecarRunDueProposal)
    from = T_("plan_agent_proposal", "Agent’s proposal");
  if (card.due_from == urnet::SidecarRunDueDefault)
    from = T_("bot_deadline_default", "Default deadline");
  if (card.due_from == urnet::SidecarRunDueProgram) from = T_("bot_agent_program", "Program");
  if (card.due_from == urnet::SidecarRunDueParent)
    from = T_("bot_deadline_parent", "The agent that started it");
  if (card.due_from == urnet::SidecarRunDueSpec) from = T_("bot_deadline_spec", "Set at the start");
  return JoinFacts({Format(T_("bot_deadline_due", "Due {}"), ClockText(card.due_millis)), from});
}

std::string TitleWords(const urnet::SidecarRunCard& card) {
  if (card.phase == urnet::SidecarRunStopped) return T_("bot_run_stopped", "Stopped");
  if (card.overdue_minutes > 0) {
    return Format(T_("bot_deadline_overdue", "Overdue {}"),
                  WaitText(card.overdue_minutes * kMinute));
  }
  if (card.ready_millis > 0) return T_("bot_deadline_ready", "First pass ready");
  if (card.skeleton_working) return T_("bot_deadline_skeleton", "Skeleton working");
  if (card.remaining_minutes > 0) {
    return Format(T_("bot_deadline_estimate", "First pass in about {}"),
                  WaitText(card.remaining_minutes * kMinute));
  }
  return T_("bot_deadline_first", "First pass");
}

}  // namespace

bool HasDeadline(const urnet::SidecarRunCard& card) {
  return card.due_millis > 0 || card.ready_millis > 0 || card.overdue_minutes > 0 ||
         card.skeleton_working;
}

// ---- the card ------------------------------------------------------------------------

DeadlineCard::DeadlineCard(DeadlineActions actions)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), actions_(std::move(actions)) {
  line_ = Gtk::make_managed<Row>();
  line_->SetGo();
  line_->OnPress([this] { actions_.open(); });
  card_.Add(*line_);
  acts_ = Gtk::make_managed<ActionLine>(ButtonKind::Text);
  card_.AddBlock(*acts_);
  // the block goes with its actions
  acts_->property_visible().signal_changed().connect([this] {
    if (Gtk::Widget* row = acts_->get_ancestor(GTK_TYPE_LIST_BOX_ROW)) {
      row->set_visible(acts_->get_visible());
    }
  });
  acts_->get_ancestor(GTK_TYPE_LIST_BOX_ROW)->set_visible(false);
  append(card_);
  append(failed_);
  set_visible(false);
}

// The menu stays the same button, open or not, while what it offers is the same.
void DeadlineCard::ShowMenu(std::vector<Action> acts) {
  const bool stays =
      acts.size() == menu_.size() &&
      std::equal(acts.begin(), acts.end(), menu_.begin(), [](const Action& one, const Action& two) {
        return one.label == two.label && one.enabled == two.enabled;
      });
  menu_ = std::move(acts);
  if (menu_.empty()) {
    line_->SetGo();
    return;
  }
  if (stays) return;
  std::vector<Action> offered = menu_;
  for (size_t i = 0; i < offered.size(); ++i) {
    offered[i].run = [this, i] {
      // its own copy: what it does may set them anew
      if (i >= menu_.size()) return;
      if (const auto run = menu_[i].run) run();
    };
  }
  line_->SetMenu(offered);
}

void DeadlineCard::Show(const Deadline* snapshot, bool running) {
  const urnet::SidecarRunCard* card = snapshot && snapshot->card ? &*snapshot->card : nullptr;
  const bool due = card && HasDeadline(*card);
  const bool intent = card && !due && running && card->intent;
  set_visible(due || intent);
  if (!get_visible()) return;
  if (intent) {
    // without a deadline it says what it understood by its goal alone
    line_->SetTitle(T_("plan_understood", "What I understood"));
    line_->SetNoteLines(2);
    line_->SetNote(Shown(card->intent->goal.empty() ? card->intent->ask : card->intent->goal));
    line_->SetBusy(false);
    ShowMenu({});
    acts_->Set({});
    failed_.Show({});
    return;
  }
  const bool ready = card->ready_millis > 0;
  std::string parts;
  if (ready && card->later_count > 0) {
    parts = std::string(T_("bot_deadline_later", "Later")) + " " +
            OfText(card->later_kept_count, card->later_count);
  } else if (!ready && card->first_count > 0) {
    parts = OfText(card->first_checked_count, card->first_count);
  }
  line_->ShowWhole();
  line_->SetNoteLines(-1);
  line_->SetTitle(TitleWords(*card));
  line_->SetNote(JoinFacts({ready && card->due_millis <= 0 ? "" : DueWords(*card),
                            ready ? Format(T_("bot_deadline_delivered", "Delivered at {}"),
                                           ClockText(card->ready_millis))
                                  : "",
                            parts}));
  const bool idle = snapshot->act.empty();
  line_->SetBusy(!idle);

  const std::string run = card->run_id;
  const int64_t revision = card->revision;
  const auto extend = [this, run, revision, idle](int64_t minutes) {
    return Action{"+" + WaitText(minutes * kMinute),
                  [this, run, revision, minutes] { actions_.extend(run, revision, minutes); },
                  false, idle};
  };
  std::vector<Action> acts;
  if (card->can_review) {
    acts.push_back({T_("bot_deadline_reviewed", "Reviewed"),
                    [this, run, revision] { actions_.review(run, revision); }, false, idle});
  }
  if (card->can_extend) acts.push_back(extend(kShortExtension));
  if (card->can_stop) {
    acts.push_back({T_("bot_deadline_stop", "Stop now"),
                    [this, run, revision] { actions_.stop(run, revision); }, true, idle});
  }
  if (card->can_extend) acts.push_back(extend(kLongExtension));
  if (card->can_change_due) {
    acts.push_back(
        {T_("change", "Change"), [this, shown = *card] { actions_.change(shown); }, false, idle});
    if (card->due_millis > 0) {
      acts.push_back({T_("bot_deadline_none", "No deadline"),
                      [this, run, revision] { actions_.removeDue(run, revision); }, false, idle});
    }
  }
  const bool inMenu = folded_ && !card->can_review;
  ShowMenu(inMenu ? acts : std::vector<Action>{});
  acts_->Set(inMenu ? std::vector<Action>{} : std::move(acts));
  failed_.Show(
      snapshot->failed_act.empty()
          ? ""
          : FailedWords(snapshot->failed_reason.empty() ? "failed" : snapshot->failed_reason));
}

// ---- the details ----------------------------------------------------------------------

RunDetails::RunDetails(DeadlineActions actions)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), actions_(std::move(actions)) {
  append(parts_);
  append(failed_);
}

void RunDetails::Show(const urnet::SidecarBotRunSession* session, const Deadline* snapshot) {
  // the thread's own numbers change with each answer: only what is shown here counts
  nlohmann::json shown = nlohmann::json::array();
  if (session) shown.push_back({session->strength_id, session->tainted});
  if (snapshot) {
    shown.push_back(snapshot->act);
    if (snapshot->card) shown.push_back(*snapshot->card);
  }
  const std::string digest = shown.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  failed_.Show(
      !snapshot || snapshot->failed_act.empty()
          ? ""
          : FailedWords(snapshot->failed_reason.empty() ? "failed" : snapshot->failed_reason));
  if (digest == digest_) return;
  digest_ = digest;
  std::string focused;
  for (const auto& [name, button] : buttons_) {
    if (button->has_focus()) focused = name;
  }
  Build(session, snapshot);
  const auto again = buttons_.find(focused);
  if (again != buttons_.end()) again->second->grab_focus();
}

void RunDetails::AddHeading(const Glib::ustring& title) {
  auto* heading = MakeSectionTitle(title);
  if (parts_.get_first_child()) heading->set_margin_top(8);
  parts_.append(*heading);
}

// Texts that the run goes by, each whole, with a quiet line under one that has it.
void RunDetails::AddWords(const Glib::ustring& title,
                          const std::vector<std::pair<std::string, std::string>>& parts) {
  Group* group = nullptr;
  for (const auto& [text, detail] : parts) {
    if (text.empty()) continue;
    if (!group) {
      AddHeading(title);
      group = Gtk::make_managed<Group>();
      parts_.append(*group);
    }
    auto* block = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    block->set_valign(Gtk::Align::CENTER);
    block->append(*MakeOutside(text));
    if (!detail.empty()) block->append(*MakeOutside(detail, "ur-sc-detail"));
    group->AddBlock(*block);
  }
}

// What the run understood, said before it starts and kept in reach while it works.
void RunDetails::AddIntent(const urnet::SidecarRunCard& card) {
  if (!card.intent) return;
  const auto& intent = *card.intent;
  if (!intent.goal.empty())
    AddWords(T_("plan_understood", "What I understood"), {{intent.goal, ""}});
  std::vector<std::pair<std::string, std::string>> asks;
  for (const auto& ask : ValuesOf(intent.asks)) asks.emplace_back(ask.text, ask.answered);
  if (asks.empty()) asks.emplace_back(intent.ask, "");
  AddWords(T_("plan_request", "Your request"), asks);
  AddWords(T_("plan_done_when", "Done when"), {{intent.done, ""}});
  std::vector<std::pair<std::string, std::string>> first;
  for (const std::string& part : ValuesOf(intent.first_pass)) first.emplace_back(part, "");
  AddWords(T_("bot_deadline_first", "First pass"), first);
  if (intent.first_pass_minutes > 0) {
    parts_.append(*MakeNote(Format(T_("bot_deadline_estimate", "First pass in about {}"),
                                   WaitText(intent.first_pass_minutes * kMinute))));
  }
  std::vector<std::pair<std::string, std::string>> later;
  for (const auto& part : ValuesOf(intent.later)) later.emplace_back(part.text, part.why);
  AddWords(T_("bot_deadline_later", "Later"), later);
  std::vector<std::pair<std::string, std::string>> also;
  for (const auto& part : ValuesOf(intent.also)) also.emplace_back(part.text, part.why);
  AddWords(T_("plan_offer", "Optional work"), also);
  std::vector<std::pair<std::string, std::string>> unclear;
  for (const auto& part : ValuesOf(intent.unclear)) unclear.emplace_back(part.text, part.takes);
  AddWords(T_("plan_assumption", "Assumption"), unclear);
}

void RunDetails::AddAction(Row& row, const std::string& name, const Glib::ustring& label,
                           bool enabled, std::function<void()> run) {
  row.SetAction({label, std::move(run), false, enabled});
  // the button at the row's end
  std::vector<Gtk::Widget*> look = {&row};
  while (!look.empty()) {
    Gtk::Widget* widget = look.back();
    look.pop_back();
    if (dynamic_cast<Gtk::Button*>(widget)) buttons_[name] = widget;
    for (auto* child = widget->get_first_child(); child; child = child->get_next_sibling()) {
      look.push_back(child);
    }
  }
}

void RunDetails::Build(const urnet::SidecarBotRunSession* session, const Deadline* snapshot) {
  buttons_.clear();
  while (auto* child = parts_.get_first_child()) parts_.remove(*child);
  std::string strength;
  if (session && session->strength_id == "strong")
    strength = T_("bot_harness_strong", "Strong harness");
  if (session && session->strength_id == "weak") strength = T_("bot_harness_weak", "Weak harness");
  if (!strength.empty()) {
    auto* group = Gtk::make_managed<Group>();
    auto* row = Gtk::make_managed<Row>(strength);
    row->ShowWhole();
    row->SetNote(T_("bot_harness_strength_explanation",
                    "More structure for smaller models, less for strong ones."));
    group->Add(*row);
    parts_.append(*group);
  }
  if (session && session->tainted)
    parts_.append(*MakeNote(T_("private_outside",
                               "This run read outside content. "
                               "Check the destination.")));
  if (!snapshot || !snapshot->card) return;
  const urnet::SidecarRunCard& card = *snapshot->card;
  const bool idle = snapshot->act.empty();

  auto* due = Gtk::make_managed<Group>();
  auto* when = Gtk::make_managed<Row>(DueWords(card));
  when->ShowWhole();
  due->Add(*when);
  parts_.append(*due);
  AddIntent(card);

  const auto& passes = ValuesOf(card.results);
  if (!passes.empty()) {
    auto* group = Gtk::make_managed<Group>();
    group->set_margin_top(8);
    for (const auto& pass : passes) {
      auto* row = Gtk::make_managed<Row>(pass.kind == urnet::SidecarRunResultFirstPass
                                             ? T_("bot_deadline_first", "First pass")
                                         : pass.kind == urnet::SidecarRunResultNotKept
                                             ? T_("bot_deadline_tried", "Tried, not kept")
                                             : T_("bot_deadline_later", "Later"));
      row->SetNote(JoinFacts({Shown(pass.checks), Shown(pass.detail), Shown(pass.review)}));
      if (pass.at_millis > 0) row->SetValue(ClockText(pass.at_millis));
      group->Add(*row);
    }
    parts_.append(*group);
  }

  // the plan's later steps in their order, which the person sets by moving one up
  const auto& movable = ValuesOf(card.movable);
  if (!movable.empty()) {
    AddHeading(T_("programs_plan_steps", "Steps"));
    auto* group = Gtk::make_managed<Group>();
    for (size_t i = 0; i < movable.size(); ++i) {
      auto* row = Gtk::make_managed<Row>(Shown(movable[i].title));
      row->ShowWhole();
      if (movable[i].minutes > 0) row->SetNote(WaitText(movable[i].minutes * kMinute));
      if (i > 0) {
        AddAction(
            *row, "up " + movable[i].step_id, T_("bot_deadline_move_up", "Move up"), idle,
            [this, run = card.run_id, revision = card.revision, step = movable[i].step_id,
             before = movable[i - 1].step_id] { actions_.moveStep(run, revision, step, before); });
      }
      group->Add(*row);
    }
    parts_.append(*group);
  }

  const auto& cuts = ValuesOf(card.cuts);
  if (!cuts.empty()) {
    AddHeading(T_("bot_deadline_later", "Later"));
    auto* group = Gtk::make_managed<Group>();
    for (const auto& cut : cuts) {
      auto* row = Gtk::make_managed<Row>(Shown(cut.title));
      row->ShowWhole();
      row->SetNote(Shown(cut.why));
      if (cut.can_move_back) {
        AddAction(*row, "back " + cut.step_id, T_("bot_deadline_move_back", "Move back"), idle,
                  [this, run = card.run_id, revision = card.revision, step = cut.step_id] {
                    actions_.moveBack(run, revision, step);
                  });
      }
      group->Add(*row);
    }
    parts_.append(*group);
  }

  const auto& hosts = ValuesOf(card.hosts);
  if (hosts.empty()) return;
  if (card.cpu_percent >= 0) {
    AddHeading(
        Format(T_("bot_deadline_cpu", "CPU {0}% on {1} hosts"), card.cpu_percent, hosts.size()));
  }
  auto* group = Gtk::make_managed<Group>();
  for (const auto& host : hosts) {
    auto* row = Gtk::make_managed<Row>(Shown(host.name.empty() ? host.device_id : host.name));
    row->SetNote(JoinFacts(
        {Format(T_("bot_deadline_processor", "CPU {}%"), host.cpu_percent),
         host.memory_bytes > 0
             ? Format(T_("bot_deadline_memory", "RAM {0} / {1}"),
                      StoredSize(host.memory_used_bytes), StoredSize(host.memory_bytes))
             : "",
         host.disk_bytes > 0 ? Format(T_("bot_deadline_storage", "Storage {0} / {1}"),
                                      StoredSize(host.disk_used_bytes), StoredSize(host.disk_bytes))
                             : ""}));
    group->Add(*row);
  }
  parts_.append(*group);
}

}  // namespace urnw::sidecar::bot
