// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/BridgeAccess.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/account/RepoAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"

namespace urnw::sidecar::account {
namespace {

using Access = urnet::SidecarBridgeAccess;

// Why a member decides, "" where the rule names them otherwise.
std::string DeciderWords(const std::string& forId) {
  if (forId == urnet::SidecarBridgeAccessForOwner)
    return T_("bridge_access_owner", "Owns the device");
  if (forId == urnet::SidecarBridgeAccessForSponsor)
    return T_("bridge_access_sponsor", "Answers for the device");
  return {};
}

// Where the request stands, "" for nothing to say.
std::string StandsWords(const Access& access) {
  const std::string& state = access.state_id;
  if (state == urnet::SidecarBridgeAccessWaiting)
    return Format(T_("bridge_access_waiting", "Asked {}. It waits for their answer."),
                  DayAndTime(access.asked_millis));
  if (state == urnet::SidecarBridgeAccessApproved)
    return T_("bridge_access_approved", "Approved. It opens in a moment.");
  if (state == urnet::SidecarBridgeAccessGranted)
    return Format(T_("bridge_access_granted", "You have access until {}."),
                  DayAndTime(access.until_millis));
  if (state == urnet::SidecarBridgeAccessRefused)
    return access.again_millis == 0
               ? std::string(T_("bridge_access_refused_plain", "Refused."))
               : Format(T_("bridge_access_refused", "Refused. You can ask again {}."),
                        DayAndTime(access.again_millis));
  if (state == urnet::SidecarBridgeAccessNoRule)
    return T_("bridge_access_no_rule",
              "Your Team’s rules let nobody ask for this port. Ask an owner or admin to change "
              "them.");
  return {};
}

// Why the last press sent nothing, "" for none.
std::string StepWords(const std::string& step) {
  if (step == urnet::SidecarBridgeAccessChanged)
    return T_("bridge_access_changed",
              "Not sent. Other people decide now. Look at the names and ask again.");
  if (step == urnet::SidecarBridgeAccessTooMany)
    return T_("bridge_access_too_many", "Not sent. Too many of your requests wait already.");
  if (step == urnet::SidecarBridgeStepFailed)
    return T_("bridge_access_failed", "Not sent. Try again.");
  return {};
}

}  // namespace

BridgeAccessPart::BridgeAccessPart(Calls calls) : calls_(std::move(calls)) {
  // it stands in the page's column, at its edges
  set_visible(false);
  AddTitle(T_("bridge_access_title", "Request access"));
  AddBlock(read_);
  read_.OnRetry(calls_.retry);
  // who decides stands before the button, always
  body_.AddTitle(T_("bridge_access_deciders", "Who decides"));
  body_.AddCard(deciders_);
  body_.AddBlock(hours_);
  reason_ = Gtk::make_managed<LineField>(
      T_("bridge_access_reason", "Why you need it (they read it)"));
  body_.AddBlock(*reason_);
  ask_ = MakeButton(ButtonKind::Secondary, {T_("bridge_access_ask", "Request access"),
                                            [this] { calls_.ask(reason_->text()); }});
  ask_->set_halign(Gtk::Align::START);
  body_.AddBlock(*ask_);
  state_ = body_.AddNote({});
  step_ = body_.AddNote({});
  step_->add_css_class("ur-sc-error");
  cancel_ = MakeButton(ButtonKind::Secondary,
                       {T_("bridge_access_cancel", "Take back"), [this] { calls_.cancel(); }});
  cancel_->set_halign(Gtk::Align::START);
  body_.AddBlock(*cancel_);
  AddBlock(body_);
}

void BridgeAccessPart::Show(const std::optional<Access>& access, const std::string& endpoint) {
  set_visible(access.has_value());
  if (endpoint != endpoint_) {
    endpoint_ = endpoint;
    reason_->Clear();
  }
  if (!access) return;
  ReadView view{ReadBody::Content, {}, false, Staleness::None, 0};
  if (access->read)
    view = ReadViewOf(*access->read,
                      ReadWords{"", T_("bridge_rule_unread",
                                       "The access rules couldn’t be "
                                       "read.")});
  read_.Show(view);
  body_.set_visible(view.body == ReadBody::Content && !access->state_id.empty());
  const bool asks = access->can_ask;
  const bool working = access->step_id == urnet::SidecarBridgeStepWorking;
  ShowDeciders(*access);
  ShowHours(*access);
  hours_.set_visible(asks);
  reason_->set_visible(asks);
  ask_->set_visible(asks);
  SetButtonBusy(*ask_, asks && working);
  const std::string stands = StandsWords(*access);
  state_->set_text(stands);
  state_->set_visible(!stands.empty());
  const std::string step = StepWords(access->step_id);
  step_->set_text(step);
  step_->set_visible(!step.empty());
  cancel_->set_visible(access->can_cancel);
  SetButtonBusy(*cancel_, access->can_cancel && working);
}

// The members by name, the roles any of whose members decide, and how many have to say yes.
void BridgeAccessPart::ShowDeciders(const Access& access) {
  std::vector<std::pair<std::string, std::string>> lines;  // a title and what stands under it
  const auto& deciders = ValuesOf(access.deciders);
  for (const auto& decider : deciders) {
    const std::string why = DeciderWords(decider.for_id);
    lines.emplace_back(PersonName(decider.name),
                       JoinFacts({decider.you ? T_("team_people_you", "You") : "", why}));
  }
  for (const std::string& role : ValuesOf(access.role_ids))
    lines.emplace_back(Format(T_("bridge_access_role", "Any {}"), InSentence(TeamRole(role))), "");
  const int64_t more = access.decider_count - static_cast<int64_t>(deciders.size());
  if (0 < more)
    lines.emplace_back(Format(T_("bridge_access_more", "{} more"), CountText(more)), "");
  if (1 < access.count)
    lines.emplace_back(Format(TN_("bridge_access_count", "{} of them has to approve",
                                  "{} of them have to approve", access.count),
                              CountText(access.count)),
                       "");
  if (access.admin_too)
    lines.emplace_back(T_("bridge_access_admin_too", "An owner or admin has to approve too"), "");
  std::vector<std::string> keys;
  for (size_t i = 0; i < lines.size(); ++i)
    keys.push_back(std::to_string(i) + " " + lines[i].first);
  deciders_.Show(keys, [&lines](Row& row, size_t i) {
    row.SetTitle(lines[i].first);
    row.ShowWhole();
    row.SetNote(lines[i].second);
  });
}

// A choice within what the rule allows, or how long it will last where there is none.
void BridgeAccessPart::ShowHours(const Access& access) {
  std::vector<Option> options;
  std::string made = std::to_string(access.for_millis);
  for (const int64_t hours : ValuesOf(access.hour_choices)) {
    options.push_back({std::to_string(hours), RepoAccessHours(hours)});
    made += " " + std::to_string(hours);
  }
  if (made != choices_) {
    choices_ = made;
    choice_ = nullptr;
    while (auto* child = hours_.get_first_child()) hours_.remove(*child);
    const Glib::ustring name = T_("bridge_access_for", "How long");
    if (options.empty()) {
      auto* length = Gtk::make_managed<Gtk::Label>(
          bot::GoAppLengthWords(access.for_millis));
      hours_.append(*MakeFact(name, *length));
    } else {
      hours_.append(*MakeSectionTitle(name));
      choice_ = Gtk::make_managed<Choice>(name, std::move(options), [this](const std::string& id) {
        calls_.setHours(std::stoll(id));
      });
      hours_.append(*choice_);
    }
  }
  if (choice_) choice_->Set(std::to_string(access.hours));
}

}  // namespace urnw::sidecar::account
