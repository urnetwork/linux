// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/InstructionsScreen.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/AttachedParts.hpp"

namespace urnw::sidecar::bot {
namespace {
using Controller = urnet::SidecarAgentInstructionsViewController;
}  // namespace

InstructionsScreen::InstructionsScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("agent_prefs_instructions", "Instructions"), std::move(link)) {
  column().AddNote(T_("agent_prefs_explanation",
                      "Your instructions start every run. They and your preferences go to the "
                      "model named for that run. The agent also reads the repository’s "
                      "AGENTS.md and trusts it only if it came from your own devices or clean "
                      "runs."));
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });
  text_ = Gtk::make_managed<AnswerField>(
      T_("agent_prefs_instructions", "Instructions"),
      [this](const std::string& text) {
        isTyped_ = true;
        Act([text](const Controller& c) { c.setDraft(text); });
      });
  content_.append(*text_);
  size_ = MakeNote({});
  content_.append(*size_);
  content_.append(failed_);
  newerNote_ = MakeWords(T_("bot_thr_changed",
                            "It changed since this was shown, and nothing was done. Read it "
                            "again."),
                         "ur-sc-warned");
  g_object_set(newerNote_->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  content_.append(*newerNote_);
  newer_ = MakeExact({});
  content_.append(*newer_);
  column().AddBlock(content_);
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openAgentInstructionsViewController(api);
  });
}

void InstructionsScreen::Draw(const urnet::SidecarAgentInstructionsSnapshot* snapshot) {
  const auto* now = snapshot && snapshot->instructions ? &*snapshot->instructions : nullptr;
  ReadView view = ReadViewFor(snapshot, ReadWords{T_("agent_prefs_unavailable",
                                                     "These settings couldn’t be verified. "
                                                     "Reload them before making changes."),
                                                  T_("agent_prefs_unavailable",
                                                     "These settings couldn’t be verified. "
                                                     "Reload them before making changes.")});
  read_.Show(view);
  content_.set_visible(now != nullptr);
  if (!now) {
    ShowFoot({});
    return;
  }
  const bool drafts = now->has_draft;
  if (drafts || text_->text() == now->text) isTyped_ = false;
  if (drafts) {
    text_->Set(now->draft);
  } else if (!isTyped_) {
    // a draft that was let go, or what another device saved
    text_->Replace(now->text);
  }
  text_->set_sensitive(now->can_edit);
  std::vector<std::string> facts = {Format(T_("agent_prefs_byte_count", "{0} / {1} B"),
                                           CountText(now->byte_count),
                                           CountText(now->max_byte_count))};
  if (now->changed_millis > 0) {
    facts.push_back(T_("agent_prefs_changed", "Last changed"));
    facts.push_back(AgoText(now->changed_millis));
  }
  SetWords(*size_, JoinFacts(facts));
  if (now->byte_count > now->max_byte_count) {
    size_->add_css_class("ur-sc-error");
  } else {
    size_->remove_css_class("ur-sc-error");
  }
  failed_.Show(AttachedFailureWords(snapshot->failed_reason));
  newerNote_->set_visible(now->has_newer);
  newer_->set_visible(now->has_newer);
  newer_->SetText(now->has_newer ? SanitizeExternalDisplayText(now->text) : "");
  if (!drafts) {
    ShowFoot({});
    return;
  }
  ShowFoot(
      {{ButtonKind::Secondary,
        {T_("cancel", "Cancel"), [this] { Act([](const Controller& c) { c.discardDraft(); }); },
         false, !snapshot->is_saving}},
       {ButtonKind::Primary,
        {T_("save", "Save"),
         [this, revision = now->revision] {
           Act([revision](const Controller& c) { c.save(revision); });
         },
         false, now->can_save},
        snapshot->is_saving}});
}

}  // namespace urnw::sidecar::bot
