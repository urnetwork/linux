// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppParts.hpp"

#include "I18n.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"

namespace urnw::sidecar::bot {

FootButton GoAppRunButton(const urnet::SidecarGoAppSnapshot& snapshot, const GoAppAct& act) {
  return {ButtonKind::Primary,
          {T_("programs_run", "Run"),
           [act] { act([](const urnet::SidecarGoAppViewController& c) { c.run(); }); }, false,
           snapshot.can_run},
          snapshot.making_id == urnet::SidecarGoAppDoRun};
}

FootButton GoAppBuildButton(const urnet::SidecarGoAppSnapshot& snapshot, const GoAppAct& act) {
  const auto& file = snapshot.file;
  // nothing of the source changed: only its Go is older than this app's
  const bool onlyOlder = file && !file->source_moved && (file->has_hole || file->is_older_go);
  return {ButtonKind::Primary,
          {!file       ? T_("go_app_build", "Build")
           : onlyOlder ? T_("go_app_rebuild", "Rebuild")
                       : T_("go_app_build_again", "Build again"),
           GoAppBuildAgain(act).run, false, snapshot.can_build},
          snapshot.making_id == urnet::SidecarGoAppDoBuild};
}

Action GoAppBuildAgain(const GoAppAct& act) {
  return {T_("go_app_build_again", "Build again"),
          [act] { act([](const urnet::SidecarGoAppViewController& c) { c.build(); }); }};
}

GoAppBuildLine::GoAppBuildLine(const GoAppAct& act) {
  stop_ = MakeButton(ButtonKind::Secondary, {T_("bot_run_stop", "Stop"), [act] {
                       act([](const urnet::SidecarGoAppViewController& c) { c.cancelBuild(); });
                     }});
  stop_->set_halign(Gtk::Align::START);
  append(*stop_);
  set_visible(false);
}

void GoAppBuildLine::Show(const urnet::SidecarGoAppSnapshot& snapshot) {
  const auto& build = snapshot.build;
  const std::string words = build ? GoAppPhaseWords(*build) : std::string();
  set_visible(!words.empty());
  if (words.empty()) return;
  Progress::Show(ProgressOfCount(build->done_count, 0, build->total_count), {}, words);
  stop_->set_visible(build->preparing);
  const bool stops = snapshot.making_id == urnet::SidecarGoAppDoCancelBuild;
  SetButtonBusy(*stop_, stops);
  stop_->set_sensitive(!stops && snapshot.can_cancel_build);
}

GoAppHole::GoAppHole() { set_visible(false); }

void GoAppHole::Show(const urnet::SidecarGoAppSnapshot& snapshot, const GoAppAct& act) {
  const bool shows = snapshot.file && snapshot.file->has_hole;
  set_visible(shows);
  if (!shows) return;
  std::vector<Action> actions;
  if (GoAppCannotBuildWords(snapshot.build).empty()) {
    Action rebuild = GoAppBuildAgain(act);
    rebuild.label = T_("go_app_rebuild", "Rebuild");
    rebuild.enabled = snapshot.can_build;
    actions.push_back(std::move(rebuild));
  }
  AttentionCard::Show(
      T_("go_app_hole", "Built with a Go version that has a known security hole."), {}, {},
      std::move(actions));
}

}  // namespace urnw::sidecar::bot
