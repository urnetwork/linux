// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/DisclosureView.hpp"

#include <tuple>

#include "I18n.hpp"

namespace urnw::sidecar {

std::string DisclosureSubject(const std::string& id) {
  const std::string family = id.substr(0, id.find(':'));
  if (family == "search") return T_("compute_service_web_search", "Web search");
  if (family == "inference") return T_("compute_service_inference", "Inference");
  if (family == "enclave" || family == "import") return T_("compute_service_enclaves", "Enclaves");
  if (family == "connect") return T_("settings_connected_services", "Connected services");
  if (family == "listeners") return T_("bridge_live_updates", "Live updates");
  if (family == "approvals") return T_("settings_auto_approval_title", "Automatic approvals");
  if (family == "support") return T_("support_urnetwork", "URnetwork support");
  if (family == "harness") return T_("attached_title", "Connected harnesses");
  if (family == "plan") return T_("account_plans", "Plans");
  return "";
}

std::string DisclosureTitle(const std::string& id, const std::string& label,
                            const std::string& sentence) {
  const std::string subject = DisclosureSubject(id);
  for (const std::string& title : {subject, label, sentence}) {
    if (!title.empty()) return title;
  }
  return T_("disclosures_title", "Disclosures");
}

DisclosureView::DisclosureView() { set_margin(0); }

bool DisclosureView::Parts::operator==(const Parts& other) const {
  const auto all = [](const Parts& parts) {
    return std::tie(parts.version, parts.id, parts.textVersion, parts.textRevision, parts.locale,
                    parts.summary, parts.label, parts.asks, parts.exposed, parts.kept,
                    parts.titled);
  };
  return all(*this) == all(other);
}

std::string DisclosureView::Words() const {
  std::string words = shown_.id + "/" + std::to_string(shown_.textVersion) + "/" +
                      std::to_string(shown_.textRevision) + "/" + shown_.locale;
  for (const std::string& text : {shown_.summary, shown_.label, shown_.asks}) words += "\n" + text;
  for (const auto& texts : {shown_.exposed, shown_.kept}) {
    words += "\n";
    for (const std::string& text : texts) words += "\n" + text;
  }
  return words;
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
  lines({shown_.titled ? "" : shown_.summary, shown_.label, shown_.asks});
  if (!shown_.exposed.empty()) {
    AddTitle(T_("bot_run_exposed", "Could be exposed"));
    lines(shown_.exposed);
  }
  if (!shown_.kept.empty()) {
    AddTitle(T_("bot_run_private", "Private"));
    lines(shown_.kept);
  }
  // a `limited:` id is long and names nothing a person knows
  const bool named = shown_.id.rfind("limited:", 0) != 0;
  AddNote(JoinFacts({named ? Format(T_("support_notice_version", "{0}, version {1}"),
                                    InSentence(shown_.id), shown_.textVersion)
                           : std::string(),
                     shown_.locale.empty()
                         ? std::string()
                         : Format(T_("settings_auto_approval_revision", "{0}, revision {1}"),
                                  InSentence(shown_.locale), shown_.textRevision)}));
}

}  // namespace urnw::sidecar
