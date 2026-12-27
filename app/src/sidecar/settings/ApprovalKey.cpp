// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/ApprovalKey.hpp"

#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/settings/ApprovalWords.hpp"

namespace urnw::sidecar::settings {
namespace {

std::string Until(int64_t millis) {
  if (!millis) return {};
  return Format(T_("approval_key_until", "Works until {}."), LocalDateTime(millis / 1000));
}

std::string OutcomeOf(const ApprovalKeyPart::Snapshot& now) {
  if (now.outcome_id == urnet::SidecarPresenceKeyOutcomeNotConfirmed) {
    return ApprovalKeyWords(now.outcome_presence_id.empty() ? urnet::SidecarPresenceKeyRefused
                                                    : now.outcome_presence_id);
  }
  if (now.outcome_id == urnet::SidecarPresenceKeyOutcomeRefused)
    return T_("approval_outcome_refused", "The network didn’t record the decision.");
  return {};  // the card says the rest
}

}  // namespace

bool ApprovalKeyPart::CanBeHere() {
  return !g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS);
}

ApprovalKeyPart::ApprovalKeyPart(std::function<void()> makeCode)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), makeCode_(std::move(makeCode)) {
  column_.AddTitle(T_("approval_key_title", "Approval key"));
  column_.AddCard(outcome_);
  column_.AddCard(message_);
  codeFirst_.append(*MakeParagraph(
      T_("approval_key_code_first",
         "Make a recovery code first. This is your only device, and if you lose its key, only "
         "the code lets you back in.")));
  auto* const make = MakeButton(ButtonKind::Primary, {T_("approval_key_make_code",
                                                         "Make a recovery code"),
                                                      [this] { makeCode_(); }});
  make->set_halign(Gtk::Align::START);
  codeFirst_.append(*make);
  withoutCode_ = MakeButton(ButtonKind::Text, {T_("approval_key_without_code",
                                                  "Add the key without a code"),
                                               [this] { AskToAdd(true); }});
  withoutCode_->set_halign(Gtk::Align::START);
  codeFirst_.append(*withoutCode_);
  codeFirst_.set_visible(false);
  column_.AddBlock(codeFirst_);
  column_.AddCard(own_);
  note_ = column_.AddNote({});
  othersTitle_ = column_.AddTitle(T_("other_device_title", "Other devices"));
  column_.AddCard(others_);
  column_.SetUnder(0);
  append(column_);
  set_visible(false);
  // back from the page where the code is made
  signal_map().connect([this] {
    if (codeFirst_.get_visible()) Act([](const ApprovalKeyController& c) { c.refresh(); });
  });
}

void ApprovalKeyPart::ShowCodeFirst(bool shows, bool busy) {
  codeFirst_.set_visible(shows);
  withoutCode_->set_sensitive(!busy);
}

void ApprovalKeyPart::Act(std::function<void(const ApprovalKeyController&)> act) {
  if (holder_) holder_->Act(std::move(act));
}

void ApprovalKeyPart::Show(const Snapshot* snapshot) {
  // until the first reading the page says nothing of it, as of any part it has no answer for
  const bool isRead = snapshot && (!snapshot->read || snapshot->read->state ==
                                                          urnet::SidecarReadContent);
  set_visible(CanBeHere() && isRead);
  if (!isRead) return;
  outcome_.Show(OutcomeOf(*snapshot));
  ShowOwn(*snapshot);
  ShowOthers(*snapshot);
}

void ApprovalKeyPart::ShowOwn(const Snapshot& now) {
  const std::string& state = now.state_id;
  const bool isChanging = !now.changing_id.empty();
  const bool isOwn = isChanging && now.changing_key.empty();
  const bool holds = state == urnet::SidecarPresenceKeyOk;
  const bool canAdd = state == urnet::SidecarPresenceKeyNone;
  // "" while the reading after a change is on its way
  std::string message;
  if (state == urnet::SidecarPresenceKeyAdding) {
    message =
        T_("approval_key_adding", "Added here. It works once your network has recorded it.");
  } else if (state == urnet::SidecarPresenceKeyRemoving) {
    message =
        T_("approval_key_removing", "Removed here. It ends once your network has recorded that.");
  } else if (!state.empty() && !holds && !canAdd) {
    message = ApprovalKeyWords(state);
  }
  const bool helps = !message.empty() && state != urnet::SidecarPresenceKeyLost &&
                     state != urnet::SidecarPresenceKeyAdding &&
                     state != urnet::SidecarPresenceKeyRemoving;
  message_.Show(message, helps ? std::optional<Action>(Action{
                                     T_("retry", "Retry"),
                                     [this] {
                                       Act([](const ApprovalKeyController& c) { c.refresh(); });
                                     }})
                               : std::nullopt);
  ShowCodeFirst(now.asks_recovery_code, isChanging);
  own_.Show(holds || (canAdd && !now.asks_recovery_code) ? std::vector<std::string>{"own"} : std::vector<std::string>{},
            [&](Row& row, size_t) {
              if (holds) {
                row.SetTitle(T_("other_device_live", "Active"));
                row.SetNote(Until(now.expires_at_millis));
                row.SetAction({T_("approval_event_remove", "Remove"),
                               [this] { AskToRemove({}, {}); }, true, now.can_remove});
              } else {
                row.SetTitle(T_("private_add_key", "Add an approval key"));
                row.SetNote({});
                row.SetAction({T_("add", "Add"), [this] { AskToAdd(false); }, false, now.can_add});
              }
              row.SetBusy(isOwn);
            });
  // the key itself blinks, and no window of the system says what it waits for
  const std::string note =
      isChanging
          ? std::string(T_("approval_key_touch", "Put your finger on the security key when it "
                                                 "blinks."))
      : canAdd ? std::string(T_("approval_key_none_security",
                                "With a security key that has a fingerprint reader, this computer "
                                "can approve changes itself. Plug it in, then add it."))
               : std::string();
  if (isChanging && note_->get_text().raw() != note) Announce(*this, note);
  note_->set_text(note);
  note_->set_visible(!note.empty());
}

void ApprovalKeyPart::ShowOthers(const Snapshot& now) {
  const auto& others = ValuesOf(now.others);
  std::vector<std::string> keys;
  for (const auto& other : others) keys.push_back(other.key);
  othersTitle_->set_visible(!keys.empty());
  others_.Show(keys, [&](Row& row, size_t index) {
    const auto& other = others[index];
    const std::string device = SanitizeExternalDisplayText(other.device_name);
    row.SetTitle(device.empty() ? std::string(T_("approval_key_title", "Approval key")) : device);
    row.SetNote(Until(other.expires_at_millis));
    // it takes a key here to remove one there
    if (now.can_remove || now.changing_key == other.key) {
      row.SetAction({T_("approval_event_remove", "Remove"),
                     [this, key = other.key, device] { AskToRemove(key, device); }, true,
                     now.can_remove});
    }
    row.SetBusy(!now.changing_id.empty() && now.changing_key == other.key);
  });
}

void ApprovalKeyPart::AskToAdd(bool withoutCode) {
  // The network counts on a lost key until another device removes it or its year is over. An
  // agent's single request still takes the computer's password then, so not everything ends.
  const std::string lost =
      T_("approval_key_security_lost",
         "If you lose this security key, only another device can replace it. If this is your "
         "only device, it then can’t let in another one for up to a year.");
  Confirm(*this,
          {T_("private_add_key", "Add an approval key"),
           std::string(T_("approval_key_none_security",
                          "With a security key that has a fingerprint reader, this computer can "
                          "approve changes itself. Plug it in, then add it.")) +
               "\n" + lost,
           T_("add", "Add"), false},
          [this, withoutCode] {
            Act([withoutCode](const ApprovalKeyController& c) {
              withoutCode ? c.addWithoutRecoveryCode() : c.add();
            });
          });
}

void ApprovalKeyPart::AskToRemove(const std::string& key, const std::string& device) {
  const std::string effect =
      T_("approval_key_remove_body",
         "That device can no longer approve with it. You can add a new one later.");
  Confirm(*this,
          {T_("approval_key_remove", "Remove the approval key"),
           device.empty() ? effect : device + "\n" + effect,
           T_("approval_event_remove", "Remove"), true},
          [this, key] { Act([key](const ApprovalKeyController& c) { c.remove(key); }); });
}

}  // namespace urnw::sidecar::settings
