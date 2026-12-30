// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/AgentScreen.hpp"

#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/WorkLine.hpp"
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarAgentViewController;

constexpr const char* kSummaries = "summaries";
constexpr const char* kThreads = "threads";
constexpr const char* kChildren = "children";
constexpr const char* kRuns = "runs";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

unsigned long Many(int64_t count) { return static_cast<unsigned long>(count); }

}  // namespace

AgentScreen::AgentScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, Shown(context.route.argument), std::move(link)),
      name_(context.route.argument),
      opener_(*this, context, link_) {
  content_.SetUnder(0);
  content_.AddCard(facts_);
  auto* parts = content_.AddGroup();
  // right under the facts, which end with its model and its harness
  library_ = Gtk::make_managed<Row>(T_("skill_library_title", "Skill library"));
  library_->ShowWhole();
  parts->Add(*library_);
  started_ = Gtk::make_managed<Row>();
  parts->Add(*started_);
  const auto part = [parts](const Glib::ustring& title) {
    auto* row = Gtk::make_managed<Row>(title);
    parts->Add(*row);
    return row;
  };
  summary_ = part(T_("bot_agent_summary", "Latest summary"));
  summary_->SetNoteLines(2);
  threads_ = part(T_("bot_agent_threads", "Threads"));
  children_ = part(Format(T_("bot_agents_started_by", "Started by {}"), InSentence(Shown(name_))));
  runs_ = part(T_("bot_sessions_title", "Sessions"));
  reviewer_ = part(T_("delivery_review_title", "Independent review before delivery"));
  reviewer_->SetGo();
  reviewer_->OnPress([this] { this->context().open(ReviewerRoute(name_)); });
  // its mentor and its memory are chosen on the session that is open here
  amplifiers_ = part(T_("amp_title", "Amplifiers: get more from your AI"));
  amplifiers_->SetGo();
  amplifiers_->OnPress([this] {
    if (shown_ && shown_->facts)
      this->context().open(AmplifiersRoute(shown_->facts->open_agent_id));
  });
  read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });
  column().AddBlock(read_);
  // not a part of what is read of the session: an answer that waits and somebody's access are
  // still decided on here once the session has ended
  shared_.SetUnder(0);
  access_.emplace(*this, shared_, name_,
                  [this](std::function<void(const AgentAccess::Controller&)> act) {
                    if (accessHolder_) accessHolder_->Act(std::move(act));
                  });
  column().AddBlock(shared_);
  ShowAccess(nullptr);
  mail_.SetUnder(0);
  address_.emplace(*this, mail_, [this](std::function<void(const AgentAddress::Controller&)> act) {
    if (addressHolder_) addressHolder_->Act(std::move(act));
  });
  column().AddBlock(mail_);
  ShowAddress(nullptr);
  // apart from what it has, and the last
  column().AddCard(end_);

  summaries_.set_visible(false);
  inner().AddCard(summaries_);
  inner().AddCard(list_);

  // its runs are read through the bot's harness
  HoldHarness();
  Open([name = name_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openAgentViewController(api, name);
  });
  // whether the team may use it, by the same name
  accessHolder_ = &Hold<AgentAccess::Controller, AgentAccess::Snapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openTeamAgentsViewController(api);
      },
      [this](const AgentAccess::Snapshot* access) { ShowAccess(access); },
      [name = name_](const AgentAccess::Controller& c) { c.openPage(name); });
  addressHolder_ = &Hold<AgentAddress::Controller, AgentAddress::Snapshot>(
      [name = name_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openAgentMailAddressViewController(api, name);
      },
      [this](const AgentAddress::Snapshot* address) { ShowAddress(address); });
  // the rows' times
  minute_ = Glib::signal_timeout().connect_seconds(
      [this] {
        if (get_mapped() && shown_) DrawParts();
        return true;
      },
      60);
}

AgentScreen::~AgentScreen() { minute_.disconnect(); }

void AgentScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const ReadView view =
      ReadViewFor(snapshot, ReadWords{T_("bot_agent_gone", "This is no longer available"),
                                      T_("something_went_wrong", "Something went wrong.")});
  read_.Show(view);
  const bool reads = snapshot && snapshot->facts && view.body == ReadBody::Content;
  if (!reads) end_.Show({}, [](Row&, size_t) {});
  if (snapshot && snapshot->facts) {
    DrawFacts();
    DrawParts();
    DrawAddress();
    if (reads) DrawEnd();
  } else if (!part_.empty()) {
    // what it had goes with it
    OpenPart("");
  }
  DrawThread();
  ShowButton(snapshot && snapshot->can_message
                 ? std::optional<Action>(Action{
                       Format(T_("bot_agent_message", "Message {}"), InSentence(Shown(name_))),
                       [this] {
                         // the feed beside the run, where it is
                         // there to go back to
                         if (!link_->writeTo) {
                           context().open(FeedRoute(name_));
                           return;
                         }
                         link_->writeTo(name_);
                         const auto follow = context().follow;
                         follow(Section::Bot, {});
                       }})
                 : std::nullopt);
}

void AgentScreen::ShowAccess(const AgentAccess::Snapshot* access) {
  access_->Show(access);
  shared_.set_visible(access_->isShown());
}

void AgentScreen::ShowAddress(const AgentAddress::Snapshot* address) {
  addressShown_ = address ? std::optional<AgentAddress::Snapshot>(*address) : std::nullopt;
  DrawAddress();
}

void AgentScreen::DrawAddress() {
  address_->Show(addressShown_ ? &*addressShown_ : nullptr,
                 shown_ && shown_->facts && shown_->facts->retired);
  mail_.set_visible(address_->isShown());
}

void AgentScreen::DrawFacts() {
  const auto& facts = *shown_->facts;
  FactsCard::Facts lines;
  const auto add = [&lines](const char* label, const std::string& value) {
    if (value.find_first_not_of(" \t\n") != std::string::npos) lines.emplace_back(label, value);
  };
  // what its run did so far, where that reports no plan
  add(T_("bot_agent_status", "Status"),
      JoinFacts({AgentStateWords(facts.state, facts.retired, facts.stopped),
                 WorkCountsWords(facts.counts), UnverifiedWords(facts.trusted)}));
  add(T_("bot_agent_task", "Task"), JoinFacts({Shown(facts.task), Shown(facts.activity)}));
  add(T_("bot_agent_runs_on", "Runs on"), Shown(facts.host_name));
  add(T_("bot_agent_model", "Model"), NameOfModel(facts.model_name, facts.model));
  add(T_("bot_agent_harness", "Harness"),
      JoinFacts({Shown(facts.harness),
                 facts.strength == "strong" ? T_("bot_harness_strong", "Strong harness")
                 : facts.strength == "weak" ? T_("bot_harness_weak", "Weak harness")
                                            : ""}));
  facts_.Show(lines);
}

// What came of ending it, where that isn't simply done.
std::string AgentScreen::NotEnded(const std::string& outcome) const {
  const std::string name = InSentence(Shown(name_));
  if (outcome == urnet::SidecarAgentEndNotHere)
    return Format(T_("bot_agent_end_not_here",
                     "{} doesn’t work on this device. End it on the device it works on."),
                  name);
  if (outcome == urnet::SidecarAgentEndFailed)
    return Format(T_("bot_agent_end_failed", "{} couldn’t be ended. Try again."), name);
  if (outcome == urnet::SidecarAgentEndUnsure)
    return Format(T_("bot_agent_end_unsure", "No answer came. {} may have ended."), name);
  return {};
}

void AgentScreen::DrawEnd() {
  const bool done = shown_->end_outcome == urnet::SidecarAgentEndDone;
  const std::string why = NotEnded(shown_->end_outcome);
  // whether it can be ended, and here, is the core's word
  const bool offers = !done && (shown_->can_end || shown_->ending);
  std::vector<std::string> keys;
  if (done || offers || !why.empty()) keys = {done ? "done" : offers ? "end" : "why"};
  end_.Show(keys, [&](Row& row, size_t) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (done) {
      row.SetTitle(Format(T_("bot_agent_end_done", "{} has ended."), InSentence(Shown(name_))));
      row.SetNote(shown_->end_retired
                      ? std::string()
                      : std::string(T_("bot_agent_end_later",
                                       "It leaves the lists on your other devices once this one "
                                       "is online.")));
      return;
    }
    if (!offers) {
      row.SetTitle(why);
      return;
    }
    row.SetTitle(T_("bot_agent_end", "End"));
    row.SetNote(why);
    row.SetDanger(true);
    row.OnPress([this] { AskEnd(); });
    row.SetBusy(shown_->ending);
  });
}

void AgentScreen::AskEnd() {
  if (!shown_ || !shown_->can_end || shown_->ending) return;
  Question question;
  question.title = Format(T_("bot_agent_end_title", "End {}?"), InSentence(Shown(name_)));
  question.body = T_("bot_agent_end_body",
                     "This can’t be undone. Its work on this device stops, and it leaves your "
                     "lists. What it wrote stays. A session in another program, such as Claude "
                     "Code, goes on without it.");
  question.act = T_("bot_agent_end", "End");
  question.danger = true;
  Confirm(*this, question, [this] { Act([](const Controller& c) { c.end(); }); });
}

// How many of a thing it has and the way to them, or that there are none.
void AgentScreen::SetPart(Row& row, const char* part, int64_t count, const std::string& none) {
  if (count == 0) {
    row.SetNote(none);
    row.SetValue("");
    row.OnPress({});
  } else {
    row.SetNote("");
    row.SetGo(CountText(count));
    row.OnPress([this, part = std::string(part)] { OpenPart(part); });
  }
  row.SetSelected(!openKey().empty() && openKey() == part);
}

void AgentScreen::DrawParts() {
  if (!shown_ || !shown_->facts) return;
  const auto& facts = *shown_->facts;
  const std::string unavailable = UnavailableLine({});

  library_->set_visible(shown_->can_set_skill_library);
  library_->SetSwitch(shown_->skill_library_on, [this](bool on) {
    Act([on](const Controller& c) { c.setSkillLibraryOn(on); });
  });
  const std::string unsaved = settings::SkillLibraryErrorWords(shown_->skill_library_error_id,
                                                              shown_->skill_library_error_text);
  library_->SetCaution(unsaved);
  if (std::exchange(libraryHeard_, unsaved) != unsaved) Announce(*library_, unsaved);

  const std::string when = AgoText(facts.started_at_millis);
  started_->set_visible(!facts.parent_name.empty() || !when.empty());
  if (!facts.parent_name.empty()) {
    const std::string parent = InSentence(Shown(facts.parent_name));
    started_->SetTitle(
        when.empty() ? Format(T_("bot_agents_started_by", "Started by {}"), parent)
                     : Format(T_("bot_agent_started_by_at", "Started by {0} {1}"), parent, when));
    started_->SetGo();
    started_->OnPress([this, name = facts.parent_name] { context().open(AgentRoute(name)); });
  } else {
    started_->SetTitle(Format(T_("bot_agent_started_by_you_at", "Started by you {}"), when));
    started_->SetValue("");
    started_->OnPress({});
  }

  const auto& summaries = ValuesOf(shown_->summaries);
  if (summaries.empty()) {
    SetPart(*summary_, kSummaries, 0, T_("bot_agent_no_summaries", "No summaries available"));
  } else {
    const auto& latest = summaries.front();
    SetPart(*summary_, kSummaries, 1, "");
    summary_->SetGo();
    summary_->SetNote(latest.withheld
                          ? std::string(T_("bot_agent_summary_withheld", "Summary withheld"))
                          : Shown(latest.text));
  }
  SetPart(*threads_, kThreads, shown_->thread_count, T_("bot_agent_no_threads", "No threads yet"));
  SetPart(*children_, kChildren, shown_->child_count, "");
  children_->set_visible(shown_->child_count > 0);
  DrawRuns(unavailable);
  reviewer_->set_visible(!facts.retired);
  amplifiers_->set_visible(!facts.retired && !facts.open_agent_id.empty());
  DrawInner();
}

void AgentScreen::DrawRuns(const std::string& unavailable) {
  const std::string state = shown_->runs_read ? shown_->runs_read->state : "";
  if (state == urnet::SidecarReadFailed) {
    // made once, so the focus stays on it
    if (!runsFailed_) {
      runs_->OnPress({});
      runs_->SetNote(T_("something_went_wrong", "Something went wrong."));
      runs_->SetAction(
          {T_("retry", "Retry"), [this] { Act([](const Controller& c) { c.retry(); }); }});
    }
    runsFailed_ = true;
    return;
  }
  runsFailed_ = false;
  // no harness runs on this device, so there is nothing its runs could be read through
  SetPart(*runs_, kRuns, shown_->run_count,
          state == urnet::SidecarReadLoading ? T_("loading", "Loading...")
          : state == urnet::SidecarReadContent || state == urnet::SidecarReadEmpty
              ? T_("bot_agent_no_runs", "No sessions yet")
              : unavailable);
}

// ---- a page of one of them -----------------------------------------------------------------

std::string AgentScreen::PartTitle(const std::string& part) const {
  // how many there are, where not all of them are here
  const auto counted = [](const std::string& title, int64_t count, size_t here) {
    return static_cast<int64_t>(here) < count
               ? Format(T_("bot_sessions_group_count", "{0} ({1})"), title, CountText(count))
               : title;
  };
  if (part == kSummaries) return T_("bot_agent_summary", "Latest summary");
  if (part == kThreads) {
    return counted(T_("bot_agent_threads", "Threads"), shown_->thread_count,
                   ValuesOf(shown_->threads).size());
  }
  if (part == kChildren) {
    return counted(Format(T_("bot_agents_started_by", "Started by {}"), InSentence(Shown(name_))),
                   shown_->child_count, ValuesOf(shown_->children).size());
  }
  return counted(T_("bot_sessions_title", "Sessions"), shown_->run_count, ValuesOf(shown_->runs).size());
}

void AgentScreen::OpenPart(const std::string& part) {
  if (part_ == part) return;
  part_ = part;
  if (part_.empty()) {
    CloseInner();
    return;
  }
  // tells the rows, which draw the page
  OpenInner(part_, PartTitle(part_), [this] { OpenPart(""); });
}

void AgentScreen::DrawInner() {
  if (part_.empty() || !shown_) return;
  OpenInner(part_, PartTitle(part_), [this] { OpenPart(""); });

  const auto& summaries = ValuesOf(shown_->summaries);
  summaries_.set_visible(part_ == kSummaries && !summaries.empty());
  if (part_ == kSummaries) {
    // drawn again only as they change, so what is selected in one stays so
    const std::string digest =
        nlohmann::json(summaries).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    if (digest != summariesDigest_) {
      summariesDigest_ = digest;
      summaries_.Clear();
      for (const auto& summary : summaries) AddSummary(summary);
    }
  }

  const auto& threads = ValuesOf(shown_->threads);
  const auto& children = ValuesOf(shown_->children);
  const auto& runs = ValuesOf(shown_->runs);
  std::vector<std::string> keys;
  const auto name = [&](const auto& rows) {
    for (const auto& row : rows) keys.push_back(part_ + "/" + row.key);
  };
  if (part_ == kThreads) name(threads);
  if (part_ == kChildren) name(children);
  if (part_ == kRuns) name(runs);
  list_.Show(keys, [&](Row& row, size_t index) {
    row.SetNoteLines(-1);
    if (part_ == kThreads) {
      const auto& thread = threads[index];
      const std::string names = NamesText(ValuesOf(thread.names));
      const std::string you = thread.person ? T_("bot_agents_you", "You") : "";
      row.SetTitle(you.empty() || names.empty() ? you + names : you + ", " + names);
      row.SetNote(JoinFacts({Format(TN_("bot_agent_thread_messages", "{} message", "{} messages",
                                        Many(thread.message_count)),
                                    CountText(thread.message_count)),
                             thread.closed ? T_("bot_agents_closed", "Closed") : ""}));
      row.SetGo(AgoText(thread.last_millis));
      row.OnPress(
          [this, key = thread.key] { Act([key](const Controller& c) { c.openThread(key); }); });
    } else if (part_ == kChildren) {
      const auto& child = children[index];
      row.SetTitle(Shown(child.key));
      row.SetNote(JoinFacts({Shown(child.host_name), Shown(child.task)}));
      row.SetStatus(AgentDot(child.state, child.retired),
                    AgentStateWords(child.state, child.retired, child.stopped));
      row.OnPress([this, key = child.key] { context().open(AgentRoute(key)); });
    } else {
      const auto& run = runs[index];
      row.SetTitle(AgoText(run.last_millis));
      row.SetNote(JoinFacts(
          {NameOfModel(run.model_name, run.model),
           Format(TN_("bot_agent_run_entries", "{} step", "{} steps", Many(run.entry_count)),
                  CountText(run.entry_count))}));
      if (run.open) {
        row.SetChip(T_("bot_agent_run_open", "In progress"), Tone::Info);
      } else {
        row.SetGo();
      }
      row.OnPress([this, key = run.key] { opener_.Open(key, name_); });
    }
  });
}

void AgentScreen::AddSummary(const urnet::SidecarAgentSummary& summary) {
  auto* block = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  const std::string when = AgoText(summary.at_millis);
  if (!when.empty()) block->append(*MakeWords(when, "ur-sc-detail"));
  block->append(summary.withheld ? *MakeWords(T_("bot_agent_summary_withheld", "Summary withheld"),
                                              "ur-sc-detail")
                                 : *MakeOutside(summary.text));
  summaries_.AddBlock(*block);
}

void AgentScreen::DrawThread() {
  Keep(
      threadSheet_, shown_ && !shown_->open_thread_key.empty(),
      [this] {
        return std::make_unique<ThreadSheet>(
            *this, [this] { Act([](const Controller& c) { c.retry(); }); },
            [this] { Act([](const Controller& c) { c.closeThread(); }); });
      },
      [this](ThreadSheet& sheet) {
        ReadView view = UnavailableView({});
        if (shown_->thread_read) {
          view = ReadViewOf(*shown_->thread_read,
                            ReadWords{T_("bot_agent_no_threads", "No threads yet"),
                                      T_("something_went_wrong", "Something went wrong.")});
        }
        sheet.Show(shown_->thread ? &*shown_->thread : nullptr, view);
      });
}

#ifdef UR_DEVELOPER_SHELL
void AgentScreen::ShowSample(const Snapshot& sample, const std::string& part,
                             const AgentAccess::Snapshot* access,
                             const AgentAddress::Snapshot* address) {
  ShowsWithoutSidecar();
  urnet::SidecarAgentSnapshot page = sample;
  page.open_thread_key.clear();
  Draw(&page);
  if (access) ShowAccess(access);
  if (address) ShowAddress(address);
  if (!part.empty()) OpenPart(part);
  if (sample.open_thread_key.empty()) return;
  // over a window that is there
  signal_map().connect([this, sample] {
    Glib::signal_idle().connect_once([this, sample, alive = alive()] {
      if (!alive.expired()) Draw(&sample);
    });
  });
}
#endif

}  // namespace urnw::sidecar::bot
