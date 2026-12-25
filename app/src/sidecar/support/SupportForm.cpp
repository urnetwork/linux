// SPDX-License-Identifier: MPL-2.0
#include "sidecar/support/SupportForm.hpp"

#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/support/SupportFormRules.hpp"

namespace urnw::sidecar::support {
namespace {

std::string Words(FormSays says) {
  switch (says) {
    case FormSays::Unknown:
      return T_("feedback_send_outcome_unknown",
                "We couldn't confirm your feedback was sent. It may have arrived, so check before "
                "sending it again.");
    case FormSays::Offline:
      return T_("support_form_offline", "You’re offline. Your message stays here until you send it.");
    case FormSays::Failed:
      return T_("feedback_send_failed",
                "Your feedback wasn't sent. Check your connection and try again.");
    case FormSays::Sent:
      return T_("sent_thanks_for_your_feedback", "Sent! Thanks for your feedback.");
    case FormSays::Nothing:
      break;
  }
  return {};
}

}  // namespace

SupportForm::SupportForm() : Gtk::Box(Gtk::Orientation::VERTICAL, 8) {
  line_.set_xalign(0);
  line_.set_wrap(true);
  line_.set_visible(false);
  append(line_);
  goesTo_ = MakeNote(T_("support_form_goes_to",
                        "This goes to the URnetwork team, together with what failed on this "
                        "device. Replies don’t show up here. For an answer, email support@ur.io."));
  append(*goesTo_);
  // the very line that goes out, in no language
  attached_.add_css_class("ur-sc-code");
  attached_.set_xalign(0);
  attached_.set_wrap(true);
  attached_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  attached_.set_selectable(true);
  attached_.set_direction(Gtk::TextDirection::LTR);
  append(attached_);
  composer_.onDraft = [this](const std::string& draft) {
    if (onDraft) onDraft(draft);
  };
  composer_.onSend = [this] {
    if (onSend) onSend();
  };
  append(composer_);
}

void SupportForm::Clear() {
  draftVersion_ = 0;
  composer_.SetDraft({});
  line_.set_text({});
  line_.set_visible(false);
}

void SupportForm::Show(const urnet::SidecarSupportFormSnapshot& form) {
  const FormSays says = WhatFormSays(form.state_id, form.error_id, form.offline);
  const std::string line = Words(says);
  const bool wrong = says == FormSays::Failed || says == FormSays::Unknown;
  line_.remove_css_class(wrong ? "ur-sc-detail" : "ur-sc-error");
  line_.add_css_class(wrong ? "ur-sc-error" : "ur-sc-detail");
  if (!line.empty() && line_.get_text().raw() != line) Announce(*this, line);
  line_.set_text(line);
  line_.set_visible(!line.empty());
  attached_.set_text(form.attached);

  // sent, or taken over from the conversation
  if (form.draft_version > draftVersion_) {
    draftVersion_ = form.draft_version;
    composer_.SetDraft(form.draft);
  }
  urnet::SidecarSupportSnapshot field;
  field.composer_id = urnet::SidecarSupportComposerOpen;
  field.can_send = form.can_send;
  field.sending = form.state_id == urnet::SidecarSupportFormSending;
  composer_.Show(field);
}

}  // namespace urnw::sidecar::support
