// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/ApprovalKey.hpp"

#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"

namespace urnw::sidecar::settings {
namespace {

std::string Until(int64_t millis) {
  if (!millis) return {};
  return Format(T_("approval_key_until", "Works until {}."), LocalDateTime(millis / 1000));
}

// Why the key signs nothing now, a SidecarPresenceKey* value.
std::string KeyWords(const std::string& state) {
  if (state == urnet::SidecarPresenceKeyUnsupported)
    return T_("approval_key_no_security",
              "No security key with a fingerprint reader answered. Plug one in, then try again.");
  if (state == urnet::SidecarPresenceKeyLost)
    return T_("approval_key_lost",
              "The approval key is gone from this device, so it can’t approve. Remove it on "
              "another device of yours that has an approval key, then add a new one here.");
  if (state == urnet::SidecarPresenceKeyRefused)
    return T_("approval_key_refused", "Not confirmed. Nothing changed. You can try again.");
  return T_("approval_key_failed",
            "The approval key can’t be used right now. Nothing changed. Try again.");
}

std::string OutcomeOf(const ApprovalKeyPart::Snapshot& now) {
  if (now.outcome_id == urnet::SidecarPresenceKeyOutcomeNotConfirmed) {
    return KeyWords(now.outcome_presence_id.empty() ? urnet::SidecarPresenceKeyRefused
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

ApprovalKeyPart::ApprovalKeyPart() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  column_.AddTitle(T_("approval_key_title", "Approval key"));
  column_.AddCard(outcome_);
  column_.AddCard(message_);
  column_.AddCard(own_);
  note_ = column_.AddNote({});
  othersTitle_ = column_.AddTitle(T_("other_device_title", "Other devices"));
  column_.AddCard(others_);
  column_.SetUnder(0);
  append(column_);
  set_visible(false);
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
    message = KeyWords(state);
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
  own_.Show(holds || canAdd ? std::vector<std::string>{"own"} : std::vector<std::string>{},
            [&](Row& row, size_t) {
              if (holds) {
                row.SetTitle(T_("other_device_live", "Active"));
                row.SetNote(Until(now.expires_at_millis));
                row.SetAction({T_("approval_event_remove", "Remove"),
                               [this] { AskToRemove({}, {}); }, true, now.can_remove});
              } else {
                row.SetTitle(T_("private_add_key", "Add an approval key"));
                row.SetNote({});
                row.SetAction({T_("add", "Add"), [this] { AskToAdd(); }, false, now.can_add});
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

void ApprovalKeyPart::AskToAdd() {
  Confirm(*this,
          {T_("private_add_key", "Add an approval key"),
           T_("approval_key_none_security",
              "With a security key that has a fingerprint reader, this computer can approve "
              "changes itself. Plug it in, then add it."),
           T_("add", "Add"), false},
          [this] { Act([](const ApprovalKeyController& c) { c.add(); }); });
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
