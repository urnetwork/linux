// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunCards.hpp"

#include <algorithm>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/ApprovalParts.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/QuestionParts.hpp"
#include "sidecar/bot/VerdictView.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/ToConfirm.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// Paragraphs of a card, the empty ones left out.
std::string Paragraphs(const std::vector<std::string>& parts) {
  std::string text;
  for (const std::string& part : parts) {
    if (part.empty()) continue;
    if (!text.empty()) text += "\n\n";
    text += part;
  }
  return text;
}

template <typename Value>
std::string Digest(const Value& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

class Card : public Gtk::Box {
 public:
  explicit Card(const CardActions& actions)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 8), actions_(actions) {}

 protected:
  void Clear() {
    while (auto* child = get_first_child()) remove(*child);
  }
  const CardActions& actions_;
};

// ---- an approval --------------------------------------------------------------------

// What stands under the request: who may decide it where this device may not, or what
// came of the last decision.
std::string ApprovalLine(const urnet::SidecarAgentApproval& approval, bool decides) {
  const std::string& outcome = approval.outcome_id;
  if (outcome.empty())
    return decides ? "" : AnswerOn(ValuesOf(approval.answer_devices), approval.answer_devices_more);
  if (outcome == urnet::SidecarApprovalsOutcomeEnded) return settings::ApprovalEndedWords();
  if (outcome == "changed" || outcome == "unknown")
    return T_("settings_approvals_changed",
              "The item changed or could not be "
              "verified. Review the current "
              "list.");
  if (outcome == "presence")
    return T_("settings_approvals_presence", "This request needs a device with a presence key.");
  if (outcome == urnet::SidecarApprovalsOutcomeUnlock)
    return settings::ApprovalUnlockWords(approval.outcome_unlock_id);
  if (outcome == "not_here")
    return AnswerOn(ValuesOf(approval.answer_devices), approval.answer_devices_more);
  // outcome_text is the core's own line, for a log
  if (outcome == "refused") return T_("something_went_wrong", "Something went wrong.");
  return T_("settings_approvals_recorded", "Decision recorded");
}

// The act is shown whole, as the decision signs it, with where its content came from
// beside the decision. Neither answer is what Enter presses by itself.
class ApprovalCard : public Card {
 public:
  explicit ApprovalCard(const CardActions& actions) : Card(actions), card_(ButtonKind::Secondary, 3) {
    card_.parts().append(parts_);
    append(card_);
    line_ = MakeNote({});
    append(*line_);
  }
  void Set(const urnet::SidecarAgentApproval& approval) {
    const urnet::SidecarApprovalDetail none;
    const auto& detail = approval.detail ? *approval.detail : none;
    const bool enabled = approval.deciding_id.empty();
    std::vector<Action> acts;
    const auto decide = [this, key = approval.key, version = approval.version,
                         unlocks = detail.asks_unlock](std::string decision) {
      return [this, key, version, decision, unlocks] {
        if (decision != urnet::SidecarDecisionDeny && unlocks && !CanAskPassword()) return;
        actions_.decide(key, version, decision);
      };
    };
    if (detail.can_deny)
      acts.push_back({T_("bot_run_deny", "Deny"), decide(urnet::SidecarDecisionDeny), false, enabled});
    if (detail.can_approve && detail.mail_session) {
      acts.push_back({T_("approval_mail_send_one", "Send only this one"),
                      decide(urnet::SidecarDecisionApprove), false, enabled, {}, true});
      acts.push_back({T_("burner_send", "Send"), decide(urnet::SidecarDecisionMailSession), false,
                      enabled, {}, true});
    } else if (detail.can_approve) {
      acts.push_back({T_("bot_run_approve", "Approve"), decide(urnet::SidecarDecisionApprove),
                      false, enabled, {}, true});
    }
    const auto parts = PartsOf(detail);
    parts_.Show(parts);
    card_.Show(
        T_("bot_agents_needs_approval", "Needs your approval"),
        Paragraphs({parts ? parts->name : "",
                    approval.tainted ? T_("private_outside",
                                          "This run read outside content. Check the destination.")
                                     : "",
                    detail.retired ? settings::ApprovalRetiredWords() : std::string()}),
        // the core's own English, where the parts don't say all of it
        parts ? std::string() : detail.text, std::move(acts), true, DigestOf(parts));
    std::string line = ApprovalLine(approval, detail.can_approve || detail.can_deny);
    // the system's prompt, which follows Approve, has the same code
    if (detail.asks_unlock && (detail.can_approve || !approval.deciding_id.empty())) {
      const std::string ask = settings::ApprovalAskWords(
          detail.unlock_code,
          detail.asks_key && (approval.deciding_id == urnet::SidecarDecisionApprove ||
                              approval.deciding_id == urnet::SidecarDecisionMailSession));
      line += (line.empty() || ask.empty() ? "" : "\n") + ask;
    }
    if (line_->get_text().raw() != line && !approval.outcome_id.empty()) Announce(*this, line);
    SetWords(*line_, line);
    line_->set_visible(!line.empty());
    // what the act came back with, once for each such answer
    const bool refused = approval.outcome_unlock_id == urnet::SidecarUnlockNotInstalled;
    if (refused && !refused_) CanAskPassword();
    refused_ = refused;
  }

 private:
  bool CanAskPassword() const { return !actions_.canAskPassword || actions_.canAskPassword(); }

  AttentionCard card_;
  ApprovalPartsBox parts_;
  Gtk::Label* line_ = nullptr;
  bool refused_ = false;
};

class ElsewhereCard : public Card {
 public:
  explicit ElsewhereCard(const CardActions& actions) : Card(actions) {
    card_.parts().append(parts_);
    append(card_);
  }
  void Set(const urnet::SidecarThreadApprovalView& approval) {
    const auto parts = PartsOf(approval);
    parts_.Show(parts);
    card_.Show(
        T_("bot_run_approval_title", "Approval needed"),
        Paragraphs(
            {parts ? parts->name : "",
             approval.tainted ? T_("private_outside",
                                   "This run read outside content. Check the "
                                   "destination.")
                              : "",
             approval.parked ? T_("bot_run_carries_on", "The agent is carrying on meanwhile.") : "",
             approval.answer_unsent ? T_("bot_run_approval_unsent",
                                         "You answered, but your answer hasn’t been sent yet")
                                    : "",
             AnswerOn(ValuesOf(approval.answer_devices), approval.answer_devices_more),
             approval.shortened ? T_("bot_run_approval_cut", "This isn’t the whole request.")
                                : ""}),
        parts ? std::string() : approval.text, {}, false, DigestOf(parts));
  }

 private:
  AttentionCard card_;
  ApprovalPartsBox parts_;
};

// Of a question after a failed call: the answer was lost on the way, and nobody knows
// whether it was paid. "" where that is known.
std::string ChargeWords(bool maybeCharged) {
  if (!maybeCharged) return {};
  return T_("bot_run_maybe_charged",
            "The first try may have been charged. Trying again may cost you a second time.");
}

// What an agent on another device asks: it is answered there.
class RequestElsewhereCard : public Card {
 public:
  explicit RequestElsewhereCard(const CardActions& actions) : Card(actions) { append(card_); }
  void Set(const urnet::SidecarThreadRequestView& request) {
    card_.Show(request.title.empty() ? T_("bot_run_request_title", "The agent asks")
                                     : Glib::ustring(Shown(request.title)),
               Paragraphs({Shown(request.message), ChargeWords(request.maybe_charged),
                           T_("bot_run_request_elsewhere",
                              "This can be answered on another device")}),
               {}, {});
  }

 private:
  AttentionCard card_;
};

// ---- a delivery whose review failed ----------------------------------------------------

std::string DeliveryProblem(const std::string& problem) {
  if (problem.empty()) return {};
  if (problem == urnet::SidecarDeliveryProblemChanged)
    return T_("delivery_changed",
              "It changed before your answer "
              "reached it. Read it again.");
  if (problem == urnet::SidecarDeliveryProblemOffline)
    return T_("load_failed",
              "Couldn't load. Check your "
              "connection and try again.");
  return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
}

// What waits and why, before the buttons that decide it.
class DeliveryCard : public Card {
 public:
  explicit DeliveryCard(const CardActions& actions) : Card(actions) {
    said_.words().append(what_);
    said_.SetName(T_("delivery_review_failed", "Didn’t pass review"));
    append(said_);
    append(card_);
    append(problem_);
    said_.onWaiting = [this] { ShowCard(); };
  }
  void Set(const urnet::SidecarDelivery& delivery) {
    const std::string digest = (delivery.review ? Digest(*delivery.review) : "") + delivery.text;
    if (digest != digest_) {
      digest_ = digest;
      what_.Clear();
      if (delivery.review) {
        what_.AddBlock(*MakeVerdict(*delivery.review));
      } else {
        what_.AddBlock(*MakeExact(delivery.text));
      }
    }
    const urnet::SidecarDeliveryActionList acts =
        delivery.review ? ValuesOf(delivery.review->actions) : urnet::SidecarDeliveryActionList{};
    std::string act;
    if (!acts.empty()) act = JoinFacts({Shown(acts.front().kind), Shown(acts.front().subject)});
    const std::string until =
        delivery.expires_at_millis > 0
            ? Format(T_("delivery_dropped_at", "Dropped if you don’t answer by {}"),
                     ClockText(delivery.expires_at_millis))
            : "";
    std::vector<Action> actions = {
        {T_("delivery_review_dont_send", "Don’t send"),
         [this, key = delivery.key, revision = delivery.revision] {
           actions_.refuseDelivery(key, revision);
         },
         false, delivery.can_refuse && !delivery.acting},
        {T_("delivery_review_send_anyway", "Send anyway"),
         [this, key = delivery.key, revision = delivery.revision] {
           actions_.sendDelivery(key, revision);
         },
         false,
         delivery.can_send && !delivery.acting,
         {},
         true},
    };
    if (actions_.openRun && !delivery.run_id.empty()) {
      actions.push_back({T_("delivery_review_open", "Open run"),
                         [this, run = delivery.run_id] { actions_.openRun(run); }});
    }
    actions.push_back({T_("delivery_request", "The whole request"),
                       [this, text = delivery.text] { actions_.showDelivery(text); }});
    said_.SetRequest(digest);
    title_ = JoinFacts({act, until});
    asked_ = std::move(actions);
    ShowCard();
    problem_.Show(DeliveryProblem(delivery.problem));
  }

 private:
  // It is sent only by who saw the end of what it is.
  void ShowCard() {
    std::vector<Action> actions = WhenSeen(asked_, said_);
    for (Action& action : actions) action.approves = false;
    card_.Show(T_("delivery_review_failed", "Didn’t pass review"), title_, {}, std::move(actions));
  }

  GivingWay said_;
  Group what_;
  std::string title_;
  std::vector<Action> asked_;
  AttentionCard card_;
  FailedLine problem_;
  std::string digest_;
};

// ---- a request ----------------------------------------------------------------------

std::string LimitWords(const urnet::SidecarRunRequest& request) {
  const std::string reset =
      request.reset_millis > 0
          ? Format(T_("plan_limit_resets", "It resets at {}"), ClockText(request.reset_millis))
          : T_("plan_limit_resets_unknown", "The company didn’t say when it resets");
  const std::string again =
      request.reset_millis > 0 || request.retry_millis <= 0
          ? std::string()
          : PlanRetryWords(request.plan_company, request.retry_millis) + "\n";
  return reset + "\n" + again +
         T_("plan_limit_nothing_yet", "Nothing runs and nothing is charged until you choose.");
}

// Why the run stopped at one of the person's own provider keys.
std::string KeyStopWords(const urnet::SidecarRunRequest& request) {
  const std::string name = InSentence(Shown(request.provider_key_name));
  if (request.provider_key_stop == urnet::SidecarRunKeyStopLimit) {
    return Format(T_("provider_key_run_limit", "This month’s limit of your {} key is used up."),
                  name);
  }
  if (request.provider_key_stop == urnet::SidecarRunKeyStopProviderLimit) {
    return Format(T_("provider_key_error_limit", "This key has reached its limit at {}."), name);
  }
  return Format(T_("provider_key_refused", "{} refused this key."), name);
}

// What makes that key work again, on its page.
std::string KeyMendWords(const urnet::SidecarRunRequest& request) {
  if (request.provider_key_stop == urnet::SidecarRunKeyStopLimit)
    return T_("provider_key_raise", "Raise the limit");
  if (request.provider_key_stop == urnet::SidecarRunKeyStopProviderLimit) {
    return Format(T_("provider_key_raise_there", "Raise it at {}"),
                  InSentence(Shown(request.provider_key_name)));
  }
  return T_("provider_key_replace_it", "Replace the key");
}

// A service that the agent asks for, or more of a connection that is there.
std::string ServiceTitle(const urnet::SidecarRunRequestService& asked) {
  return asked.connection.empty()
             ? Format(T_("bot_run_connect_title", "The agent asks you to connect {}"),
                      InSentence(Shown(asked.service_name)))
             : Format(T_("bot_run_connect_more", "The agent asks for more from {}"),
                      InSentence(Shown(asked.connection)));
}

// The title of a question that a model's failure brings, or of the lists it leads to. ""
// for any other question.
std::string ModelTitle(const urnet::SidecarRunRequest& request) {
  const std::string& purpose = request.purpose;
  const std::string model = NameOfModel(request.model_name, request.model);
  if (purpose == urnet::SidecarRunPurposeModelFailure && !model.empty())
    return Format(T_("bot_run_model_stopped", "{} couldn’t answer"), InSentence(model));
  // a run on another device doesn't say which
  if (purpose == urnet::SidecarRunPurposeModelFailure)
    return T_("bot_run_model_stopped_unnamed", "The AI model couldn’t answer");
  if (purpose == urnet::SidecarRunPurposeModel)
    return T_("bot_run_another_model", "Another model");
  if (purpose == urnet::SidecarRunPurposeProvider)
    return T_("bot_run_another_provider", "Another provider");
  if (purpose == urnet::SidecarRunPurposeProviderScope && !request.provider.empty() &&
      !model.empty()) {
    return Format(T_("bot_run_provider_for", "Use {0} for {1}?"),
                  InSentence(Shown(request.provider)), InSentence(model));
  }
  if (purpose == urnet::SidecarRunPurposePaidModel)
    return T_("bot_run_choose_paid", "Choose a paid model");
  return {};
}

// Why another model is asked for: the tier of the one it had was switched off.
constexpr const char* kTierOff = "tier";

// Why the model failed, and who can add credit where the person can't.
std::string FailureWords(const urnet::SidecarRunRequest& request) {
  const std::string cause = ThreadFailedWords(request.code);
  return Paragraphs({cause.empty() ? Shown(request.message) : cause,
                     request.buyer.empty()
                         ? std::string()
                         : Format(T_("bot_run_credit_from", "{} can add credit."),
                                  InSentence(Shown(request.buyer)))});
}

// An answer the app has words for; else the program's own.
std::string ChoiceWords(const urnet::SidecarRunRequest& request,
                        const urnet::SidecarRunRequestOption& option) {
  const std::string& choice = option.choice;
  if (choice == urnet::SidecarRunChoicePaidModel && option.has_price) {
    return Format(T_("plan_limit_paid", "Carry on with {0}: {1} in, {2} out per million tokens"),
                  InSentence(NameOfModel(option.model_name, option.model)),
                  PriceText(option.input_nano_usd_per_million),
                  PriceText(option.output_nano_usd_per_million));
  }
  // the way to the list of them
  if (choice == urnet::SidecarRunChoicePaidModel)
    return T_("bot_run_choose_paid", "Choose a paid model");
  if (choice == urnet::SidecarRunChoiceLocalModel)
    return T_("bot_run_use_local", "Use a local model");
  if (choice == urnet::SidecarRunChoiceRetry)
    return request.purpose == urnet::SidecarRunPurposePlanLimit ? T_("plans_try_again", "Try again")
                                                                : T_("retry", "Retry");
  if (choice == urnet::SidecarRunChoiceAnotherModel)
    return T_("bot_run_another_model", "Another model");
  if (choice == urnet::SidecarRunChoiceAnotherProvider)
    return T_("bot_run_another_provider", "Another provider");
  if (choice == urnet::SidecarRunChoiceAddCredit) return T_("compute_add_credit", "Add credit");
  if (choice == urnet::SidecarRunChoiceRaiseBudget)
    return T_("bot_run_raise_budget", "Raise the budget");
  if (choice == urnet::SidecarRunChoiceOnce) return T_("approval_word_once", "Once");
  if (choice == urnet::SidecarRunChoiceAlways) return T_("always", "Always");
  if (choice == urnet::SidecarRunChoiceWaitForReset)
    return request.reset_millis > 0 ? T_("plan_limit_wait", "Wait until it resets")
                                    : T_("plan_limit_wait_unknown", "Wait and try again");
  if (choice == urnet::SidecarRunChoiceStop) return T_("bot_run_stop", "Stop");
  if (choice == urnet::SidecarRunChoiceConfirmSettings)
    return T_("settings_confirm_do", "Confirm");
  if (choice == urnet::SidecarRunChoiceSteer) return T_("plan_steer", "Steer");
  if (choice == urnet::SidecarRunChoiceSendAnyway)
    return T_("delivery_review_send_anyway", "Send anyway");
  return Shown(option.label);
}

// T70's order; one that this app does not know stands first, in its own words.
int ReviewPlace(const urnet::SidecarRunRequestOption& option) {
  if (option.choice == urnet::SidecarRunChoiceSendAnyway) return 1;
  if (option.choice == urnet::SidecarRunChoiceRetry) return 2;
  if (option.choice == urnet::SidecarRunChoiceStop) return 3;
  return 0;
}

// Whether an answer decides for the person, and so waits until the end of what is asked
// was on screen. What is offered at the limit of a plan or a key says
// itself what it does.
bool Decides(const urnet::SidecarRunRequest& request,
             const urnet::SidecarRunRequestOption& option) {
  if (request.purpose == urnet::SidecarRunPurposePlanLimit ||
      request.purpose == urnet::SidecarRunPurposeProviderKey) {
    return false;
  }
  // the values are kept as they were read
  if (request.purpose == urnet::SidecarRunPurposeSettings)
    return option.choice != urnet::SidecarRunChoiceStop;
  if (request.purpose != urnet::SidecarRunPurposeDeliveryReview) return true;
  return option.choice != urnet::SidecarRunChoiceRetry &&
         option.choice != urnet::SidecarRunChoiceStop;
}

// What the run waits for the person to say: a choice, a yes or no, a word, or a notice
// to read (T22). A plan's limit is T23, and a delivery its review held T70. What is
// chosen from scrolls with the words, and only Cancel stands under them.
class RequestCard : public Card {
 public:
  explicit RequestCard(const CardActions& actions) : Card(actions) {}

  void Set(const urnet::SidecarRunRequest& request) {
    // what it asks, without how far its answer is
    urnet::SidecarRunRequest asks = request;
    asks.version = 0;
    asks.text.clear();
    asks.failed_reason.clear();
    asks.sending = asks.can_answer = asks.can_cancel = false;
    asks.always_wait = asks.always_wait_failed = false;
    asks.disclosure.reset();
    asks.disclosure_read.reset();
    const std::string digest = Digest(asks);
    if (digest != digest_) {
      digest_ = digest;
      Build(request);
    }
    const bool enabled = request.can_answer && !request.sending;
    if (card_) {
      card_->Show(title_, body_, {}, CardActs(request, enabled),
                  request.kind == urnet::SidecarRunRequestConfirm,
                  request.connect ? digest : std::string());
    }
    if (said_) {
      said_->SetRequest(digest);
      enabled_ = enabled;
      ShowOptions();
      under_->set_visible(request.can_cancel);
      if (request.can_cancel) under_->Set({Cancel(request)});
    }
    if (always_) {
      always_->SetSwitch(request.always_wait, [this, plan = request.plan](bool on) {
        actions_.setAlwaysWait(plan, on);
      });
    }
    if (field_) {
      field_->Set(request.text);
      field_->set_sensitive(!request.sending);
    }
    if (send_) {
      send_->Set({{T_("send", "Send"), [this, key = request.key] { actions_.sendText(key); }, false,
                   enabled},
                  Cancel(request)});
    }
    failed_->Show(request.always_wait_failed && request.failed_reason.empty()
                      ? FailedWords("failed")
                      : FailedWords(request.failed_reason));
  }

 private:
  Action Cancel(const urnet::SidecarRunRequest& request) {
    return {T_("cancel", "Cancel"), [this, key = request.key] { actions_.cancel(key); }, false,
            request.can_cancel && !request.sending};
  }

  std::vector<Action> CardActs(const urnet::SidecarRunRequest& request, bool enabled) {
    const std::string& kind = request.kind;
    if (kind == urnet::SidecarRunRequestConfirm) {
      const auto answer = [this, key = request.key](bool yes) {
        return [this, key, yes] { actions_.confirm(key, yes); };
      };
      return {{T_("no", "No"), answer(false), false, enabled},
              {T_("yes", "Yes"), answer(true), false, enabled, {}, true}};
    }
    if (kind == urnet::SidecarRunRequestInput) return {};
    if (kind == urnet::SidecarRunRequestDisclosure) {
      Action later = Cancel(request);
      later.label = T_("bot_run_not_now", "Not now");
      return {{T_("bot_run_read_notice", "Read it"),
               [this, key = request.key] { actions_.readNotice(key); }, false, !request.sending},
              later};
    }
    if (kind == urnet::SidecarRunRequestModelTiers) {
      Action later = Cancel(request);
      later.label = T_("not_now", "Not now");
      return {{T_("model_tiers_see", "See who can read it"),
               [this, key = request.key] { actions_.seeTiers(key); }, false, !request.sending},
              later};
    }
    if (request.connect && actions_.openService) {
      Action later = Cancel(request);
      later.label = T_("bot_run_not_now", "Not now");
      return {{request.connect->connection.empty() ? T_("connect", "Connect") : T_("add", "Add"),
               [this, asked = *request.connect] { actions_.openService(asked); }, false,
               !request.sending},
              later};
    }
    return {Cancel(request)};
  }

  // What the agent wants a service for, and why, in its own words: exact, and no link.
  void AddService(const urnet::SidecarRunRequestService& asked) {
    const auto& features = ValuesOf(asked.features);
    if (!features.empty()) {
      card_->parts().append(*MakeWords(T_("connections_features", "What agents may do")));
      auto* group = Gtk::make_managed<Group>();
      for (const auto& feature : features) {
        auto* row = Gtk::make_managed<Row>(
            Shown(feature.words.empty() ? feature.id : feature.words));
        row->ShowWhole();
        group->Add(*row);
      }
      card_->parts().append(*group);
    }
    if (asked.agent_reason.empty()) return;
    card_->parts().append(*MakeWords(T_("approval_field_agent_reason", "What the agent says")));
    card_->parts().append(*MakeExact(asked.agent_reason));
  }

  void Build(const urnet::SidecarRunRequest& request) {
    Clear();
    card_ = nullptr;
    said_ = nullptr;
    under_ = nullptr;
    options_.clear();
    always_ = nullptr;
    field_ = nullptr;
    send_ = nullptr;
    const std::string& kind = request.kind;
    const bool review = request.purpose == urnet::SidecarRunPurposeDeliveryReview;
    const bool limit = request.purpose == urnet::SidecarRunPurposePlanLimit;
    const bool ofKey = request.purpose == urnet::SidecarRunPurposeProviderKey;
    const bool failed = request.purpose == urnet::SidecarRunPurposeModelFailure;
    const bool ofSettings = request.purpose == urnet::SidecarRunPurposeSettings;
    const bool tiers = kind == urnet::SidecarRunRequestModelTiers;
    const std::string ofModel = ModelTitle(request);
    title_ = review  ? T_("delivery_review_failed", "Didn’t pass review")
             : !ofModel.empty() ? ofModel
             : limit ? Format(T_("plan_limit_title", "Your {} plan reached its limit"),
                              InSentence(request.plan))
             : ofKey ? KeyStopWords(request)
             : ofSettings ? T_("settings_confirm_run_title", "Confirm your model settings")
             : request.connect ? ServiceTitle(*request.connect)
             : !request.title.empty() ? Shown(request.title)
                                      : T_("bot_run_request_title", "The agent asks");
    std::string last;
    if (kind == urnet::SidecarRunRequestDisclosure) {
      last = T_("bot_run_notice_asks", "The run needs you to read a notice before it goes on");
    } else if (tiers) {
      last = T_("model_tiers_waits", "Your agent is waiting for you to see who can read your work.");
    } else if (request.connect) {
      if (request.connect->tainted)
        last = T_("private_outside", "This run read outside content. Check the destination.");
    } else if (kind != urnet::SidecarRunRequestSelect && kind != urnet::SidecarRunRequestConfirm &&
               kind != urnet::SidecarRunRequestInput) {
      // one that can't be read, or that this build doesn't know, is answered elsewhere
      last = T_("bot_run_request_elsewhere", "This can be answered on another device");
    }
    body_ =
        review
            ? std::string(T_("delivery_review_reading", "The reviewer’s reading of the result"))
            : Paragraphs({request.untrusted ? T_("bot_run_untrusted_text", "Untrusted text") : "",
                          // of a key the title says it, in the person's language
                          ofKey || tiers ? std::string()
                          // its message is `ur`'s own, and the settings stand under it
                          : ofSettings
                              ? std::string(T_("settings_confirm_line",
                                               "A removed device may have set these. Each one "
                                               "stays at its stricter value until you confirm "
                                               "it."))
                          : request.reason == kTierOff
                              ? std::string(T_("model_tiers_run_stopped",
                                               "This model’s privacy tier is off. Pick another "
                                               "model."))
                          // its parts say it, in the person's language
                          : request.connect ? std::string()
                          : failed ? FailureWords(request)
                                   : Shown(request.message),
                          limit ? LimitWords(request) : "",
                          ofKey && !request.provider_text.empty()
                              ? Format(T_("provider_key_said", "{} said"),
                                       InSentence(Shown(request.provider_key_name))) +
                                    "\n" + Shown(request.provider_text)
                              : std::string(),
                          ChargeWords(request.maybe_charged), last});
    if (kind == urnet::SidecarRunRequestSelect || review) {
      AddChoice(request, review);
    } else {
      append(*(card_ = Gtk::make_managed<AttentionCard>()));
    }
    if (request.connect && card_) AddService(*request.connect);
    if (kind == urnet::SidecarRunRequestInput) {
      field_ = Gtk::make_managed<AnswerField>(
          request.placeholder.empty() ? T_("bot_thr_reply", "Reply") : Shown(request.placeholder),
          [this, key = request.key](const std::string& text) { actions_.setText(key, text); });
      field_->GiveWay();
      append(*field_);
      append(*(send_ = Gtk::make_managed<ActionLine>()));
    }
    append(*(failed_ = Gtk::make_managed<FailedLine>()));
  }

  void AddChoice(const urnet::SidecarRunRequest& request, bool review) {
    append(*(said_ = Gtk::make_managed<GivingWay>()));
    append(*(under_ = Gtk::make_managed<ActionLine>()));
    said_->SetName(title_);
    said_->onWaiting = [this] { ShowOptions(); };
    Gtk::Widget* asked = MakeAttention({title_, body_, {}, {}});
    said_->words().append(*asked);
    if (review) {
      auto* what = Gtk::make_managed<Group>();
      if (request.review) {
        what->AddBlock(*MakeVerdict(*request.review));
      } else {
        what->AddBlock(*MakeExact(request.message));
      }
      said_->words().append(*what);
      asked = what;
    }
    if (request.purpose == urnet::SidecarRunPurposeSettings) {
      auto* what = Gtk::make_managed<Group>();
      for (const auto& setting : ValuesOf(request.settings)) {
        auto* row = Gtk::make_managed<Row>(settings::ToConfirmLabel(setting.key));
        row->ShowWhole();
        row->SetNoteLines(-1);
        row->SetNote(settings::ToConfirmLines(setting));
        what->Add(*row);
      }
      said_->words().append(*what);
      asked = what;
    }
    said_->SetEnd(asked);
    auto options = ValuesOf(request.options);
    if (review) {
      std::stable_sort(options.begin(), options.end(), [](const auto& one, const auto& other) {
        return ReviewPlace(one) < ReviewPlace(other);
      });
    }
    auto* group = Gtk::make_managed<Group>();
    if (request.purpose == urnet::SidecarRunPurposeProviderKey && !request.provider_key.empty() &&
        actions_.openKey) {
      // the key is mended on its own page and answers nothing: Retry goes on with it
      auto* row = Gtk::make_managed<Row>(KeyMendWords(request));
      row->ShowWhole();
      row->SetGo();
      row->OnPress([this, key = request.provider_key] { actions_.openKey(key); });
      group->Add(*row);
    }
    for (const auto& option : options) {
      auto* row = Gtk::make_managed<Row>(ChoiceWords(request, option));
      // an answer is chosen by its words, a paid model by its price, and any by who reads it
      row->ShowWhole();
      SetTier(*row, option.tier_id);
      row->SetGo();
      const bool waits = Decides(request, option);
      const bool adds = option.choice == urnet::SidecarRunChoiceAddCredit && actions_.addCredit;
      row->OnPress([this, waits, adds, key = request.key, answer = option.option] {
        // the press asks again: a request that has just changed wasn't laid out yet
        if (waits && !said_->seen().isSeen()) return;
        if (adds) {
          actions_.addCredit();
        } else {
          actions_.choose(key, answer);
        }
      });
      group->Add(*row);
      options_.push_back({row, waits});
    }
    if (request.purpose == urnet::SidecarRunPurposeSettings && actions_.openToConfirm) {
      // for another value than those
      auto* row =
          Gtk::make_managed<Row>(T_("settings_confirm_title", "Settings to confirm"));
      row->ShowWhole();
      row->SetGo();
      row->OnPress([this] { actions_.openToConfirm(); });
      group->Add(*row);
    }
    if (!request.usage_url.empty()) {
      auto* row = Gtk::make_managed<Row>(T_("plans_manage_usage", "Manage usage"));
      row->ShowWhole();
      row->SetGo();
      row->OnPress([url = request.usage_url] { ext_launch::OpenUri(url); });
      group->Add(*row);
    }
    if (request.can_always_wait) {
      always_ = Gtk::make_managed<Row>(T_("plan_limit_always_wait", "Always wait"));
      group->Add(*always_);
    }
    said_->words().append(*group);
  }

  void ShowOptions() {
    for (const Option& option : options_) {
      option.row->set_sensitive(enabled_ && !(option.waits && said_->seen().isWaiting()));
    }
  }

  struct Option {
    Row* row;
    bool waits;
  };

  std::string digest_;
  std::string title_;
  std::string body_;
  AttentionCard* card_ = nullptr;
  GivingWay* said_ = nullptr;  // in place of the card, where there is something to choose
  ActionLine* under_ = nullptr;
  std::vector<Option> options_;
  bool enabled_ = false;
  Row* always_ = nullptr;
  AnswerField* field_ = nullptr;
  ActionLine* send_ = nullptr;
  FailedLine* failed_ = nullptr;
};

// ---- a question -----------------------------------------------------------------------

// All that a question says, without what is chosen in it.
std::string SaidIn(const urnet::SidecarRunQuestion& question) {
  std::string all = question.tainted ? "tainted" : "";
  for (const auto& part : ValuesOf(question.parts)) {
    all += "\n" + part.header + "\n" + part.question;
    for (const auto& option : ValuesOf(part.options)) {
      all += "\n" + option.label + "\n" + option.description + "\n" + option.preview;
      if (option.recommended) all += "\nrecommended";
    }
  }
  return all;
}

// One question of the run (T32) with its suggested answers, and under them the
// person's own words. What is chosen is the controller's.
class QuestionCard : public Card {
 public:
  explicit QuestionCard(const CardActions& actions)
      : Card(actions),
        parts_({[this](int64_t part, int64_t option, bool chosen) {
                  actions_.choosePart(key_, part, option, chosen);
                },
                [this](int64_t part, bool chosen, const std::string& text) {
                  actions_.setOther(key_, part, chosen, text);
                }}) {
    untrusted_ = MakeWords(T_("bot_run_untrusted_text", "Untrusted text"), "ur-sc-warned");
    said_.words().append(*untrusted_);
    said_.words().append(parts_);
    said_.words().append(*(note_ = MakeNote({})));
    said_.SetName(T_("bot_run_request_title", "The agent asks"));
    said_.onWaiting = [this] { acts_.Set(WhenSeen(asked_, said_)); };
    append(said_);
    append(failed_);
    append(acts_);
  }

  void Set(const urnet::SidecarRunQuestion& question) {
    key_ = question.key;
    said_.SetRequest(SaidIn(question));
    untrusted_->set_visible(question.tainted);
    const bool enabled = question.state != urnet::SidecarRunQuestionSending;
    parts_.Set(question, enabled);
    const std::string note =
        JoinFacts({question.working
                       ? T_("plan_work_continues", "Still working on what this answer won’t change")
                       : "",
                   question.deadline_millis > 0
                       ? Format(T_("bot_question_answer_by", "Answer by {}"),
                                ClockText(question.deadline_millis))
                       : ""});
    SetWords(*note_, note);
    note_->set_visible(!note.empty());
    failed_.Show(FailedWords(question.failed_reason));
    std::vector<Action> acts;
    if (!question.one_tap || question.can_send) {
      acts.push_back({T_("send", "Send"), [this] { actions_.sendAnswer(key_); }, false,
                      question.can_send && enabled});
    }
    if (question.can_send_recommended) {
      acts.push_back({T_("plan_use_recommendation", "Use the recommended answer"),
                      [this] { actions_.sendRecommended(key_); },
                      false,
                      enabled,
                      {},
                      true});
    }
    asked_ = std::move(acts);
    // other answers may follow the one that is recommended
    said_.SetEnd(question.can_send_recommended ? parts_.recommended() : nullptr);
    acts_.Set(WhenSeen(asked_, said_));
  }

 private:
  std::string key_;
  GivingWay said_;
  Gtk::Label* untrusted_ = nullptr;
  QuestionParts parts_;
  Gtk::Label* note_ = nullptr;
  FailedLine failed_;
  std::vector<Action> asked_;
  ActionLine acts_;
};

}  // namespace

RunCards::RunCards(CardActions actions) : actions_(std::move(actions)) {}

template <typename Made, typename Value>
void RunCards::Place(const std::string& key, const Value& value) {
  const auto held = std::find_if(cards_.begin(), cards_.end(),
                                 [&key](const auto& card) { return card.first == key; });
  Made* card = held == cards_.end() ? nullptr : dynamic_cast<Made*>(held->second);
  if (!card) {
    card = Gtk::make_managed<Made>(actions_);
    came_ = true;
  } else {
    cards_.erase(held);
  }
  card->Set(value);
  Put(*card, kept_.empty() ? nullptr : kept_.back().second);
  kept_.emplace_back(key, card);
}

void RunCards::Begin() {
  kept_.clear();
  came_ = false;
}

void RunCards::Show(const urnet::SidecarAgentApproval& approval) {
  Place<ApprovalCard>("approval:" + approval.key, approval);
}
void RunCards::Show(const urnet::SidecarDelivery& delivery) {
  Place<DeliveryCard>("delivery:" + delivery.key, delivery);
}
void RunCards::Show(const urnet::SidecarThreadApprovalView& elsewhere) {
  Place<ElsewhereCard>("elsewhere:" + elsewhere.approval_id, elsewhere);
}
void RunCards::Show(const urnet::SidecarThreadRequestView& elsewhere) {
  Place<RequestElsewhereCard>("elsewhere:" + elsewhere.request_id, elsewhere);
}
void RunCards::Show(const urnet::SidecarRunRequest& request) {
  Place<RequestCard>("request:" + request.key, request);
}
void RunCards::Show(const urnet::SidecarRunQuestion& question) {
  Place<QuestionCard>("question:" + question.key, question);
}

bool RunCards::End() {
  for (const auto& [key, card] : cards_) card->unparent();
  cards_ = std::move(kept_);
  kept_.clear();
  return came_;
}

StopAskingRow::StopAskingRow(std::function<void()> stop)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 4) {
  append(failed_);
  stop_ = MakeButton(
      ButtonKind::Text,
      {T_("bot_run_stop_asking_away", "Stop asking in this session"), std::move(stop)});
  WrapButton(*stop_);
  stop_->set_halign(Gtk::Align::START);
  append(*stop_);
  set_visible(false);
}
void StopAskingRow::Show(const std::string& stopAskingId) {
  failed_.Show(stopAskingId == urnet::SidecarThreadStopAskingFailed
                   ? T_("something_went_wrong", "Something went wrong.")
                   : "");
  SetButtonBusy(*stop_, stopAskingId == urnet::SidecarThreadStopAskingAsking);
  set_visible(!stopAskingId.empty() && stopAskingId != urnet::SidecarThreadStopAskingStopped);
}

}  // namespace urnw::sidecar::bot
