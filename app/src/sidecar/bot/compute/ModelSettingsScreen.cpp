// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ModelSettingsScreen.hpp"

#include <algorithm>
#include <set>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarModelSettingsViewController;

// the design's small size: a list of this many has no search
constexpr int64_t kSmallCount = 12;
constexpr const char* kExitsKey = "exits";
constexpr const char* kAllowKey = "allow";
constexpr const char* kPlacesKey = "places";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// The country of the machine's own locale: "AT" of "de_AT.UTF-8". "" for none.
std::string OwnCountry() {
  const char* const* languages = g_get_language_names_with_category("LC_MESSAGES");
  const std::string locale = languages && *languages ? *languages : "";
  const size_t at = locale.find('_');
  return at == std::string::npos ? std::string() : locale.substr(at + 1, 2);
}

// The names of companies in one sentence.
std::string NamesOf(const std::optional<urnet::StringList>& names) {
  std::string all;
  for (const std::string& name : ShownNames(names)) all += (all.empty() ? "" : ", ") + name;
  return all;
}

// Whether each word that was typed is in the place's name or its code.
bool Matches(const std::pair<std::string, std::string>& place, const Glib::ustring& query) {
  const Glib::ustring name = Glib::ustring(place.second).casefold();
  const Glib::ustring code = Glib::ustring(place.first).casefold();
  const std::string words = query.casefold();
  size_t from = 0;
  while (from < words.size()) {
    const size_t space = std::min(words.find(' ', from), words.size());
    const std::string word = words.substr(from, space - from);
    from = space + 1;
    if (word.empty()) continue;
    if (name.raw().find(word) == std::string::npos && code.raw().find(word) == std::string::npos) {
      return false;
    }
  }
  return true;
}

}  // namespace

// ---- Reset -----------------------------------------------------------------------------------

ModelResetSheet::ModelResetSheet(Gtk::Widget& over, ModelSettingsAct act,
                                 std::function<void()> left)
    : LiveSheet(over, T_("picker_reset", "Reset to recommended"), std::move(left)),
      act_(std::move(act)) {
  column().append(read_);
  read_.OnRetry([this] { act_([](const Controller& c) { c.refresh(); }); });
  column().append(rows_);
  column().append(changed_);
  FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] { close(); });
  reset_ = FootButtonOf(
      foot_, ButtonKind::Primary, T_("picker_reset", "Reset to recommended"),
      [this] {
        // the press asks again: rows that have just changed weren't laid out yet
        if (!isRead()) return;
        act_([revision = revision_](const Controller& c) { c.confirmReset(revision); });
      });
  SetFoot(foot_);
}

void ModelResetSheet::Show(const urnet::SidecarModelResetReview& review) {
  revision_ = review.revision;
  const auto& rows = ValuesOf(review.rows);
  std::vector<std::string> keys;
  for (const auto& row : rows) keys.push_back(row.task);
  // each model with its price and who would see the work: all of it is agreed to
  std::string asked;
  rows_.Show(keys, [&](Row& line, size_t index) {
    const auto& row = rows[index];
    std::vector<std::string> facts = {
        Shown(row.name),
        row.local && row.free ? std::string(T_("picker_free", "Local · free")) : Shown(row.price),
        row.local ? std::string() : WithoutTier(row.tier_id, Shown(row.privacy))};
    for (const std::string& told : ShownNames(row.disclosures)) facts.push_back(told);
    line.SetTitle(ModelTaskWords(row.task));
    SetTier(line, row.tier_id);
    line.SetNote(JoinFacts(facts));
    line.SetNoteLines(-1);
    asked += row.task + "\n" + row.tier_id + "\n" + JoinFacts(facts) + "\n";
  });
  // rows that were read stay to be read, whatever became of the next read
  read_.set_visible(rows.empty());
  if (rows.empty()) {
    read_.Show(
        ReadViewFor(&review, ReadWords{T_("bot_run_models_empty", "No model can be chosen now"),
                                       T_("models_unread",
                                          "The "
                                          "models "
                                          "couldn’t be read.")}));
  }
  changed_.Show(
      review.changed ? T_("models_changed", "This model changed. Check it and choose again.") : "");
  SetButtonBusy(*reset_, review.saving);
  SetAccept(*reset_, asked, !review.revision.empty() && !review.saving);
}

// ---- the page --------------------------------------------------------------------------------

ModelSettingsScreen::ModelSettingsScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("models_title", "Models"), std::move(link)),
      exits_([this](std::function<void(const Controller&)> act) { Act(std::move(act)); }),
      placeRows_(ListWindow::Newest::Top, T_("country", "Country")),
      allowed_(ListWindow::Newest::Top, T_("models_allow", "Allowed models")) {
  MakeList();
  exits_.SetUnder(0);
  inner().AddBlock(exits_);
  MakePlaces();
  MakeAllowed();
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openModelSettingsViewController(api);
  });
}

void ModelSettingsScreen::MakeList() {
  column().AddCard(unreadable_);
  column().AddCard(failed_);
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });

  content_.SetUnder(0);
  content_.AddTitle(T_("models_picks_title", "For each type of task"));
  content_.AddCard(picks_);

  model_ = Gtk::make_managed<Row>(T_("models_default", "Default"));
  model_->SetNoteLines(-1);
  model_->SetGo();
  model_->OnPress([this] {
    link_->takesModel = [this, alive = alive()](const std::string& model) {
      if (alive.expired()) return;
      Act([model](const Controller& c) { c.setDefault(model, ""); });
    };
    context().open(ModelChoiceRoute());
  });
  default_.Add(*model_);
  effort_ = Gtk::make_managed<Row>(T_("models_effort", "Effort"));
  default_.Add(*effort_);
  content_.AddCard(default_);

  // who can read the work, with a switch for each tier
  privacy_ = Gtk::make_managed<Row>(T_("model_tiers_page", "Model privacy"));
  privacy_->SetGo();
  privacy_->OnPress([this] {
    const auto drop = [this, alive = alive()] {
      // it calls this from within itself
      Glib::signal_idle().connect_once([this, alive] {
        if (!alive.expired()) tiers_.reset();
      });
    };
    tiers_ = std::make_unique<TiersTask>(*this, context().host, false, drop, drop);
  });
  ways_ = Gtk::make_managed<Row>(T_("models_exits_row", "Leaves from"));
  ways_->SetNoteLines(-1);
  ways_->SetGo();
  ways_->OnPress([this] { Act([](const Controller& c) { c.openExits("", ""); }); });
  where_ = Gtk::make_managed<Row>(T_("models_residency", "Where models may run"));
  where_->SetNoteLines(-1);
  where_->SetGo();
  where_->OnPress([this] {
    placesOpen_ = true;
    DrawInner(page_ ? &*page_ : nullptr);
  });
  allow_ = Gtk::make_managed<Row>(T_("models_allow", "Allowed models"));
  allow_->SetGo();
  allow_->OnPress([this] { Act([](const Controller& c) { c.editAllowed(); }); });
  for (Row* row : {privacy_, ways_, where_, allow_}) rules_.Add(*row);
  content_.AddCard(rules_);

  cacheTitle_ = content_.AddTitle(T_("models_cache_longer", "Longer cache where it pays"));
  cacheNote_ = content_.AddNote({});
  content_.AddCard(shares_);
  cache_ = Gtk::make_managed<Choice>(
      T_("models_cache_longer", "Longer cache where it pays"),
      std::vector<Option>{{urnet::SidecarModelCacheAuto, T_("auto", "Auto")},
                          {urnet::SidecarModelCacheOff, T_("off", "Off")}},
      [this](const std::string& mode) {
        Act([mode](const Controller& c) { c.setCacheLonger(mode); });
      });
  content_.AddBlock(*cache_);
  searchTitle_ = content_.AddTitle(T_("models_search_engine", "Web search engine"));
  content_.AddCard(search_);

  auto* more = content_.AddGroup();
  auto* tuning = Gtk::make_managed<Row>(T_("tuning_title", "Tuning"));
  tuning->SetGo();
  tuning->OnPress([this] { context().open(TuningRoute()); });
  more->Add(*tuning);
  auto* plans = Gtk::make_managed<Row>(T_("account_plans", "Plans"));
  plans->SetGo();
  plans->OnPress([this] { context().open(PersonalPlansRoute()); });
  more->Add(*plans);
  reset_ = Gtk::make_managed<Row>(T_("picker_reset", "Reset to recommended"));
  reset_->OnPress([this] { Act([](const Controller& c) { c.openReset(); }); });
  more->Add(*reset_);
  column().AddBlock(content_);
}

void ModelSettingsScreen::MakePlaces() {
  teamTitle_ = placesHead_.AddTitle(T_("models_team_rule", "Your team's rule"));
  placesHead_.AddCard(team_);
  placesHead_.AddCard(placeRules_);
  noHolder_ = placesHead_.AddNote({});
  noTee_ = placesHead_.AddNote({});
  placesHead_.AddNote(T_("models_residency_line",
                         "Restrictions turn off anonymous holders and providers without a TEE. "
                         "A seller’s own word about where its machines are never counts."));
  // over the long list, where it stays in reach
  savePlaces_ =
      MakeButton(ButtonKind::Primary, {T_("save", "Save"), [this] {
                                         Act([](const Controller& c) { c.saveResidency(); });
                                         placesOpen_ = false;
                                         DrawInner(page_ ? &*page_ : nullptr);
                                       }});
  placesHead_.AddBlock(*savePlaces_);
  near_ = Gtk::make_managed<Filters>(T_("country", "Country"),
                                     [this](const std::string& place) { TogglePlace(place); });
  placesHead_.AddBlock(*near_);
  searchPlaces_ =
      MakeSearch(T_("country", "Country"), [this](const std::string&) { DrawPlaceRows(); });
  placesHead_.AddBlock(*searchPlaces_);
  placesHead_.SetUnder(12);
  placeRows_.MakeCards([this](Row& row, const Place& place) {
    row.SetTitle(place.name);
    row.SetChoice(place.on);
    row.OnPress([this, key = place.key] { TogglePlace(key); });
    row.set_sensitive(page_ && page_->can_change);
  });
  placeRows_.SetHead(placesHead_);
}

void ModelSettingsScreen::MakeAllowed() {
  allowedHead_.AddNote(T_("models_allow_line",
                          "Check the models to allow. Each effort of a checked model is allowed."));
  allowedHead_.AddCard(tooMany_);
  allowEvery_ = FootButtonOf(allowedButtons_, ButtonKind::Secondary,
                             T_("models_allow_every_action", "Allow every model"),
                             [this] { Act([](const Controller& c) { c.allowEvery(); }); });
  saveAllowed_ = FootButtonOf(allowedButtons_, ButtonKind::Primary, T_("save", "Save"),
                              [this] { Act([](const Controller& c) { c.saveAllowed(); }); });
  allowedHead_.AddBlock(allowedButtons_);
  searchAllowed_ =
      MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
        if (query == allowedQuery_) return;
        allowedQuery_ = query;
        Act([query](const Controller& c) { c.setAllowedQuery(query); });
      });
  allowedHead_.AddBlock(*searchAllowed_);
  allowedHead_.AddCard(noneAllowed_);
  allowedHead_.SetUnder(12);
  allowed_.failed = T_("models_unread", "The models couldn’t be read.");
  allowed_.MakeCards([this](Row& row, const urnet::SidecarModelAllowRow& model) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(model.name));
    SetTier(row, model.tier_id);
    row.SetNote(ModelLines(model.full_names,
                           {JoinFacts({Shown(model.provider_name),
                                       model.local ? std::string(T_("picker_free", "Local · free"))
                                                   : WithoutTier(model.tier_id,
                                                                 Shown(model.label))})}));
    row.SetChoice(model.allowed);
    row.OnPress([this, key = model.key, on = !model.allowed] {
      Act([key, on](const Controller& c) { c.setAllowed(key, on); });
    });
    row.set_sensitive(!savingAllowed_);
  });
  allowed_.SetHead(allowedHead_);
  allowed_.onOlder = [this] { Act([](const Controller& c) { c.loadMoreAllowed(); }); };
}

void ModelSettingsScreen::Draw(const Snapshot* snapshot) {
  if (snapshot) {
    page_ = *snapshot;
  } else {
    page_.reset();
  }
  DrawList(snapshot);
  DrawInner(snapshot);
  const auto* review = snapshot && snapshot->reset ? &*snapshot->reset : nullptr;
  Keep(
      resetSheet_, review != nullptr,
      [this] {
        return std::make_unique<ModelResetSheet>(
            *this, [this](std::function<void(const Controller&)> act) { Act(std::move(act)); },
            [this] { Act([](const Controller& c) { c.cancelReset(); }); });
      },
      [&](ModelResetSheet& sheet) { sheet.Show(*review); });
}

void ModelSettingsScreen::DrawList(const Snapshot* snapshot) {
  const ReadView view =
      ReadViewFor(snapshot, ReadWords{T_("bot_run_models_empty", "No model can be chosen now"),
                                      T_("models_unread",
                                         "The models couldn’t be "
                                         "read.")});
  const bool content = view.body == ReadBody::Content;
  const bool unreadable = snapshot && snapshot->unreadable;
  // rules that can't be read allow no model
  unreadable_.Show(unreadable ? T_("models_unreadable",
                                   "These settings couldn’t be read, so no model is "
                                   "allowed.")
                              : "");
  failed_.Show(
      snapshot ? ModelErrorWords(snapshot->error_act, snapshot->error_id) : "",
      Action{T_("got_it", "Got it"), [this] { Act([](const Controller& c) { c.clearError(); }); }});
  read_.Show(view);
  content_.set_visible(content && !unreadable);
  if (!content || unreadable) return;

  const auto& picks = ValuesOf(snapshot->picks);
  std::vector<std::string> keys;
  for (const auto& pick : picks) keys.push_back(pick.task);
  picks_.Show(keys, [&](Row& row, size_t index) {
    const auto& pick = picks[index];
    row.SetTitle(ModelTaskWords(pick.task));
    SetTier(row, pick.tier_id);
    row.SetNote(ModelPickWords(pick));
    row.SetNoteLines(-1);
    row.SetGo();
    row.OnPress([this, task = pick.task] { context().open(ModelsRoute(task)); });
  });
  DrawDefault(*snapshot);
  DrawRules(*snapshot);
  DrawCache(*snapshot);
  DrawSearch(*snapshot);
  reset_->set_sensitive(snapshot->can_change);
}

// What runs where a type of task has no pick, and how hard it thinks.
void ModelSettingsScreen::DrawDefault(const Snapshot& snapshot) {
  const urnet::SidecarModelDefault model =
      snapshot.default_model ? *snapshot.default_model : urnet::SidecarModelDefault{};
  model_->SetNote(
      model.uses == urnet::SidecarModelUsesNone
          ? std::string(T_("models_allow_none", "No model"))
          : JoinFacts({Shown(model.name), model.local ? T_("picker_free", "Local · free") : "",
                       model.unavailable ? T_("picker_group_gone", "No longer offered") : ""}));
  SetTier(*model_, model.tier_id);
  model_->set_sensitive(snapshot.can_change);

  const auto& efforts = ValuesOf(model.efforts);
  const bool chooses = model.uses == urnet::SidecarModelUsesDefault && !efforts.empty();
  effort_->set_visible(chooses);
  if (!chooses) return;
  effort_->SetNote(Shown(model.effort));
  effort_->set_sensitive(snapshot.can_change);
  std::string digest = model.key + " " + model.effort;
  for (const std::string& effort : efforts) digest += " " + effort;
  if (digest == effortDigest_) return;  // an open menu stays open
  effortDigest_ = digest;
  std::vector<Action> menu;
  for (const std::string& effort : efforts) {
    menu.push_back({Shown(effort),
                    [this, key = model.key, effort] {
                      Act([key, effort](const Controller& c) { c.setDefault(key, effort); });
                    },
                    false, true, effort == model.effort});
  }
  effort_->SetMenu(menu);
}

// Who may read the work, how calls leave, and where and which models may run.
void ModelSettingsScreen::DrawRules(const Snapshot& snapshot) {
  privacy_->SetNote(TiersOffWords(snapshot.tiers_off_count));

  const auto& exits = ValuesOf(snapshot.exits);
  ways_->set_visible(!exits.empty());
  if (!exits.empty()) {
    const auto own = std::count_if(exits.begin() + 1, exits.end(),
                                   [](const urnet::SidecarModelExit& exit) { return exit.own; });
    // the way of all, and how many providers have one of their own
    ways_->SetNote(JoinFacts({ModelWayWords(exits.front().kind, exits.front().target),
                              own == 0 ? std::string() : "+" + CountText(own)}));
  }
  where_->set_visible(snapshot.residency_saved.has_value());
  if (snapshot.residency_saved) where_->SetNote(ModelResidencyWords(*snapshot.residency_saved));

  allow_->SetNote(snapshot.allows_every ? std::string(T_("models_allow_every", "Every model"))
                  : snapshot.allowed_count == 0
                      ? std::string(T_("models_allow_none", "No model"))
                      : Format(TN_("models_allow_some", "{} model", "{} models",
                                   static_cast<unsigned long>(snapshot.allowed_count)),
                               CountText(snapshot.allowed_count)));
  allow_->set_sensitive(snapshot.can_change);
  ways_->SetSelected(openKey() == kExitsKey);
  where_->SetSelected(openKey() == kPlacesKey);
  allow_->SetSelected(openKey() == kAllowKey);
}

void ModelSettingsScreen::DrawCache(const Snapshot& snapshot) {
  cacheTitle_->set_visible(snapshot.can_set_cache);
  SetWords(*cacheNote_, Shown(snapshot.cache_line));
  cacheNote_->set_visible(snapshot.can_set_cache && !snapshot.cache_line.empty());
  cache_->set_visible(snapshot.can_set_cache);
  cache_->Set(snapshot.cache_longer);
  cache_->set_sensitive(snapshot.can_change);
  const auto& shares = ValuesOf(snapshot.cache_rows);
  std::vector<std::string> keys;
  if (snapshot.can_set_cache) {
    for (const auto& share : shares) keys.push_back(share.name);
  }
  shares_.Show(keys, [&](Row& row, size_t index) {
    const auto& share = shares[index];
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(share.name));
    row.SetNote(ModelLines(share.full_names,
                           {T_("models_cache_share", "Read from cache in the last 30 days")}));
    row.SetValue(PercentText(share.cached_basis_points / 100));
  });
}

// Who reads what is searched for: each choice says to whom a search goes, and what it costs.
void ModelSettingsScreen::DrawSearch(const Snapshot& snapshot) {
  using Engine = urnet::SidecarModelSearchEngineRow;
  std::vector<Engine> engines = ValuesOf(snapshot.search_engines);
  // with an older service there is nothing to choose
  searchTitle_->set_visible(!engines.empty());
  const auto isChosen = [&](const Engine& engine) { return engine.id == snapshot.search_engine; };
  if (!engines.empty() && std::none_of(engines.begin(), engines.end(), isChosen)) {
    Engine newer;
    newer.id = snapshot.search_engine;
    newer.state_id = urnet::SidecarModelSearchEngineNotOffered;
    engines.push_back(newer);
  }
  std::vector<std::string> keys;
  for (const Engine& engine : engines) keys.push_back(engine.id);
  search_.Show(keys, [&](Row& row, size_t at) {
    const Engine& engine = engines[at];
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(SearchEngineName(engine));
    row.SetNote(SearchEngineNote(engines, at));
    row.SetChoice(isChosen(engine));
    row.OnPress([this, id = engine.id] {
      Act([id](const Controller& c) { c.setSearchEngine(id); });
    });
    row.set_sensitive(snapshot.can_change && engine.state_id.empty());
  });
}

// ---- what it opens -----------------------------------------------------------------------------

void ModelSettingsScreen::DrawInner(const Snapshot* snapshot) {
  exits_.set_visible(snapshot && snapshot->exits_page);
  if (snapshot && snapshot->exits_page) {
    exits_.Show(snapshot);
    OpenInner(kExitsKey, T_("models_exits_title", "Where calls leave from"),
              [this] { Act([](const Controller& c) { c.closeExits(); }); });
  } else if (snapshot && snapshot->allow) {
    DrawAllowed(*snapshot->allow);
    OpenInner(
        kAllowKey, T_("models_allow", "Allowed models"),
        [this] { Act([](const Controller& c) { c.cancelAllowed(); }); }, &allowed_);
  } else if (snapshot && placesOpen_ && snapshot->residency) {
    DrawPlaces(*snapshot);
    OpenInner(
        kPlacesKey, T_("models_residency", "Where models may run"),
        [this] {
          Act([](const Controller& c) { c.cancelResidency(); });
          placesOpen_ = false;
          DrawInner(page_ ? &*page_ : nullptr);
        },
        &placeRows_);
  } else {
    CloseInner();
  }
  if (snapshot) DrawRules(*snapshot);  // the row of the page that is open
}

// T62: the rule, what it turns off, and the places it names.
void ModelSettingsScreen::DrawPlaces(const Snapshot& snapshot) {
  const urnet::SidecarModelResidency& rule = *snapshot.residency;
  teamTitle_->set_visible(snapshot.team_residency.has_value());
  team_.Show(
      snapshot.team_residency ? std::vector<std::string>{"team"} : std::vector<std::string>{},
      [&](Row& row, size_t) {
        row.ShowWhole();
        row.SetTitle(ModelResidencyWords(*snapshot.team_residency));
      });
  static const std::vector<std::string> kRules = {
      urnet::SidecarModelResidencyAnywhere, urnet::SidecarModelResidencyCustodian,
      urnet::SidecarModelResidencyAllow, urnet::SidecarModelResidencyDeny};
  placeRules_.Show(kRules, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetTitle(ModelRuleWords(kRules[index]));
    row.SetChoice(kRules[index] == rule.rule);
    row.OnPress([this, chosen = kRules[index]] {
      Act([chosen](const Controller& c) { c.setResidencyRule(chosen); });
    });
    row.set_sensitive(snapshot.can_change);
  });
  const bool limits = rule.rule != urnet::SidecarModelResidencyAnywhere;
  const std::string unnamed = NamesOf(snapshot.unnamed_holders);
  SetWords(*noHolder_, Format(T_("models_residency_off_holder",
                                 "Turns off models from {}: no company is named as holding "
                                 "their machines."),
                              unnamed));
  noHolder_->set_visible(limits && !unnamed.empty());
  const std::string noTee = NamesOf(snapshot.no_tee_providers);
  SetWords(*noTee_, Format(T_("models_residency_off_tee",
                              "Turns off models from {}: they don’t run in a TEE."),
                           noTee));
  noTee_->set_visible(limits && !noTee.empty());
  savePlaces_->set_sensitive(snapshot.can_save_residency);

  if (placeCodes_ != ValuesOf(snapshot.places)) {
    placeCodes_ = ValuesOf(snapshot.places);
    places_.clear();
    for (const std::string& place : placeCodes_) places_.emplace_back(place, ModelPlaceName(place));
    // the bloc first and the countries by name
    std::vector<std::pair<std::string, size_t>> order;
    for (size_t i = 0; i < places_.size(); ++i) {
      const bool bloc = places_[i].first == urnet::SidecarModelPlaceEurope;
      order.emplace_back((bloc ? "0" : "1") + Glib::ustring(places_[i].second).collate_key(), i);
    }
    std::sort(order.begin(), order.end());
    std::vector<std::pair<std::string, std::string>> sorted;
    for (const auto& [key, at] : order) sorted.push_back(places_[at]);
    places_ = std::move(sorted);
  }
  DrawPlaceRows();
}

void ModelSettingsScreen::DrawPlaceRows() {
  if (!page_ || !page_->residency) return;
  const urnet::SidecarModelResidency& rule = *page_->residency;
  const bool names = rule.rule == urnet::SidecarModelResidencyAllow ||
                     rule.rule == urnet::SidecarModelResidencyDeny;
  const Glib::ustring query = searchPlaces_->get_text();
  const auto& chosen = ValuesOf(rule.places);
  const std::set<std::string> on(chosen.begin(), chosen.end());

  // the likely ones first, then every place
  std::vector<Option> likely;
  for (const std::string& code :
       {std::string(urnet::SidecarModelPlaceEurope), std::string("US"), OwnCountry()}) {
    const bool there = std::any_of(likely.begin(), likely.end(),
                                   [&](const Option& option) { return option.id == code; });
    const auto place = std::find_if(places_.begin(), places_.end(),
                                    [&](const auto& each) { return each.first == code; });
    if (!there && place != places_.end()) likely.push_back({code, place->second});
  }
  near_->set_visible(names && query.empty() && !likely.empty());
  near_->Show(likely, on);
  near_->set_sensitive(page_->can_change);
  searchPlaces_->set_visible(names);

  std::vector<Place> rows;
  std::string digest = page_->can_change ? "1" : "0";
  if (names) {
    for (const auto& place : places_) {
      if (!Matches(place, query)) continue;
      rows.push_back({place.first, place.second, on.count(place.first) > 0});
      digest += place.first + (rows.back().on ? "+" : "-");
    }
  }
  if (digest == placesDigest_) return;
  placesDigest_ = digest;
  urnet::SidecarListWindow list;
  list.reset = true;
  list.count = list.total_count = static_cast<int64_t>(rows.size());
  urnet::SidecarListEdit all;
  all.added = static_cast<int64_t>(rows.size());
  list.edits = urnet::SidecarListEditList{all};
  placeRows_.ShowRows(list, std::optional<std::vector<Place>>(std::move(rows)));
}

void ModelSettingsScreen::TogglePlace(const std::string& place) {
  if (!page_ || !page_->residency) return;
  const auto& chosen = ValuesOf(page_->residency->places);
  const bool on = std::find(chosen.begin(), chosen.end(), place) == chosen.end();
  Act([place, on](const Controller& c) { c.setResidencyPlace(place, on); });
}

// The models that may run, all or those that are checked.
void ModelSettingsScreen::DrawAllowed(const urnet::SidecarModelAllowPage& page) {
  tooMany_.Show(page.name_count > page.name_max_count
                    ? Format(TN_("models_allow_too_many",
                                 "The models checked take {0} name (one for each effort), but "
                                 "the list holds at most {1}. Check fewer, or allow every model.",
                                 "The models checked take {0} names (one for each effort), but "
                                 "the list holds at most {1}. Check fewer, or allow every model.",
                                 static_cast<unsigned long>(page.name_count)),
                             CountText(page.name_count), CountText(page.name_max_count))
                    : std::string());
  allowEvery_->set_sensitive(!page.saving);
  SetButtonBusy(*saveAllowed_, page.saving);
  saveAllowed_->set_sensitive(page.can_save && !page.saving);
  const int64_t count = page.list ? page.list->total_count : 0;
  searchAllowed_->set_visible(count > kSmallCount || !allowedQuery_.empty());
  noneAllowed_.Show(count == 0 ? T_("picker_none", "No matching models.") : "");
  const bool saving = std::exchange(savingAllowed_, page.saving);
  allowed_.Show(page);
  if (saving != savingAllowed_) allowed_.RedrawRows();
}

#ifdef UR_DEVELOPER_SHELL
void ModelSettingsScreen::ShowPlaces(const Snapshot& sample) {
  placesOpen_ = true;
  ShowSample(sample);
}
#endif

}  // namespace urnw::sidecar::bot
