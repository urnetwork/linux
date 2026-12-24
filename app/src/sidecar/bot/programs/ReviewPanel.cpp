// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ReviewPanel.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string AskWords(const std::string& kind) {
  if (kind == urnet::SidecarReviewAskReviewer)
    return T_("delivery_review_title", "Independent review before delivery");
  if (kind == urnet::SidecarReviewAskDrafts) return T_("templates_drafts", "Drafts");
  if (kind == urnet::SidecarReviewAskEditor) return T_("programs_propose", "Propose changes");
  if (kind == urnet::SidecarReviewAskFinish)
    return T_("programs_allow_finish", "Allow this program to finish only the branches listed here");
  if (kind == urnet::SidecarReviewAskMentor) return T_("amp_mentor", "Mentor");
  return T_("bot_run_models_title", "Model");
}

bool Is(const urnet::SidecarReview* review, const char* stage) {
  return review && review->stage == stage;
}

// The core refuses it on every device for now. The sdk's constant for it comes with a
// later library than this app is built with.
constexpr const char* kNotYet = "not_yet";

}  // namespace

std::string ReviewProblemWords(const std::string& problem, const std::string& device) {
  if (problem.empty()) return {};
  if (const std::string storage = StorageLine(problem, device); !storage.empty()) return storage;
  if (problem == urnet::SidecarReviewProblemRefused)
    return T_("review_refused", "This can’t be done as it is. Check what you entered.");
  if (problem == urnet::SidecarReviewProblemExpired)
    return T_("review_expired", "This review is too old to act on. Review it again.");
  if (problem == urnet::SidecarReviewProblemOffline)
    return T_("load_failed", "Couldn't load. Check your connection and try again.");
  if (problem == urnet::SidecarReviewProblemUnavailable)
    return T_("sidecar_state_unavailable", "Not available right now");
  if (problem == urnet::SidecarReviewProblemNotAllowed)
    return T_("models_not_allowed", "Not allowed");
  if (problem == kNotYet) return T_("not_available_yet", "This isn’t available yet.");
  return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
}

bool ReviewsForm(const urnet::SidecarReview* review) {
  return !Is(review, urnet::SidecarReviewStageReview) &&
         !Is(review, urnet::SidecarReviewStagePending) &&
         !Is(review, urnet::SidecarReviewStageDone);
}

ReviewAsks::ReviewAsks(Acts acts)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 16), acts_(std::move(acts)) {
  // it waits for an approval that another device can give
  pending_.append(*MakeAttention(
      {T_("bot_run_approval_title", "Approval needed"),
       T_("bot_run_approval_elsewhere",
          "Decide on another of your devices, with a presence key, or with ur approve. The run "
          "waits until then."),
       {},
       {}}));
  append(pending_);
  append(cards_);
  append(unread_);
  Show(nullptr);
}

void ReviewAsks::Show(const urnet::SidecarReview* review) {
  static const urnet::SidecarReview kNone;
  const auto& asks = ValuesOf((review ? *review : kNone).asks);
  version_ = review ? review->version : 0;
  // the texts are made once: what is selected in one, and the scroll, stay
  std::string digest;
  for (const auto& ask : asks) {
    auto shown = ask;
    shown.accepted = false;
    digest += nlohmann::json(shown).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  }
  if (digest != digest_) {
    digest_ = digest;
    switches_.clear();
    while (auto* child = cards_.get_first_child()) cards_.remove(*child);
    for (const auto& ask : asks) cards_.append(*MakeAsk(ask));
  }
  for (auto& [key, row] : switches_) {
    for (const auto& ask : asks) {
      if (ask.key != key) continue;
      row->SetSwitch(ask.accepted, [this, key = key](bool on) { acts_.accept(version_, key, on); });
      row->set_sensitive(!review->acting);
    }
  }
  cards_.set_visible(!asks.empty());
  const bool unread = review && review->texts_unread;
  unread_.Show(unread ? T_("review_text_unread",
                           "Couldn’t load this text. It can’t be accepted before you’ve read it.")
                      : "",
               unread ? std::optional<Action>(Action{T_("retry", "Retry"), acts_.retry})
                      : std::nullopt);
  const bool pending = Is(review, urnet::SidecarReviewStagePending);
  pending_.set_visible(pending);
  set_visible(!asks.empty() || unread || pending);
}

Gtk::Widget* ReviewAsks::MakeAsk(const urnet::SidecarReviewAsk& ask) {
  auto* whole = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  whole->append(*MakeSectionTitle(JoinFacts({AskWords(ask.kind), NamesText(ValuesOf(ask.agents))})));
  if (ask.disclosure) {
    auto* text = Gtk::make_managed<DisclosureView>();
    text->SetUnder(0);
    text->Show(*ask.disclosure);
    whole->append(*text);
  }
  if (ask.unread) return whole;
  auto* card = Gtk::make_managed<Group>();
  auto* accept = Gtk::make_managed<Row>(T_("programs_accept", "Accept"));
  card->Add(*accept);
  whole->append(*card);
  switches_.emplace_back(ask.key, accept);
  return whole;
}

ReviewFoot::ReviewFoot(Acts acts, const SeenToEnd* read)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), acts_(std::move(acts)), read_(read) {
  append(problem_);
  append(foot_);
}

bool ReviewFoot::Show(const urnet::SidecarReview* review, const Glib::ustring& act, bool danger) {
  version_ = review ? review->version : 0;
  problem_.Show(review ? ReviewProblemWords(review->problem, review->problem_device_name)
                       : std::string());
  const bool over = Is(review, urnet::SidecarReviewStagePending) ||
                    Is(review, urnet::SidecarReviewStageDone);
  if (!review || over) {
    foot_.Show({});
    foot_.set_visible(false);
    return review && !review->problem.empty();
  }
  const bool reviewed = Is(review, urnet::SidecarReviewStageReview);
  FootButton button;
  button.kind = ButtonKind::Primary;
  button.busy = review->reviewing || review->acting;
  if (reviewed) {
    // the version that is on the screen as it is pressed, and no later one
    const auto press = [this] {
      if (!read_ || read_->isSeen()) acts_.act(version_);
    };
    button.action = {act, press, danger, review->can_act && !(read_ && read_->isWaiting())};
  } else {
    button.action = {T_("bot_thr_review", "Review"), acts_.review, false, review->can_review};
  }
  foot_.Show({button});
  foot_.set_visible(true);
  return true;
}

void ReviewFoot::HoldIn(Sheet& sheet, const urnet::SidecarReview* review,
                        const std::string& said) {
  auto* button = primary();
  if (!button || !review) return;
  const bool reviewed = Is(review, urnet::SidecarReviewStageReview);
  sheet.SetAccept(*button, reviewed ? said : std::string(),
                  !review->reviewing && !review->acting &&
                      (reviewed ? review->can_act : review->can_review));
}

}  // namespace urnw::sidecar::bot
