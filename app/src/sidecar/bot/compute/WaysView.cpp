// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/WaysView.hpp"

#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"

namespace urnw::sidecar::bot {

using Controller = urnet::SidecarModelSettingsViewController;
using Way = urnet::SidecarModelExitRow;

WaysView::WaysView(ModelSettingsAct act) : act_(std::move(act)) {
  providers_ = Gtk::make_managed<Filters>(
      T_("models_exits_title", "Where calls leave from"), [this](const std::string& provider) {
        act_([provider](const Controller& c) { c.openExits(provider, ""); });
      });
  providers_->set_visible(false);
  AddBlock(*providers_);
  tee_ = AddNote(
      T_("models_exits_tee", "The provider never sees your address: URnetwork’s broker calls it"));
  tee_->set_visible(false);
  AddBlock(read_);
  read_.OnRetry([this] { act_([](const Controller& c) { c.refresh(); }); });
  for (Seen& seen : seen_) {
    seen.title = AddTitle({});
    seen.title->set_visible(false);
    seen.ways = Gtk::make_managed<KeyedGroup>();
    seen.ways->set_visible(false);
    AddCard(*seen.ways);
  }
}

void WaysView::Show(const urnet::SidecarModelSettingsSnapshot* snapshot) {
  const auto* page = snapshot && snapshot->exits_page ? &*snapshot->exits_page : nullptr;
  const auto* now = page && page->now ? &*page->now : nullptr;

  std::vector<Option> providers;
  if (snapshot) {
    for (const auto& exit : ValuesOf(snapshot->exits)) {
      providers.push_back({exit.provider, exit.provider_name.empty()
                                              ? std::string(T_("models_exits_all", "All models"))
                                              : SanitizeExternalDisplayText(exit.provider_name)});
    }
  }
  providers_->set_visible(providers.size() > 1);
  if (providers.size() > 1) providers_->Show(providers, {now ? now->provider : std::string()});
  tee_->set_visible(now && now->tee);
  read_.Show(ReadViewFor(
      page, ReadWords{T_("models_exits_refused_policy", "Your Team’s policy doesn’t allow this"),
                      T_("models_unread",
                         "The models couldn’t "
                         "be read.")}));

  // under what the company sees, in the order that the ways come
  std::vector<std::pair<std::string, std::vector<const Way*>>> groups;
  const std::vector<Way> none;
  for (const Way& way : page ? ValuesOf(page->rows) : none) {
    const std::string sees = ModelWaySeesWords(way.kind);
    auto group = groups.begin();
    while (group != groups.end() && group->first != sees) ++group;
    if (group == groups.end()) group = groups.insert(group, {sees, {}});
    group->second.push_back(&way);
  }
  for (size_t i = 0; i < seen_.size(); ++i) {
    const bool shows = i < groups.size();
    const std::vector<const Way*> ways = shows ? groups[i].second : std::vector<const Way*>{};
    seen_[i].title->set_text(shows ? groups[i].first : std::string());
    seen_[i].title->set_visible(shows && !groups[i].first.empty());
    std::vector<std::string> keys;
    for (const Way* way : ways) keys.push_back(way->key);
    seen_[i].ways->Show(keys, [&](Row& line, size_t index) {
      const Way& way = *ways[index];
      line.SetTitle(ModelWayWords(way.kind, way.target));
      line.ShowWhole();
      line.SetNote(
          JoinFacts({way.chosen && now && !now->own
                         ? T_("models_exits_not_chosen", "The default, since you haven’t chosen")
                         : "",
                     ModelWayRefusalWords(way)}));
      line.SetNoteLines(-1);
      line.SetChoice(way.chosen);
      line.OnPress(way.can_choose ? std::function<void()>([this, key = way.key] {
        act_([key](const Controller& c) { c.chooseExit(key); });
      })
                                  : std::function<void()>());
      line.set_sensitive(way.can_choose || way.chosen);
    });
  }
}

}  // namespace urnw::sidecar::bot
