// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/tuning/TuningScreen.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/tuning/ModelTuningScreen.hpp"
#include "sidecar/bot/tuning/TuningRules.hpp"
#include "sidecar/bot/tuning/TuningWords.hpp"

namespace urnw::sidecar::bot {

using Controller = urnet::SidecarTuningViewController;

TuningScreen::TuningScreen(const ScreenContext& context)
    : ListScreen(context, T_("tuning_title", "Tuning")) {
  EnsureBotCss();
  line_ = head().AddNote(T_("tuning_line", "Finds settings that solve more for less."));
  search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
    Act([query](const Controller& c) { c.setQuery(query); });
  });
  search_->set_visible(false);
  head().AddBlock(*search_);
  head().AddCard(none_);
  head().AddBlock(read());
  list().MakeCards([this](Row& row, const RowT& model) { DrawModel(row, model); },
                   [](const RowT& model) -> Glib::ustring {
                     return TuningGroupWords(model.group_id, model.plan_name);
                   });
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openTuningViewController(api);
  });
  // the page of one, where the way here names it
  if (!route().argument.empty()) OpenModel(route().argument, {});
}

void TuningScreen::Draw(const urnet::SidecarTuningSnapshot* snapshot) {
  ShowRows(snapshot, ReadWords{T_("bot_run_models_empty", "No model can be chosen now"),
                               T_("models_unread", "The models couldn’t be read.")});
  SetWords(*line_, !snapshot || snapshot->runs_here
                       ? T_("tuning_line", "Finds settings that solve more for less.")
                       : T_("tuning_elsewhere",
                            "Tuning runs in the URnetwork app on a computer or phone, and in ur."));
  int64_t models = 0;
  if (snapshot) {
    for (const auto& group : ValuesOf(snapshot->groups)) models += group.count;
  }
  // it stays while the person types in it, whatever is found
  search_->set_visible(snapshot && (TuningHasSearch(models, snapshot->query) ||
                                    !search_->get_text().empty()));
  none_.Show(snapshot && snapshot->no_match ? T_("picker_none", "No matching models.") : "");
}

void TuningScreen::DrawModel(Row& row, const RowT& model) {
  const std::string name = SanitizeExternalDisplayText(model.name);
  row.SetTitle(name);
  row.SetNote(TuningRowWords(model));
  row.SetNoteLines(-1);
  if (model.state == urnet::SidecarTuningRunning) {
    row.SetStatus(Dot::Working, T_("program_status_working", "Working"), true);
  } else if (model.state == urnet::SidecarTuningPaused) {
    row.SetStatus(Dot::Waiting, T_("burner_paused", "Paused"), true);
  } else {
    row.SetGo();
  }
  row.SetSelected(!model.key.empty() && model.key == openKey());
  row.OnPress([this, key = model.key, name] { OpenModel(key, name); });
}

void TuningScreen::OpenModel(const std::string& key, const std::string& name) {
  if (model_ && key == openKey()) return;
  ScreenContext own = context();
  own.route = TuningRoute(key);
  own.back = [this, alive = alive()] {
    // later: it is asked from the page itself
    Glib::signal_idle().connect_once([this, alive] {
      if (!alive.expired()) CloseModel();
    });
  };
  model_ = Gtk::make_managed<ModelTuningScreen>(own, name);
  OpenBeside(key, name, *model_, [this] { CloseModel(); });
}

void TuningScreen::CloseModel() {
  model_ = nullptr;
  CloseInner();
}

}  // namespace urnw::sidecar::bot
