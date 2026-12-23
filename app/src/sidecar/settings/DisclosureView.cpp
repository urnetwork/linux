// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/DisclosureView.hpp"

#include <tuple>

#include "I18n.hpp"

namespace urnw::sidecar {

DisclosureView::DisclosureView() { set_margin(0); }

bool DisclosureView::Parts::operator==(const Parts& other) const {
  const auto all = [](const Parts& parts) {
    return std::tie(parts.version, parts.id, parts.textVersion, parts.textRevision, parts.locale,
                    parts.summary, parts.label, parts.asks, parts.exposed, parts.kept);
  };
  return all(*this) == all(other);
}

void DisclosureView::Set(Parts parts) {
  if (parts == shown_) return;
  shown_ = std::move(parts);
  Clear();
  const auto lines = [this](const std::vector<std::string>& texts) {
    Group* group = AddGroup();
    for (const std::string& text : texts) {
      if (!text.empty()) group->AddBlock(*MakeParagraph(text));
    }
  };
  lines({shown_.summary, shown_.label, shown_.asks});
  if (!shown_.exposed.empty()) {
    AddTitle(T_("bot_run_exposed", "Could be exposed"));
    lines(shown_.exposed);
  }
  if (!shown_.kept.empty()) {
    AddTitle(T_("bot_run_private", "Private"));
    lines(shown_.kept);
  }
  AddNote(JoinFacts({Format(T_("support_notice_version", "{0}, version {1}"), InSentence(shown_.id),
                            std::to_string(shown_.textVersion)),
                     Format(T_("settings_auto_approval_revision", "{0}, revision {1}"),
                            InSentence(shown_.locale), std::to_string(shown_.textRevision))}));
}

}  // namespace urnw::sidecar
