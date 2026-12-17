// The optional referral code field above Continue (support inbox 1698),
// shared by the create-network page and the instant account step: a caption,
// the entry, the error line and the gold "Referral Bonus applied" row.
//
// The field's rule is the sdk's urnet::ReferralCodeEntry (owner 2026-12-08:
// "Fix now, through the SDK"): it normalizes the code, checks it online once
// typing pauses, drops an answer for text that has changed since, and says
// which code network create carries (create_code: the typed code unless its
// check said it is invalid or capped). The box sends each edit, Enter checks
// at once, and it draws the entry's verdict.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>
#include <urnetwork_sdk.hpp>

#include "SdkHost.hpp"

namespace urnw {

class ReferralCodeBox : public Gtk::Box {
 public:
  explicit ReferralCodeBox(SdkHost& host);
  ~ReferralCodeBox() override;

  // The code the create call carries ("" for none): the entry's create_code,
  // as it is.
  std::string CreateCode() const;
  // A fresh form: empty, nothing pending.
  void Reset();
  // A sign-up waits to resume with `code` (SdkHost::PendingInstantSignUp, the
  // sdk's PendingSignUp.referral_code): the field shows it, and CreateCode
  // answers it exactly, whatever the entry's check says, until Release. A
  // changed code would be a new sign-up (owner decision 7).
  void Hold(const std::string& code);
  void Release();

  // Every edit of the code (the page clears its error line).
  std::function<void()> on_edit;

 private:
  // A new entry on the host's Api as it is now (a network server switch on
  // the sign-in screen replaces the Api), after closing the last.
  void OpenEntry();
  // Its listener first, so nothing more is posted for it.
  void CloseEntry();
  void OnChanged();
  void CheckNow();
  // Draws the entry's snapshot: the error line and the applied row.
  void ApplyVerdict();

  SdkHost& host_;
  // the code a waiting sign-up was sent with (Hold)
  std::optional<std::string> held_;
  // the form's field, on the Api with no session yet: one per fresh form
  // (Reset), closed with the box
  std::optional<urnet::ReferralCodeEntry> entry_;
  std::optional<urnet::Sub> entrySub_;
  // SDK changes arrive after the widget may be gone
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  Gtk::Entry* code_ = nullptr;
  Gtk::Label* supporting_ = nullptr;
  Gtk::Box* appliedRow_ = nullptr;
};

}  // namespace urnw
