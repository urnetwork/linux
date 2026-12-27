// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/NameWords.hpp"

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

std::string Said(const std::string& name) { return InSentence(Outside(name)); }

}  // namespace

std::string NameErrorText(const std::string& id, int64_t retryAtMillis) {
  if (id.empty()) return {};
  const std::string day = InSentence(DayText(retryAtMillis));
  if (id == urnet::SidecarNameErrorChanged)
    return T_("name_error_changed", "Something changed meanwhile. Look at it again.");
  // the refusal of a claim has the reason's id
  if (id == urnet::SidecarNameReasonClaimOpen)
    return T_("name_error_claim_open",
              "Your claim on this name is still open. Add to it in its case.");
  if (id == urnet::SidecarNameErrorEmail)
    return T_("name_error_email", "That isn’t an email address.");
  if (id == urnet::SidecarNameErrorExpired)
    return T_("name_error_expired", "That took too long. Start again.");
  if (id == urnet::SidecarNameErrorLimit)
    return Format(T_("name_error_limit", "Too many tries. Try again after {}."), day);
  if (id == urnet::SidecarNameErrorLink)
    return T_("name_error_link", "Use full web addresses, one per line, at most 10.");
  if (id == urnet::SidecarNameErrorLong)
    return T_("name_error_long", "That’s too long.");
  if (id == urnet::SidecarNameErrorMissing)
    return T_("name_error_missing", "Fill this in.");
  if (id == urnet::SidecarNameErrorNameInvalid)
    return T_("name_error_name_invalid",
              "Use 5 to 50 letters, digits and hyphens, with no hyphen at the start or end.");
  if (id == urnet::SidecarNameErrorNameSame)
    return T_("name_error_name_same", "That’s the name you’re letting go.");
  if (id == urnet::SidecarNameErrorNameTaken)
    return T_("name_error_name_taken", "This name isn’t available.");
  if (id == urnet::SidecarNameErrorNoCase)
    return T_("name_error_no_case", "This case isn’t there, or isn’t yours.");
  if (id == urnet::SidecarNameErrorNotAllowed)
    return T_("name_error_not_allowed", "Only an Owner or Admin can do this.");
  if (id == urnet::SidecarNameErrorNotStartedHere)
    return T_("name_error_not_started_here",
              "That sign-in at X wasn’t started here, so nothing changed. If someone sent you "
              "a link to it, ignore the link.");
  if (id == urnet::SidecarNameErrorOffline)
    return T_("name_error_offline", "You’re offline. Nothing was sent.");
  if (id == urnet::SidecarNameErrorSettled)
    return T_("name_error_settled", "This is settled already.");
  if (id == urnet::SidecarNameErrorTooSoon)
    return T_("name_error_too_soon", "That isn’t possible at this point.");
  if (id == urnet::SidecarNameErrorUnavailable)
    return T_("name_error_unavailable", "Names can’t be claimed on this server.");
  if (id == urnet::SidecarNameErrorUnknown)
    return T_("name_error_unknown", "We didn’t get an answer. The page shows how it stands now.");
  if (id == urnet::SidecarNameErrorXCancelled)
    return T_("name_error_x_cancelled", "You went back at X. Nothing changed.");
  if (id == urnet::SidecarNameErrorXFailed)
    return T_("name_error_x_failed", "X didn’t confirm your account. Try again.");
  if (id == urnet::SidecarNameErrorXOff)
    return T_("name_error_x_off", "Claiming with X doesn’t work right now.");
  return T_("name_error_failed", "That didn’t work. Nothing changed.");
}

std::string NameReasonText(const std::string& id, int64_t retryAtMillis) {
  if (id.empty()) return {};
  const std::string day = InSentence(DayText(retryAtMillis));
  if (id == urnet::SidecarNameReasonBrand)
    return T_("name_reason_brand", "It is the name of a known brand.");
  if (id == urnet::SidecarNameReasonClaimOpen)
    return T_("name_reason_claim_open", "You have a claim open already.");
  if (id == urnet::SidecarNameReasonDecided)
    return T_("name_reason_decided", "A person decided about this name before.");
  if (id == urnet::SidecarNameReasonHandedOver)
    return T_("name_reason_handed_over", "The network that had it picked a new name.");
  if (id == urnet::SidecarNameReasonLimit)
    return Format(T_("name_reason_limit",
                     "A name that someone has can be claimed once in 30 days. You can claim "
                     "again from {}."), day);
  if (id == urnet::SidecarNameReasonObjected)
    return T_("name_reason_objected", "The network that has the name objected.");
  if (id == urnet::SidecarNameReasonOpenCase)
    return T_("name_reason_open_case", "There is an open case about this name.");
  if (id == urnet::SidecarNameReasonOtherClaim)
    return T_("name_reason_other_claim", "Someone else’s claim on it is open.");
  if (id == urnet::SidecarNameReasonOtherX)
    return T_("name_reason_other_x", "The name was claimed with another X account before.");
  if (id == urnet::SidecarNameReasonPaused)
    return T_("name_reason_paused", "A person is looking at this claim.");
  if (id == urnet::SidecarNameReasonRefused)
    return T_("name_reason_refused", "A person decided that the name stays where it is.");
  if (id == urnet::SidecarNameReasonReleased)
    return Format(T_("name_reason_released",
                     "A network gave it up lately. You can claim it from {}."), day);
  if (id == urnet::SidecarNameReasonReserved)
    return T_("name_reason_reserved", "Nobody can have this name.");
  if (id == urnet::SidecarNameReasonSameX)
    return T_("name_reason_same_x",
              "Another network has the name with this X account. It moves at once if that "
              "network agrees.");
  if (id == urnet::SidecarNameReasonShape)
    return T_("name_reason_shape",
              "A network name can’t start or end with a hyphen, or have two in its third and "
              "fourth place.");
  if (id == urnet::SidecarNameReasonShort)
    return T_("name_reason_short", "A network name has at least 5 characters.");
  if (id == urnet::SidecarNameReasonStanding)
    return T_("name_reason_standing", "Your network is restricted, so it can’t claim a name.");
  if (id == urnet::SidecarNameReasonTime)
    return T_("name_reason_time", "Nobody objected in 7 days.");
  if (id == urnet::SidecarNameReasonXGone)
    return T_("name_reason_x_gone", "X doesn’t show your account any more.");
  if (id == urnet::SidecarNameReasonXNew)
    return T_("name_reason_x_new", "Your X account is less than 90 days old.");
  if (id == urnet::SidecarNameReasonXParody)
    return T_("name_reason_x_parody", "X marks your account as parody.");
  if (id == urnet::SidecarNameReasonXRenamed)
    return T_("name_reason_x_renamed", "Your X account has another handle now.");
  if (id == urnet::SidecarNameReasonXUnread)
    return T_("name_reason_x_unread", "X didn’t answer for 3 days, so nothing moved.");
  return T_("name_reason_other", "Open the case for the reason.");
}

std::string NameClaimText(const urnet::SidecarNameClaim& claim) {
  const std::string name = Said(claim.name);
  const std::string day = InSentence(DayText(claim.move_at_millis));
  if (claim.state_id == urnet::SidecarNameClaimCancelled)
    return Format(T_("name_claim_cancelled", "You took back your claim on {}."), name);
  if (claim.state_id == urnet::SidecarNameClaimLapsed)
    return Format(T_("name_claim_lapsed", "Your claim on {} ended."), name);
  if (claim.state_id == urnet::SidecarNameClaimMoved)
    return Format(T_("name_claim_moved", "{} is your network’s name."), name);
  if (claim.state_id == urnet::SidecarNameClaimPerson)
    return Format(T_("name_claim_person",
                     "A person decides about {}. Nothing moves until then."), name);
  if (claim.state_id == urnet::SidecarNameClaimRefused)
    return Format(T_("name_claim_refused", "{} stays where it is."), name);
  if (claim.state_id == urnet::SidecarNameClaimWaiting)
    return Format(T_("name_claim_waiting",
                     "{0} is yours on {1} unless its holder objects."), name, day);
  return {};
}

std::string NameOfferText(const urnet::SidecarNameOffer& offer) {
  const std::string name = Said(offer.name);
  const std::string day = InSentence(DayText(offer.move_at_millis));
  if (offer.outcome_id == urnet::SidecarNameOfferNo && offer.name.empty())
    return Format(T_("name_offer_no_name", "{} can’t be a network name."), Said(offer.handle));
  if (offer.outcome_id == urnet::SidecarNameOfferFree)
    return Format(T_("name_offer_free",
                     "{} is free. Claim it and it’s your network’s name at once."), name);
  if (offer.outcome_id == urnet::SidecarNameOfferHeld)
    return Format(T_("name_offer_held",
                     "Another network has {0}. We tell it today. The name is yours on {1} "
                     "unless it objects."), name, day);
  if (offer.outcome_id == urnet::SidecarNameOfferMine)
    return Format(T_("name_offer_mine",
                     "{} is your network’s name already. Claiming it ties it to your X account."),
                  name);
  if (offer.outcome_id == urnet::SidecarNameOfferNo)
    return Format(T_("name_offer_no", "You can’t claim {} with X."), name);
  if (offer.outcome_id == urnet::SidecarNameOfferPerson)
    return Format(T_("name_offer_person", "A person decides about {}."), name);
  return {};
}

std::string NameAddressText(const urnet::SidecarNameAddress& address) {
  const std::string day = InSentence(DayText(address.until_millis));
  if (address.state_id == urnet::SidecarNameAddressNever)
    return T_("name_address_never", "This name can’t have a public address.");
  if (address.state_id == urnet::SidecarNameAddressOff)
    return T_("name_address_off", "Off");
  if (address.state_id == urnet::SidecarNameAddressOn)
    return T_("name_address_on", "On");
  if (address.state_id == urnet::SidecarNameAddressOpening)
    return T_("name_address_opening", "Getting its certificate");
  if (address.state_id == urnet::SidecarNameAddressRetiring)
    return Format(T_("name_address_retiring", "Works until {}"), day);
  if (address.state_id == urnet::SidecarNameAddressWaiting)
    return Format(T_("name_address_waiting", "Free on {}"), day);
  return {};
}

std::string NameNoticeText(const urnet::SidecarNameNotice& notice) {
  if (notice.state_id == urnet::SidecarNameClaimPerson)
    return notice.objected ? T_("name_notice_objected",
                                "You objected. A person decides, and your name stays until "
                                "then.")
                           : T_("name_notice_person",
                                "A person decides. Your name stays until then.");
  if (notice.state_id != urnet::SidecarNameClaimWaiting) return {};
  const std::string day = InSentence(DayText(notice.move_at_millis));
  std::string text = Format(T_("name_notice_waiting",
                               "Your network’s name changes on {} unless you object."), day);
  if (notice.days_left == 1) {
    text += "\n" + std::string(T_("name_notice_day", "1 day left"));
  } else if (1 < notice.days_left) {
    text += "\n" + Format(T_("name_notice_days", "{} days left"), CountText(notice.days_left));
  }
  return text;
}

std::string NameNoticeStays(const urnet::SidecarNameNotice& notice) {
  if (notice.label_host.empty())
    return T_("name_notice_stays_no_host", "Your network, devices, files and plan.");
  const std::string host = Said(notice.label_host);
  return Format(T_("name_notice_stays",
                   "Your network, devices, files and plan, and every address at {}."), host);
}

std::string NameCaseKind(const std::string& kindId) {
  if (kindId == urnet::SidecarNameCaseReport)
    return T_("name_case_kind_report", "Reported");
  if (kindId == urnet::SidecarNameCaseRights)
    return T_("name_case_kind_rights", "Claimed by right");
  if (kindId == urnet::SidecarNameCaseX)
    return T_("name_case_kind_x_claim", "Claimed with X");
  return {};
}

std::string NameCaseStateText(const std::string& stateId, const std::string& roleId,
                              int64_t byMillis) {
  const std::string day = InSentence(DayText(byMillis));
  if (stateId == urnet::SidecarNameCaseChecking)
    return T_("name_case_state_checking", "We’re checking the claim. Its holder isn’t told yet.");
  if (stateId == urnet::SidecarNameCaseIncomplete)
    return Format(T_("name_case_state_incomplete", "We need something more by {}."), day);
  if (stateId == urnet::SidecarNameCaseAnswering)
    return roleId == urnet::SidecarNameCaseRoleHolder
               ? Format(T_("name_case_state_answering_you", "You can answer until {}."), day)
               : Format(T_("name_case_state_answering", "The holder can answer until {}."), day);
  if (stateId == urnet::SidecarNameCaseDeciding)
    return Format(T_("name_case_state_deciding", "A person decides by {}."), day);
  if (stateId == urnet::SidecarNameCaseDecided)
    return T_("name_case_state_decided", "Decided");
  if (stateId == urnet::SidecarNameCaseAppealed)
    return T_("name_case_state_appealed", "Another person is reading the appeal.");
  if (stateId == urnet::SidecarNameCaseClosed)
    return T_("name_case_state_closed", "Closed");
  return {};
}

std::string NameCaseGround(const urnet::SidecarNameCaseSnapshot& snapshot) {
  if (snapshot.ground_id == urnet::SidecarNameGroundRegistered)
    return Format(T_("name_case_ground_registered",
                     "Registered mark: {0}, {1} {2}"), Said(snapshot.mark),
                  Said(snapshot.mark_office), Said(snapshot.mark_number));
  if (snapshot.ground_id == urnet::SidecarNameGroundUnregistered)
    return Format(T_("name_case_ground_unregistered", "A mark in use: {}"), Said(snapshot.mark));
  if (snapshot.ground_id == urnet::SidecarNameGroundLikeness)
    return T_("name_case_ground_likeness", "The claimant’s own name");
  return {};
}

std::string NameCaseBy(const std::string& byId) {
  if (byId == urnet::SidecarNameCaseByTeam)
    return T_("name_case_by_team", "Names team");
  if (byId == urnet::SidecarNameCaseByYou)
    return T_("name_case_by_you", "You");
  return T_("name_case_by_other_side", "The other side");
}

std::string NameCaseStage(const std::string& stageId) {
  if (stageId == urnet::SidecarNameStageAnswer)
    return T_("name_case_stage_answer", "The answer");
  if (stageId == urnet::SidecarNameStageAppeal)
    return T_("name_case_stage_appeal", "The appeal");
  if (stageId == urnet::SidecarNameStageClaim)
    return T_("name_case_stage_claim", "The claim");
  if (stageId == urnet::SidecarNameStageDecision)
    return T_("name_case_stage_decision", "The decision");
  return {};
}

std::string NameCaseEntryText(const std::string& kindId) {
  if (kindId == urnet::SidecarNameCaseEntryAnswer)
    return T_("name_case_entry_answer", "Answer");
  if (kindId == urnet::SidecarNameCaseEntryAsk)
    return T_("name_case_entry_ask", "We need something more");
  if (kindId == urnet::SidecarNameCaseEntryExtended)
    return T_("name_case_entry_extended", "7 more days to answer");
  if (kindId == urnet::SidecarNameCaseEntryFrozen)
    return T_("name_case_entry_frozen", "The name can’t be claimed while the case is open");
  if (kindId == urnet::SidecarNameCaseEntryHidden)
    return T_("name_case_entry_hidden",
              "The name is hidden from public lists while a person reviews it");
  if (kindId == urnet::SidecarNameCaseEntryMoved)
    return T_("name_case_entry_moved", "The name moved");
  if (kindId == urnet::SidecarNameCaseEntryNotice)
    return T_("name_case_entry_notice", "The holder was told");
  if (kindId == urnet::SidecarNameCaseEntryObjection)
    return T_("name_case_entry_objection", "Objection");
  if (kindId == urnet::SidecarNameCaseEntryOpened)
    return T_("name_case_entry_opened", "Case opened");
  if (kindId == urnet::SidecarNameCaseEntryShown)
    return T_("name_case_entry_shown", "The name is shown again");
  if (kindId == urnet::SidecarNameCaseEntryWithdrawn)
    return T_("name_case_entry_withdrawn", "The claim was taken back");
  return {};
}

std::string NameDecisionText(const urnet::SidecarNameDecision& decision) {
  if (decision.outcome_id == urnet::SidecarNameDecisionDismissed)
    return T_("name_case_decision_dismissed", "Nothing changes.");
  if (decision.outcome_id == urnet::SidecarNameDecisionRefused)
    return T_("name_case_decision_refused", "The name stays where it is.");
  if (decision.outcome_id == urnet::SidecarNameDecisionRename)
    return T_("name_case_decision_rename", "The network needs another name.");
  if (decision.outcome_id == urnet::SidecarNameDecisionReversed)
    return T_("name_case_decision_reversed",
              "The first decision was wrong, and the name goes back.");
  if (decision.outcome_id == urnet::SidecarNameDecisionUpheld)
    return T_("name_case_decision_upheld", "The name goes to the claimant.");
  return {};
}

std::string NameReportWords(const std::string& categoryId) {
  if (categoryId == urnet::SidecarNameReportHate)
    return T_("name_report_hate", "Hate or threats");
  if (categoryId == urnet::SidecarNameReportImpersonation)
    return T_("name_report_impersonation", "It pretends to be someone else");
  if (categoryId == urnet::SidecarNameReportOther)
    return T_("name_report_other", "Something else");
  if (categoryId == urnet::SidecarNameReportPhishing)
    return T_("name_report_phishing", "Phishing or a scam");
  return {};
}

std::string NameChangedHands(int64_t changedMillis) {
  if (changedMillis <= 0) return {};
  return Format(T_("name_changed_hands",
                   "This name changed hands on {}."), InSentence(DayText(changedMillis)));
}

}  // namespace urnw::sidecar::account
