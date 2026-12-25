// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ReviewerScreen.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarReviewerViewController;
using Snapshot = urnet::SidecarReviewerSnapshot;

constexpr const char* kTemplate = "template/";
constexpr const char* kAgent = "agent/";
// the most that a run holds back for its reviews
constexpr int64_t kChecksHeld = 2;

Controller OpenReviewer(const urnet::Sidecar& sidecar, const urnet::Api& api,
                        const std::string& target) {
  if (const auto model = After(target, kTemplate))
    return sidecar.openTemplateReviewerViewController(api, *model);
  if (const auto agent = After(target, kAgent)) {
    // with no name, for every unattended run whose agent has none of its own
    return agent->empty() ? sidecar.openReviewerViewController(api)
                          : sidecar.openAgentReviewerViewController(api, *agent);
  }
  return sidecar.openProgramReviewerViewController(api, target);
}

std::string ChoiceWords(const urnet::SidecarReviewerChoice& choice) {
  if (!choice.on) return T_("off", "Off");
  return choice.model == urnet::SidecarReviewerAuto
             ? std::string(T_("dev_ip_family_auto", "Automatic"))
             : Shown(choice.model);
}

std::string ScopeWords() {
  return T_("delivery_review_scope",
            "The reviewer sees only the task, the result and the evidence. It never sees the "
            "conversation. While this is on, the mentor skips delivery review.");
}

}  // namespace

ReviewerScreen::ReviewerScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("programs_reviewer", "Reviewer"), std::move(link)),
      asks_({[this](int64_t version, const std::string& key, bool on) {
               Act([version, key, on](const Controller& c) { c.accept(version, key, on); });
             },
             [this] { Act([](const Controller& c) { c.refresh(); }); }}),
      foot_({[this] {
               if (shown_ && shown_->terms && shown_->terms->choice) {
                 const auto& choice = *shown_->terms->choice;
                 Choose(choice.on ? choice.model : std::string(urnet::SidecarReviewerNone));
               }
             },
             [this](int64_t version) {
               Act([version](const Controller& c) { c.save(version); });
             }}) {
  for (Column* part : {&content_, &terms_}) {
    part->set_margin(0);
    part->SetUnder(0);
  }
  content_.AddCard(choice_);
  content_.AddCard(problem_);
  content_.AddNote(ScopeWords());
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);
  inner().AddBlock(terms_);
  inner().AddBlock(asks_);
  SetFoot(&foot_);
  foot_.set_visible(false);

  Open([target = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return OpenReviewer(sidecar, api, target);
  });
  back_ = signal_map().connect([this] {
    if (!picked_.empty()) Choose(std::exchange(picked_, {}));
  });
}

void ReviewerScreen::Choose(const std::string& model) {
  Act([model](const Controller& c) { c.choose(model); });
}

void ReviewerScreen::PickModel() {
  link_->takesModel = [this, alive = alive()](const std::string& model) {
    if (!alive.expired()) picked_ = model;
  };
  context().open(ModelChoiceRoute());
}

void ReviewerScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const std::string failed =
      T_("load_failed", "Couldn't load. Check your connection and try again.");
  read_.Show(ReadViewFor(snapshot, ReadWords{failed, failed}));
  DrawChoice();

  const auto* terms = snapshot && snapshot->terms ? &*snapshot->terms : nullptr;
  if (terms) {
    DrawTerms(*terms);
    asks_.Show(snapshot->review ? &*snapshot->review : nullptr);
    OpenInner("terms", T_("programs_reviewer", "Reviewer"),
              [this] { Act([](const Controller& c) { c.back(); }); });
  } else {
    termsShown_.clear();
    asks_.Show(nullptr);
    CloseInner();
  }
  foot_.set_visible(
      foot_.Show(terms && snapshot->review ? &*snapshot->review : nullptr, T_("save", "Save")));

  // the last thing done: the page that takes it stands under this one
  if (!snapshot || snapshot->accepted_model.empty() || std::exchange(handedOver_, true)) return;
  if (const auto take = std::exchange(link_->takesReviewer, nullptr))
    take(snapshot->accepted_model, snapshot->accepted_quote);
  if (const auto back = context().back) back();
}

void ReviewerScreen::DrawChoice() {
  static const urnet::SidecarReview kNone;
  const auto& review = shown_ && shown_->review ? *shown_->review : kNone;
  const bool busy = review.reviewing || review.acting;
  const auto* choice = shown_ && shown_->choice ? &*shown_->choice : nullptr;
  const bool on = choice && choice->on;
  std::vector<std::string> keys;
  if (shown_) keys.push_back("on");
  if (on) keys.push_back("model");
  choice_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (keys[index] == "on") {
      row.SetTitle(T_("delivery_review_title", "Independent review before delivery"));
      // a template has none before one is chosen, and no default of the person's stands for it
      row.SetNote(choice || After(route().argument, kTemplate)
                      ? ""
                      : T_("programs_follows_default", "Follows your default"));
      row.SetSwitch(on, [this](bool turned) {
        DrawChoice();  // it turns once what that means was read and saved
        Choose(turned ? urnet::SidecarReviewerAuto : urnet::SidecarReviewerNone);
      });
    } else {
      row.SetTitle(T_("programs_reviewer", "Reviewer"));
      row.SetGo(ChoiceWords(*choice));
      SetTier(row, choice->tier_id);
      row.OnPress([this] { PickModel(); });
    }
    row.SetBusy(busy);
  });
  const bool open = shown_ && shown_->terms;
  problem_.Show(open ? std::string()
                     : ReviewProblemWords(review.problem, review.problem_device_name));
}

void ReviewerScreen::DrawTerms(const urnet::SidecarReviewerTerms& terms) {
  const std::string digest =
      nlohmann::json(terms).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (std::exchange(termsShown_, digest) == digest) return;
  terms_.Clear();
  auto* card = terms_.AddGroup();
  auto* what = AddRow(*card, T_("delivery_review_title", "Independent review before delivery"),
                      terms.label.empty()
                          ? std::string()
                          : WithoutTier(terms.tier_id, EvidenceWords(terms.label)),
                      terms.choice ? ChoiceWords(*terms.choice) : std::string());
  SetTier(*what, terms.tier_id);
  if (terms.check_nano_usd != 0) {
    AddRow(*card, T_("delivery_review_check", "Reviewer · 1 check"),
           Format(T_("programs_review_hold", "Two checks reserve {}"),
                  MoneyText(terms.check_nano_usd * kChecksHeld, Money::Exact)),
           MoneyText(terms.check_nano_usd, Money::Exact));
  }
  // the core's own words of what the choice does
  if (!terms.summary.empty()) card->AddBlock(*MakeParagraph(Shown(terms.summary)));
  terms_.AddNote(ScopeWords());
}

}  // namespace urnw::sidecar::bot
