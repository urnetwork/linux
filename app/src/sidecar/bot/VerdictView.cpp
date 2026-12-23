// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/VerdictView.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

// A name of the act's, small over its value or its lines.
void AddNamed(Gtk::Box& box, const std::string& name, const std::vector<std::string>& lines) {
  auto* part = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
  if (!name.empty()) part->append(*MakeOutside(name, "ur-sc-detail"));
  for (const std::string& line : lines) part->append(*MakeOutside(line));
  box.append(*part);
}

void AddAct(Gtk::Box& box, const urnet::SidecarDeliveryAction& act) {
  for (const auto& field : ValuesOf(act.fields)) AddNamed(box, field.name, {field.value});
  if (!act.subject.empty()) box.append(*MakeOutside(act.subject));
  for (const std::string& line : ValuesOf(act.text)) box.append(*MakeOutside(line));
  for (const auto& section : ValuesOf(act.sections)) {
    AddNamed(box, section.title.empty() ? section.name : section.title, ValuesOf(section.lines));
  }
}

}  // namespace

Gtk::Widget* MakeVerdict(const urnet::SidecarDeliveryReview& review) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  box->set_margin_top(4);
  box->set_margin_bottom(4);
  const std::string severity = SeverityWord(review.severity);
  if (!severity.empty()) {
    box->append(*MakeChip(severity, review.severity == urnet::SidecarReviewSeverityMinor
                                        ? Tone::Caution
                                        : Tone::Danger));
  }
  for (const auto& reason : ValuesOf(review.reasons)) {
    box->append(*MakeFinding(reason.finding, reason.criterion, reason.evidence));
  }
  if (!review.action_text.empty()) {
    box->append(*MakeExact(review.action_text));
  } else {
    for (const auto& act : ValuesOf(review.actions)) AddAct(*box, act);
  }
  if (!review.model.empty()) {
    box->append(*MakeWords(std::string(T_("programs_reviewer", "Reviewer")) + " " + InSentence(review.model),
                           "ur-sc-detail"));
  }
  return box;
}

}  // namespace urnw::sidecar::bot
