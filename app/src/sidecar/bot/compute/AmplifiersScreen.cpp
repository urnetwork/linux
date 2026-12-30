// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/AmplifiersScreen.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarMentorViewController;

void ShowAll(Row& row) {
  row.ShowWhole();
  row.SetNoteLines(-1);
}

// All that the terms say, without what the person accepted of them.
std::string SaidIn(const urnet::SidecarMentorTerms& terms, const urnet::SidecarReview& review) {
  urnet::SidecarReviewAskList asks = ValuesOf(review.asks);
  for (auto& ask : asks) ask.accepted = false;
  const auto text = [](const auto& value) {
    return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  };
  return text(terms) + text(asks);
}

}  // namespace

AmplifiersScreen::AmplifiersScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("amp_title", "Amplifiers: get more from your AI"), std::move(link)) {
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);
  column().AddCard(mentor_);
  column().AddCard(mentorProblem_);

  auto* memory = column().AddGroup();
  remembers_ = Gtk::make_managed<Row>(T_("amp_memory", "Memory"));
  remembers_->SetNote(T_("amp_memory_line",
                         "Remembers what worked in your checked runs, so the next one starts "
                         "ahead."));
  remembers_->SetNoteLines(-1);
  memory->Add(*remembers_);
  auto* what = Gtk::make_managed<Row>(T_("amp_what_it_remembers", "What it remembers"));
  what->SetGo();
  what->OnPress([this] { this->context().open(MemoryRoute()); });
  memory->Add(*what);
  column().AddCard(memoryProblem_);

  column().AddTitle(T_("amp_always", "Always on"));
  auto* always = column().AddGroup();
  for (const char* line :
       {T_("amp_goal",
           "Says what it understood before it starts, asks only when a choice is yours, and "
           "checks the result against your goal."),
        T_("amp_checks",
           "Results are checked before they count: tests run, writes read back, files parsed."),
        T_("amp_retries",
           "When a check fails, the agent tries again with what went wrong, up to 3 times."),
        T_("amp_guardrails", "Catches wrong tool calls and loops before they cost you."),
        T_("amp_tuned", "URnetwork tuned the instructions for this model in its tests.")}) {
    auto* row = Gtk::make_managed<Row>(line);
    row->ShowWhole();
    always->Add(*row);
  }

  held_ = &Hold<urnet::SidecarMemoryViewController, urnet::SidecarMemorySnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openMemoryViewController(api);
      },
      [this](const urnet::SidecarMemorySnapshot* snapshot) { DrawMemory(snapshot); });
  Open([agent = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return agent.empty() ? sidecar.openMentorViewController(api)
                         : sidecar.openAgentMentorViewController(api, agent);
  });
}

void AmplifiersScreen::Draw(const urnet::SidecarMentorSnapshot* snapshot) {
  const std::string failed =
      T_("load_failed", "Couldn't load. Check your connection and try again.");
  const ReadView view = ReadViewFor(snapshot, ReadWords{failed, failed});
  read_.Show(view);
  const bool read = view.body == ReadBody::Content;
  mentor_.set_visible(read);
  if (read) DrawMentor(*snapshot);
  // a choice that has nothing to accept is made at once
  const urnet::SidecarReview* review = snapshot && snapshot->review ? &*snapshot->review : nullptr;
  const bool asks = read && snapshot->terms && review &&
                    (review->texts_unread || !ValuesOf(review->asks).empty());
  mentorProblem_.Show(read && review && !asks
                          ? ReviewProblemWords(review->problem, review->problem_device_name)
                          : "");
  if (asks) {
    DrawTerms(*snapshot);
  } else {
    terms_.reset();
  }
}

void AmplifiersScreen::Choose(const std::string& model) {
  Act([revision = revision_, model](const Controller& c) { c.choose(revision, model); });
}

// The picker takes this page's place, and hands the model over.
void AmplifiersScreen::PickMentor() {
  link_->takesModel = [this, alive = alive()](const std::string& model) {
    if (!alive.expired()) Choose(model);
  };
  context().open(ModelChoiceRoute());
}

// The mentor in force, the one that is suggested, and none.
void AmplifiersScreen::DrawMentor(const urnet::SidecarMentorSnapshot& snapshot) {
  revision_ = snapshot.revision;
  const bool follows = snapshot.mentor.empty();
  const std::string& mentor = follows ? snapshot.default_ : snapshot.mentor;
  const bool none = mentor.empty() || mentor == urnet::SidecarMentorNone;
  const bool acting = snapshot.review && (snapshot.review->acting || snapshot.review->reviewing);
  std::vector<std::string> keys = {"mentor"};
  if (snapshot.suggestion) keys.push_back("suggestion");
  if (!none) keys.push_back("none");
  mentor_.Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    row.set_sensitive(!acting);
    if (keys[index] == "mentor") {
      row.SetTitle(T_("amp_mentor", "Mentor"));
      row.SetNote(JoinLines(
          {T_("amp_mentor_line",
              "Pair a more powerful model with this one. It steps in when the agent gets stuck "
              "and checks the work before it’s delivered: a great way to get more from a "
              "smaller model at a small cost."),
           follows ? T_("programs_follows_default", "Follows your default") : "",
           // what no check shows of that model's machines, whole, in the sdk's words
           Shown(snapshot.mentor_note)}));
      row.SetGo(none ? std::string(T_("none", "None")) : Shown(mentor));
      row.SetBusy(acting);
      row.OnPress([this] { PickMentor(); });
    } else if (keys[index] == "suggestion") {
      const auto& suggestion = *snapshot.suggestion;
      // a figure that nobody measured says so
      const std::string tag =
          suggestion.projected && !suggestion.tag.empty()
              ? Format(T_("amp_projected", "{}, projected"), InSentence(Shown(suggestion.tag)))
              : Shown(suggestion.tag);
      row.SetTitle(Shown(suggestion.model));
      SetTier(row, suggestion.tier_id);
      row.SetNote(JoinFacts(
          {tag, Shown(suggestion.reason), Shown(suggestion.tests), Shown(suggestion.price)}));
      row.SetAction(
          {T_("amp_add", "Add a mentor"), [this, model = suggestion.model] { Choose(model); }});
    } else {
      row.SetTitle(T_("amp_no_mentor", "No mentor"));
      row.OnPress([this] { Choose(urnet::SidecarMentorNone); });
    }
  });
}

// Another provider sees the work: its price and its disclosure whole, before it is added.
void AmplifiersScreen::DrawTerms(const urnet::SidecarMentorSnapshot& snapshot) {
  const urnet::SidecarMentorTerms& terms = *snapshot.terms;
  const urnet::SidecarReview& review = *snapshot.review;
  const bool opens = !terms_;
  asked_ = terms.model;
  if (opens) {
    terms_ = std::make_unique<LiveSheet>(*this, T_("amp_add", "Add a mentor"),
                                         [this] { Act([](const Controller& c) { c.back(); }); });
    termRows_ = Gtk::make_managed<KeyedGroup>();
    terms_->column().append(*termRows_);
    asks_ = Gtk::make_managed<ReviewAsks>(
        ReviewAsks::Acts{[this](int64_t version, const std::string& key, bool accepted) {
                           Act([=](const Controller& c) { c.accept(version, key, accepted); });
                         },
                         [this] { Act([](const Controller& c) { c.refresh(); }); }});
    terms_->column().append(*asks_);
    foot_ = Gtk::make_managed<ReviewFoot>(
        ReviewFoot::Acts{[this] { Choose(asked_); },
                         [this](int64_t version) {
                           if (!terms_->isRead()) return;
                           Act([version](const Controller& c) { c.save(version); });
                         }});
    terms_->SetFoot(*foot_);
  }
  std::vector<std::string> keys = {"mentor"};
  if (!terms.worker_label.empty()) keys.push_back("worker");
  termRows_->Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    row.SetTitle(Shown(index == 0 ? terms.model : snapshot.worker));
    SetTier(row, index == 0 ? terms.tier_id : terms.worker_tier_id);
    row.SetNote(index == 0 ? JoinFacts({WithoutTier(terms.tier_id, Shown(terms.label)),
                                        Shown(terms.price)})
                           : WithoutTier(terms.worker_tier_id, Shown(terms.worker_label)));
  });
  asks_->Show(&review);
  foot_->Show(&review, T_("amp_add", "Add a mentor"));
  // it is added only by who saw the end of what that means
  foot_->HoldIn(*terms_, &review, SaidIn(terms, review));
  if (opens) terms_->present();
}

// The switch is there once it is known how it stands.
void AmplifiersScreen::DrawMemory(const urnet::SidecarMemorySnapshot* snapshot) {
  const bool read = snapshot && snapshot->read && WasRead(*snapshot->read);
  if (read) {
    remembers_->SetSwitch(snapshot->enabled, [this](bool on) {
      held_->Act([on](const urnet::SidecarMemoryViewController& c) { c.setEnabled(on); });
    });
  } else {
    remembers_->SetValue({});
  }
  const bool saving = read && snapshot->act == urnet::SidecarMemoryActSetEnabled;
  remembers_->set_sensitive(!read || snapshot->can_act || saving);
  remembers_->SetSaving(saving);
  memoryProblem_.Show(read && snapshot->failed_act == urnet::SidecarMemoryActSetEnabled
                          ? settings::MemoryProblemWords(snapshot->failed_reason)
                          : "");
}

}  // namespace urnw::sidecar::bot
