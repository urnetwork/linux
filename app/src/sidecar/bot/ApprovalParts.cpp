// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/ApprovalParts.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/ApprovalWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using settings::ApprovalFields;
using settings::ApprovalLine;

void AddLine(std::vector<ApprovalLine>& lines, const char* label, const std::string& value) {
  if (!value.empty()) lines.push_back({label, {ApprovalLine::Value{value}}});
}

// The ids and hashes, which only support asks for, come last: the core's text has them too.
void AddFields(std::vector<ApprovalLine>& lines, const ApprovalFields& fields,
               const ApprovalFields& support) {
  for (const ApprovalFields* each : {&fields, &support}) {
    for (ApprovalLine& line : settings::ApprovalLinesOf(*each)) lines.push_back(std::move(line));
  }
}

void AddUses(std::vector<ApprovalLine>& lines, bool isTemplate, int64_t count) {
  if (isTemplate || count > 1)
    AddLine(lines, T_("settings_approval_uses", "Number of uses"), CountText(count));
}

std::string NameOf(const std::string& act) { return settings::ApprovalActWords(act); }

}  // namespace

std::optional<ApprovalParts> PartsOf(const urnet::SidecarApprovalDetail& detail) {
  // the events of a calendar, the number to compare and the machines of a removal have their
  // place on the approval's own page
  if (!detail.worded || !ValuesOf(detail.events).empty() || !ValuesOf(detail.workers).empty() ||
      !detail.safety_number.empty()) {
    return std::nullopt;
  }
  ApprovalParts parts;
  parts.name = NameOf(detail.action_id);
  parts.meanings = settings::ApprovalSentencesOf(detail.meanings);
  parts.warnings = settings::ApprovalSentencesOf(detail.warnings);
  parts.reasons = settings::ApprovalSentencesOf(detail.reasons);
  AddLine(parts.lines, T_("approval_field_act", "Action"),
          settings::UnnamedApprovalAct(detail.kind_id, detail.action_id));
  AddUses(parts.lines, detail.template_, detail.use_count);
  AddFields(parts.lines, detail.fields, detail.support_fields);
  if (detail.asks_presence) {
    AddLine(parts.lines, T_("approval_field_confirm", "Confirmation"),
            T_("other_device_presence_required", "Presence check required"));
  }
  return parts;
}

std::optional<ApprovalParts> PartsOf(const urnet::SidecarThreadApprovalView& approval) {
  if (!approval.worded) return std::nullopt;
  ApprovalParts parts;
  parts.name = NameOf(approval.approval_kind);
  parts.meanings = settings::ApprovalSentencesOf(approval.meanings);
  parts.warnings = settings::ApprovalSentencesOf(approval.warnings);
  parts.reasons = settings::ApprovalSentencesOf(approval.reasons);
  AddLine(parts.lines, T_("approval_field_act", "Action"),
          settings::UnnamedApprovalAct("request", approval.approval_kind));
  AddUses(parts.lines, approval.template_, approval.use_count);
  AddFields(parts.lines, approval.fields, approval.support_fields);
  return parts;
}

std::string DigestOf(const std::optional<ApprovalParts>& parts) {
  if (!parts) return {};
  std::string digest = std::to_string(parts->name.size()) + ":" + parts->name;
  for (const std::string& part :
       {settings::ApprovalDigest(parts->meanings), settings::ApprovalDigest(parts->warnings),
        settings::ApprovalDigest(parts->lines), settings::ApprovalDigest(parts->reasons)}) {
    digest += std::to_string(part.size()) + ":" + part;
  }
  return digest;
}

ApprovalPartsBox::ApprovalPartsBox() : Gtk::Box(Gtk::Orientation::VERTICAL, 8) {
  append(meanings_);
  append(warnings_);
  append(lines_);
  append(reasons_);
  set_visible(false);
}

void ApprovalPartsBox::Show(const std::optional<ApprovalParts>& parts) {
  set_visible(parts.has_value());
  const std::string digest = DigestOf(parts);
  if (digest == shown_) return;
  shown_ = digest;
  while (auto* child = lines_.get_first_child()) lines_.remove(*child);
  const ApprovalParts none;
  const ApprovalParts& shown = parts ? *parts : none;
  meanings_.Show(shown.meanings);
  warnings_.Show(shown.warnings);
  reasons_.Show(shown.reasons);
  if (!shown.lines.empty()) lines_.append(*settings::MakeApprovalLines(shown.lines));
  lines_.set_visible(!shown.lines.empty());
}

}  // namespace urnw::sidecar::bot
