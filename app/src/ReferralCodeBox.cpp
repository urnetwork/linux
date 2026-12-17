// SPDX-License-Identifier: MPL-2.0
#include "ReferralCodeBox.hpp"

#include "I18n.hpp"
#include "ReferralRoyalty.hpp"
#include "Ui.hpp"

namespace urnw {

ReferralCodeBox::ReferralCodeBox(SdkHost& host)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), host_(host) {
  auto* caption = Gtk::make_managed<Gtk::Label>(
      T_("referral_code_optional", "Referral code (optional)"));
  caption->add_css_class("ur-input-label");
  caption->set_xalign(0);
  caption->set_wrap(true);
  append(*caption);

  code_ = Gtk::make_managed<Gtk::Entry>();
  code_->add_css_class("ur-input");
  code_->set_placeholder_text(T_("enter_a_bonus_referral_code", "Enter a bonus referral code"));
  code_->set_hexpand(true);
  code_->signal_changed().connect([this] { OnChanged(); });
  code_->signal_activate().connect([this] { CheckNow(); });
  append(*code_);

  supporting_ = Gtk::make_managed<Gtk::Label>();
  supporting_->add_css_class("caption");
  supporting_->set_xalign(0);
  supporting_->set_wrap(true);
  supporting_->set_visible(false);
  append(*supporting_);

  // referral accepted: the gold king-frog line (referral royalty, matching
  // the ur.io referral panel and the android/apple gold chips)
  appliedRow_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 6);
  auto* appliedLabel = Gtk::make_managed<Gtk::Label>();
  appliedLabel->set_markup("<span foreground='" + HexForMarkup(kReferralGoldLight) + "'>" +
                           Glib::Markup::escape_text(
                               T_("referral_bonus_applied_2", "Referral Bonus applied")) +
                           "</span>");
  appliedLabel->add_css_class("caption");
  appliedRow_->append(*appliedLabel);
  appliedRow_->set_visible(false);
  append(*appliedRow_);

  Reset();
}

ReferralCodeBox::~ReferralCodeBox() {
  *alive_ = false;
  CloseEntry();
}

void ReferralCodeBox::OpenEntry() {
  CloseEntry();
  try {
    urnet::ReferralCodeEntry entry = urnet::newReferralCodeEntry(host_.api());
    if (!entry) {
      g_warning("referral code: the api opened no field");
      return;
    }
    entry_.emplace(std::move(entry));
    auto alive = alive_;
    // Coalesced, on a goroutine of the entry's: marshal only. The main loop
    // reads the latest snapshot.
    entrySub_.emplace(
        entry_->addListener([this, alive](std::optional<urnet::ReferralCodeEntrySnapshot>) {
          PostToMain([this, alive] {
            if (!*alive) return;
            ApplyVerdict();
          });
        }));
  } catch (const std::exception& e) {
    g_warning("referral code: the field could not be opened: %s", e.what());
    CloseEntry();
  }
}

void ReferralCodeBox::CloseEntry() {
  entrySub_.reset();
  if (entry_) {
    try {
      entry_->close();
    } catch (const std::exception& e) {
      g_warning("referral code: the field could not be closed: %s", e.what());
    }
    entry_.reset();
  }
}

std::string ReferralCodeBox::CreateCode() const {
  // a waiting sign-up's code, byte for byte: the request must not change
  if (held_) return *held_;
  if (!entry_) return std::string();
  try {
    // the entry's own choice: any typed code its check has not refused
    if (const auto snapshot = entry_->getSnapshot()) return snapshot->create_code;
  } catch (const std::exception& e) {
    g_warning("referral code: the field could not be read: %s", e.what());
  }
  return std::string();
}

void ReferralCodeBox::Hold(const std::string& code) {
  held_ = code;
  if (code_->get_text().raw() != code) code_->set_text(code);
}

void ReferralCodeBox::Release() { held_.reset(); }

void ReferralCodeBox::Reset() {
  held_.reset();
  OpenEntry();
  code_->set_text("");  // the new entry has no code: no edit, no check
  ApplyVerdict();
}

void ReferralCodeBox::OnChanged() {
  if (on_edit) on_edit();
  if (!entry_) return;
  try {
    // every edit: the entry normalizes it and checks it once typing pauses
    entry_->setCode(code_->get_text().raw());
  } catch (const std::exception& e) {
    g_warning("referral code: the edit could not be set: %s", e.what());
  }
  ApplyVerdict();
}

void ReferralCodeBox::CheckNow() {
  if (!entry_) return;
  try {
    entry_->checkNow();
  } catch (const std::exception& e) {
    g_warning("referral code: the code could not be checked: %s", e.what());
  }
}

void ReferralCodeBox::ApplyVerdict() {
  std::string verdict;
  if (entry_) {
    try {
      if (const auto snapshot = entry_->getSnapshot()) verdict = snapshot->verdict;
    } catch (const std::exception& e) {
      g_warning("referral code: the field could not be read: %s", e.what());
    }
  }
  const bool checkFailed = verdict == urnet::ReferralCodeVerdictCheckFailed;
  const char* message = nullptr;
  if (verdict == urnet::ReferralCodeVerdictInvalid) {
    message = T_("invalid_referral_code", "This code is not valid");
  } else if (verdict == urnet::ReferralCodeVerdictCapped) {
    message = T_("referral_code_capped", "This code has been used up");
  } else if (checkFailed) {
    message = T_("referral_code_check_failed",
                 "Couldn't check this code. It will be checked when you create your network.");
  }
  if (message && !checkFailed) {
    supporting_->add_css_class("ur-error-text");
  } else {
    supporting_->remove_css_class("ur-error-text");
  }
  supporting_->set_text(message ? message : "");
  supporting_->set_visible(message != nullptr);
  appliedRow_->set_visible(verdict == urnet::ReferralCodeVerdictValid);
}

}  // namespace urnw
