// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/SwitchSheet.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr size_t kIdShown = 8;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

std::string SessionName(const std::string& label, const std::string& key) {
  return label.empty() ? Format(T_("bot_sessions_run_id", "Session {}"), key.substr(0, kIdShown))
                       : Shown(label);
}

std::string SessionErrorWords(const std::string& errorId, const std::string& other) {
  if (errorId == urnet::SidecarSessionErrorNoHarness) return T_("bot_sessions_no_harness",
                                                                "Sessions show here once this "
                                                                "device is ready to run agents.");
  if (errorId == urnet::SidecarSessionErrorLive) return T_("bot_sessions_switch_live",
                                                           "Its agent is still at work, so it "
                                                           "can’t be switched into until it "
                                                           "stops.");
  if (errorId == urnet::SidecarSessionErrorLiveUnknown) {
    return T_("bot_sessions_switch_live_unknown",
              "Whether its agent is still at work couldn’t be read, so it can’t be switched "
              "into now.");
  }
  if (errorId == urnet::SidecarSessionErrorNotHeld) return T_("bot_sessions_switch_not_held",
                                                              "The end of this session isn’t on "
                                                              "this device, so it can’t go on "
                                                              "here.");
  if (errorId == urnet::SidecarSessionErrorContext) return T_("bot_sessions_switch_context",
                                                              "Part of this session can’t be "
                                                              "carried over, so it can’t go on "
                                                              "here.");
  if (errorId == urnet::SidecarSessionErrorNotFound) return T_("bot_sessions_switch_not_found",
                                                               "This session isn’t on this "
                                                               "device.");
  if (errorId == urnet::SidecarSessionErrorHeld) return T_("bot_sessions_switch_held",
                                                           "Another device is using this "
                                                           "session now.");
  return other;
}

SwitchSheet::SwitchSheet(Gtk::Widget& over, const urnet::SidecarSessionSwitch& switching,
                         Actions actions, std::function<void()> left)
    : LiveSheet(over,
                Format(T_("bot_sessions_switch_title", "Switch to {}"),
                       InSentence(SessionName(switching.label, switching.key))),
                std::move(left)),
      actions_(std::move(actions)) {
  column().append(parts_);
  SetFoot({T_("bot_sessions_switch_action", "Switch this device to it"), [this] { actions_.confirm(plan_); }});
}

void SwitchSheet::Show(const urnet::SidecarSessionSwitch& switching) {
  plan_ = switching.plan;
  const bool sending = switching.state == urnet::SidecarSessionSwitchSending;
  SetButtonBusy(*primary(), sending);
  primary()->set_visible(switching.state != urnet::SidecarSessionSwitchRefused);
  primary()->set_sensitive(switching.can_switch && !sending);
  const std::string digest =
      nlohmann::json(switching).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (digest == digest_) return;
  digest_ = digest;
  Build(switching);
}

void SwitchSheet::Build(const urnet::SidecarSessionSwitch& switching) {
  while (auto* child = parts_.get_first_child()) parts_.remove(*child);
  if (switching.state == urnet::SidecarSessionSwitchFinding ||
      switching.state == urnet::SidecarSessionSwitchPlanning) {
    parts_.append(*MakeSkeletonRows(3));
    return;
  }
  if (switching.state == urnet::SidecarSessionSwitchRefused) {
    parts_.append(
        *MakeWords(SessionErrorWords(switching.error_id, T_("bot_sessions_switch_failed",
                                                            "This session can’t be switched "
                                                            "into here."))));
    return;
  }
  if (switching.state == urnet::SidecarSessionSwitchFailed) {
    parts_.append(*MakeWords(SessionErrorWords(switching.error_id, T_("bot_run_start_failed",
                                                                      "The session didn’t start")),
                             "ur-sc-error"));
  }
  const std::string here = T_("bot_run_this_device", "This device");
  const std::string from = switching.here ? here
                           : switching.device_name.empty()
                               ? std::string(T_("bot_sessions_another_device", "Another device"))
                               : Shown(switching.device_name);
  auto* group = Gtk::make_managed<Group>();
  group->AddBlock(*MakeFacts({{T_("bot_sessions_switch_from", "From"), from},
                              {T_("bot_sessions_switch_to", "To"), here}}));
  auto* model = Gtk::make_managed<Row>(T_("bot_run_models_title", "Model"));
  model->SetNoteLines(-1);
  model->SetNote(Shown(switching.model));
  model->SetGo();
  if (switching.state != urnet::SidecarSessionSwitchSending) {
    model->OnPress([this] { actions_.chooseModel(); });
  }
  group->Add(*model);
  parts_.append(*group);
  const auto note = [this](const std::string& words) { parts_.append(*MakeNote(words)); };
  note(T_("bot_sessions_switch_line",
          "This device picks it up from its last message, and its history stays as it was."));
  if (!switching.old_model_here) {
    note(Format(T_("bot_sessions_switch_model_elsewhere",
                   "It used {}, which this device can’t run. Choose a model this device may use."), InSentence(switching.old_model)));
  }
  if (switching.tainted) note(T_("bot_sessions_switch_tainted",
                                 "It read outside content, so it goes on marked tainted: what "
                                 "it sends out asks you first."));
  if (switching.private_) note(T_("bot_sessions_switch_private",
                                  "It holds private data, so it goes on marked private."));
  if (switching.limited_use) note(T_("bot_sessions_switch_limited",
                                     "It holds data under limited use, so it goes on marked "
                                     "limited use."));
  if (switching.cut) note(T_("bot_sessions_switch_cut",
                             "Part of its history isn’t held on this device, so it goes on "
                             "without that part."));
}

}  // namespace urnw::sidecar::bot
