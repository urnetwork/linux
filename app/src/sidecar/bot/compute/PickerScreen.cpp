// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/PickerScreen.hpp"

#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <utility>
#include <vector>

#include "AppPrefs.hpp"
#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarModelPickerViewController;
using ModelRow = urnet::SidecarModelRow;

// the design's small size: a list of this many has no search
constexpr int64_t kSmallCount = 12;
// app_prefs.json: the type of task that the person's own picker showed last
constexpr const char* kTaskPref = "sidecar_model_task";
constexpr const char* kMethodKey = "method";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

template <typename Values, typename KeyOf>
std::vector<std::string> KeysOf(const Values& values, KeyOf keyOf) {
  std::vector<std::string> keys;
  for (const auto& value : values) keys.push_back(keyOf(value));
  return keys;
}

std::vector<Option> TaskOptions() {
  std::vector<Option> tasks;
  for (const std::string& task : ModelTasks()) tasks.push_back({task, ModelTaskWords(task)});
  return tasks;
}

// What the picker is opened for, from its route.
struct Target {
  std::string use = urnet::SidecarModelUsePersonal;
  std::string task;
  std::string program;
  std::string version;
  std::string pick;
};
Target TargetOf(const Route& route) {
  Target target;
  const ProgramModel program = ProgramModelOf(route);
  if (!program.program.empty()) {
    target.use = urnet::SidecarModelUseProgram;
    target.program = program.program;
    target.version = program.version;
    target.task = program.task;
    target.pick = program.pick;
  } else if (route == ModelChoiceRoute()) {
    target.use = urnet::SidecarModelUseChoice;
  } else {
    target.task = route.argument.empty() ? prefs::Get<std::string>(kTaskPref, "") : route.argument;
  }
  return target;
}

}  // namespace

// ---- the question of a pick ----------------------------------------------------------------

PickSheet::PickSheet(Gtk::Widget& over, const urnet::SidecarModelReview& review,
                     std::function<void(const std::string&)> confirm, std::function<void()> left)
    : LiveSheet(over, Shown(review.name), std::move(left)), confirm_(std::move(confirm)) {
  body_.SetUnder(0);
  column().append(body_);
  column().append(changed_);
  FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] { close(); });
  use_ = FootButtonOf(foot_, ButtonKind::Primary, "", [this] { confirm_(revision_); });
  SetFoot(foot_);
}

void PickSheet::Show(const urnet::SidecarModelReview& review, const std::string& task) {
  if (review.revision != shown_) {
    shown_ = review.revision;
    body_.Clear();
    const std::string facts = JoinFacts(
        {Shown(review.price), WithoutTier(review.tier_id, Shown(review.privacy))});
    if (!facts.empty()) body_.AddBlock(*MakeWords(facts));
    if (const auto pill = TierPill(review.tier_id)) body_.AddBlock(*MakePill(*pill));
    // what each company is told, in the words that this pick accepts
    for (const auto& member : ValuesOf(review.members)) {
      body_.AddBlock(*MakeWords(ModelMemberWords(member, true)));
    }
  }
  changed_.Show(
      review.changed ? T_("models_changed", "This model changed. Check it and choose again.") : "");
  revision_ = review.revision;
  use_->set_label(Format(T_("picker_use_for", "Use for {}"), ModelTaskWords(task)));
  WrapButton(*use_);
}

// ---- the page --------------------------------------------------------------------------------

PickerScreen::PickerScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("models_title", "Models"), std::move(link)),
      rows_(ListWindow::Newest::Top, T_("models_title", "Models")) {
  const Target target = TargetOf(route());
  use_ = target.use;
  acts_.pick = [this](const std::string& key, const std::string& revision) {
    Act([key, revision](const Controller& c) { c.pick(key, revision); });
  };
  acts_.toggleDetail = [this](const std::string& key) {
    Act([key](const Controller& c) { c.toggleDetail(key); });
  };
  acts_.openCombination = [this](const std::string& key) {
    method_ = false;
    Act([key](const Controller& c) { c.openCombination(key); });
  };
  acts_.download = [this](const std::string& key) {
    Act([key](const Controller& c) { c.download(key); });
  };
  acts_.fix = [this](const std::string& fix, const std::string& provider) {
    OpenFix(fix, provider);
  };
  acts_.openSession = [this](const std::string& offer) { OpenSession(offer); };
  // the list over all of a person's models has its settings; a program's and a caller's
  // choice are one pick
  if (use_ == urnet::SidecarModelUsePersonal) {
    SetBarAction(MakeIconButton("emblem-system-symbolic", T_("settings", "Settings"),
                                [this] { this->context().open(ModelSettingsRoute()); }));
  }
  MakeHead();
  MakeTail();
  MakeMethod();
  MakeCombination();

  rows_.failed = T_("models_unread", "The models couldn’t be read.");
  rows_.MakeCards([](Row&, const ModelRow&) {},
                  [](const ModelRow& row) { return Glib::ustring(ModelGroupWords(row.group)); });
  // a model has up to three rows on the card
  rows_.make = [] { return Gtk::make_managed<ModelCard>(); };
  rows_.draw = [this](Gtk::Widget& card, const ModelRow& row, const std::string&) {
    static_cast<ModelCard&>(card).Show(row, acts_, false,
                                       !openKey().empty() && openKey() == row.key);
  };
  rows_.SetHead(head_);
  rows_.SetTail(tail_);
  rows_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  SetBody(rows_);

  NoModelView::Acts ways;
  ways.download = [this](Row& row, const urnet::SidecarNoModelWay& way) {
    DrawDownload(row, way);
  };
  ways.plans = [this] { OpenFix(urnet::SidecarModelFixPlans); };
  // where a session runs is the person's own choice, and not a program's or a caller's
  if (use_ == urnet::SidecarModelUsePersonal)
    ways.computers = [this] { this->context().open({"T2"}); };
  noModel_ = Gtk::make_managed<NoModelView>(std::move(ways), true);
  column().AddCard(noModelFailed_);
  column().AddBlock(*noModel_);

  Open([target](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openModelPickerViewController(api, target.use, target.task, target.program,
                                                 target.version, target.pick);
  });
}

void PickerScreen::MakeHead() {
  head_.SetUnder(12);
  tasks_ = Gtk::make_managed<Filters>(T_("models_picks_title", "For each type of task"),
                                      [this](const std::string& task) {
                                        if (page_ && page_->task == task) {
                                          // one type always shows
                                          tasks_->Show(TaskOptions(), {task});
                                          return;
                                        }
                                        if (use_ == urnet::SidecarModelUsePersonal)
                                          prefs::Set<std::string>(kTaskPref, task);
                                        Act([task](const Controller& c) { c.setTask(task); });
                                      });
  tasks_->set_visible(false);
  head_.AddBlock(*tasks_);
  head_.AddCard(unreadable_);
  head_.AddCard(failed_);
  recommendedTitle_ = head_.AddTitle({});
  recommendedTitle_->set_visible(false);
  head_.AddCard(recommended_);
  baseline_ = head_.AddNote({});
  baseline_->set_visible(false);
  search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
    if (query == query_) return;
    query_ = query;
    Act([query](const Controller& c) { c.setQuery(query); });
  });
  search_->set_visible(false);
  head_.AddBlock(*search_);
  head_.AddCard(none_);
  head_.AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
}

// What stands under the list: why no model of this computer is in it, the web searches a run
// can use, what the list holds, and how its tags are made.
void PickerScreen::MakeTail() {
  tail_.AddCard(tiersOff_);
  localNone_ = tail_.AddNote({});
  tail_.AddCard(google_);
  tail_.AddCard(ownKey_);
  searchesTitle_ = tail_.AddTitle(T_("compute_service_web_search", "Web search"));
  tail_.AddCard(searches_);
  showAll_ = Gtk::make_managed<Row>(T_("bot_agents_show_all", "Show all"));
  options_.Add(*showAll_);
  methodRow_ = Gtk::make_managed<Row>(T_("picker_method", "How tags are made"));
  methodRow_->SetGo();
  methodRow_->OnPress([this] {
    method_ = true;
    DrawInner();
  });
  options_.Add(*methodRow_);
  tail_.AddCard(options_);
  tail_.set_visible(false);
}

void PickerScreen::MakeMethod() {
  methodPage_.SetUnder(0);
  methodPage_.AddBlock(*MakeWords(T_("picker_explanation",
                                     "N× compares finished work for the money and time spent "
                                     "with Opus 5.5 working alone. Projections use published "
                                     "results and release prices. Measurements use 8 tasks run "
                                     "3 times each. Lower prices can drive a high score, while "
                                     "slower runs lower it. Local models keep data on this "
                                     "device and charge no token fee. Their score counts "
                                     "electricity.")));
  methodPage_.AddCard(examples_);
  examples_.Show(ModelTasks(), [](Row& row, size_t index) {
    row.SetTitle(ModelTaskWords(ModelTasks()[index]));
    row.SetNote(ModelTaskExample(ModelTasks()[index]));
    row.SetNoteLines(-1);
  });
  sourcesTitle_ = methodPage_.AddTitle(T_("picker_sources", "Sources"));
  methodPage_.AddCard(sources_);
  inner().AddBlock(methodPage_);
}

void PickerScreen::MakeCombination() {
  combination_.SetUnder(0);
  combination_.AddCard(what_);
  combination_.AddNote(
      T_("picker_harness_note", "Smaller models get more structure. Stronger models get less."));
  usePick_ =
      MakeButton(ButtonKind::Primary, {"", [this] {
                                         Act([key = pickKey_, revision = pickRevision_](
                                                 const Controller& c) { c.pick(key, revision); });
                                       }});
  WrapButton(*usePick_);
  combination_.AddBlock(*usePick_);
  combination_.AddCard(file_);
  combination_.AddCard(cells_);
  combination_.AddCard(figures_);
  source_ = combination_.AddNote({});
  combination_.AddCard(seller_);
  alternatesTitle_ =
      combination_.AddTitle(T_("picker_alternates", "Other providers of this model"));
  combination_.AddCard(alternates_);
  auto* method = Gtk::make_managed<Row>(T_("picker_method", "How tags are made"));
  method->SetGo();
  method->OnPress([this] {
    method_ = true;
    DrawInner();
  });
  auto* last = Gtk::make_managed<Group>();
  last->Add(*method);
  combination_.AddCard(*last);
  inner().AddBlock(combination_);
}

void PickerScreen::Draw(const Snapshot* snapshot) {
  if (!snapshot) {
    page_.reset();
    for (Gtk::Widget* part : std::initializer_list<Gtk::Widget*>{tasks_, &tail_, search_}) {
      part->set_visible(false);
    }
    read_.Show(ReadViewFor<Snapshot>(
        nullptr, {T_("bot_run_models_empty", "No model can be chosen now"), T_("models_unread",
                                                                               "The models "
                                                                               "couldn’t be "
                                                                               "read.")}));
    CloseInner();
    DrawSheets();
    DrawNoModel(nullptr);
    return;
  }
  const std::string taskBefore = page_ ? page_->task : "";
  page_ = *snapshot;
  page_->rows.reset();
  page_->list.reset();
  // the list first: the head says how many of it there are
  rows_.Show(*snapshot);
  if (snapshot->list) page_->list = snapshot->list;
  DrawHead(*page_);
  DrawTail(*page_);
  DrawInner();
  DrawSheets();
  DrawNoModel(&*page_);
  // the run on T1 learns what the next session is for
  if (use_ == urnet::SidecarModelUsePersonal && !page_->task.empty() && page_->task != taskBefore &&
      link_->run) {
    link_->run->SetTask(page_->task);
  }
  Finish(*page_);
}

// Why there is no model to choose, and what gives one, with no empty list beside it.
void PickerScreen::DrawNoModel(const Snapshot* snapshot) {
  const bool none = snapshot && snapshot->no_model;
  noModelFailed_.Show(
      none ? ModelErrorWords(snapshot->error_act, snapshot->error_id) : std::string(),
      Action{T_("got_it", "Got it"), [this] { Act([](const Controller& c) { c.clearError(); }); }});
  noModel_->Show(none ? snapshot->no_model : std::nullopt);
  ShowBody(none ? nullptr : &rows_);
}

void PickerScreen::DrawDownload(Row& row, const urnet::SidecarNoModelWay& way) {
  // under way, or it failed: the row of its file says which
  const ModelRow* model = rows_.Find(way.model);
  const std::string state = model && model->on_device ? model->on_device->state : std::string();
  if (state == urnet::SidecarModelFileDownloading || state == urnet::SidecarModelFileRemoving ||
      state == urnet::SidecarModelFileFailed) {
    DrawModelFile(row, *model, acts_);
    return;
  }
  row.SetBusy(false);
  row.SetAction({way.started ? T_("models_pull_resume", "Resume download")
                             : T_("models_pull", "Download"),
                 [this, key = way.model] { acts_.download(key); }});
}

void PickerScreen::DrawHead(const Snapshot& snapshot) {
  const ReadView view =
      ReadViewFor(&snapshot, ReadWords{T_("bot_run_models_empty", "No model can be chosen now"),
                                       T_("models_unread",
                                          "The models couldn’t be "
                                          "read.")});
  // where nothing can be read there is nothing to choose with either
  const bool works = snapshot.read && snapshot.read->state != urnet::SidecarReadUnavailable;
  const bool content = view.body == ReadBody::Content;
  tasks_->set_visible(works);
  tasks_->Show(TaskOptions(), {snapshot.task});

  unreadable_.Show(snapshot.settings_unreadable ? T_("models_unreadable",
                                                     "These settings couldn’t be read, so no "
                                                     "model is allowed.")
                                                : "");
  failed_.Show(
      ModelErrorWords(snapshot.error_act, snapshot.error_id),
      Action{T_("got_it", "Got it"), [this] { Act([](const Controller& c) { c.clearError(); }); }});

  const auto& recommended = ValuesOf(snapshot.recommended);
  const bool shows = content && !recommended.empty();
  SetWords(*recommendedTitle_,
           Format(T_("picker_recommended", "Recommended for {}"), ModelTaskWords(snapshot.task)));
  recommendedTitle_->set_visible(shows);
  recommended_.Show(shows ? recommended : std::vector<ModelRow>{}, acts_, openKey());
  // what every tag of the list compares with
  SetWords(*baseline_, Shown(snapshot.baseline));
  baseline_->set_visible(shows && !snapshot.baseline.empty());

  const int64_t count = snapshot.list ? snapshot.list->total_count : 0;
  search_->set_visible(content && (count > kSmallCount || !query_.empty()));
  none_.Show(content && !snapshot.query.empty() && count == 0
                 ? T_("picker_none", "No matching models.")
                 : "");
  read_.Show(view);
}

void PickerScreen::DrawTail(const Snapshot& snapshot) {
  const bool content = snapshot.read && snapshot.read->state == urnet::SidecarReadContent;
  const bool works = snapshot.read && snapshot.read->state != urnet::SidecarReadUnavailable;
  tail_.set_visible(works);

  // why models are missing from the list, and the page that brings them back
  tiersOff_.Show(snapshot.tiers_off_count > 0 ? std::vector<std::string>{"off"}
                                              : std::vector<std::string>{},
                 [&](Row& row, size_t) {
                   row.SetTitle(TiersOffWords(snapshot.tiers_off_count));
                   row.SetGo();
                   row.OnPress([this] { OpenTiers(); });
                 });
  const std::string none =
      content && query_.empty() ? ModelLocalNoneWords(snapshot.local_none_id) : std::string();
  SetWords(*localNone_, none);
  localNone_->set_visible(!none.empty());

  google_.Show(content && snapshot.can_connect_google ? std::vector<std::string>{"google"}
                                                      : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("google_plan_title", "Google AI"));
                 row.SetAction({T_("plans_connect", "Connect"),
                                [this] { OpenFix(urnet::SidecarModelFixGoogle); }});
               });
  // a person's own way to pay for a model, so not in a program's list
  ownKey_.Show(content && use_ == urnet::SidecarModelUsePersonal ? std::vector<std::string>{"key"}
                                                                : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("provider_keys_add", "Add a provider key"));
                 row.SetGo();
                 row.OnPress([this] { context().open(ProviderKeyRoute({})); });
               });

  const auto& searches = ValuesOf(snapshot.search);
  const bool searched = content && !searches.empty();
  searchesTitle_->set_visible(searched);
  searches_.Show(
      searched ? KeysOf(searches, [](const auto& row) { return row.key; })
               : std::vector<std::string>{},
      [&](Row& row, size_t index) {
        const auto& search = searches[index];
        row.SetTitle(Shown(search.provider_name));
        SetTier(row, search.tier_id);
        row.ShowWhole();
        // who sees the search, whole
        row.SetNote(Shown(search.disclosure));
        row.SetNoteLines(-1);
        char* end = nullptr;
        const double usd = g_ascii_strtod(search.usd_per_search.c_str(), &end);
        const bool priced = end != search.usd_per_search.c_str() && *end == '\0';
        row.SetValue(priced ? MoneyText(std::llround(usd * 1e9), Money::Exact) : std::string());
      });

  showAll_->set_visible(content && (snapshot.show_all || snapshot.hidden_count > 0));
  showAll_->SetNote(snapshot.show_all || snapshot.hidden_count == 0
                        ? std::string()
                        : Format(TN_("picker_hidden", "{} more model", "{} more models",
                                     static_cast<unsigned long>(snapshot.hidden_count)),
                                 CountText(snapshot.hidden_count)));
  showAll_->SetSwitch(snapshot.show_all,
                      [this](bool on) { Act([on](const Controller& c) { c.setShowAll(on); }); });
}

// What stands beside the list, or over it.
void PickerScreen::DrawInner() {
  const auto* open =
      page_ && page_->combination && page_->combination->row ? &*page_->combination : nullptr;
  methodPage_.set_visible(method_);
  combination_.set_visible(!method_ && open);
  if (method_ && page_) {
    DrawMethod(*page_);
    OpenInner(kMethodKey, T_("picker_method", "How tags are made"), [this] {
      method_ = false;
      DrawInner();
    });
  } else if (open) {
    DrawCombination(*page_);
    OpenInner(open->row->key, Shown(open->row->name),
              [this] { Act([](const Controller& c) { c.closeCombination(); }); });
  } else {
    CloseInner();
  }
}

// T47: what a number means, the types of task, and the results it comes from.
void PickerScreen::DrawMethod(const Snapshot& snapshot) {
  const auto& sources = ValuesOf(snapshot.sources);
  sourcesTitle_->set_visible(!sources.empty());
  sources_.Show(
      KeysOf(sources, [](const auto& row) { return row.source + " " + row.price_date; }),
      [&](Row& row, size_t index) {
        const auto& source = sources[index];
        row.ShowWhole();
        row.SetNoteLines(-1);
        row.SetTitle(source.price_date.empty() ? Shown(source.source) : DayOf(source.price_date));
        row.SetNote(source.price_date.empty() ? std::string() : Shown(source.source));
        // an address of ur.io opens; any other is only shown
        if (source.opens) {
          row.SetGo();
          row.OnPress([address = source.source] { ext_launch::OpenUri(address); });
        } else {
          row.SetValue("");
          row.OnPress({});
        }
      });
}

// T48: what it is, how it does for each type of task, and what it costs against the
// reference.
void PickerScreen::DrawCombination(const Snapshot& snapshot) {
  const auto& open = *snapshot.combination;
  const ModelRow& model = *open.row;
  const auto& members = ValuesOf(open.members);
  std::vector<std::string> keys = {"price"};
  for (size_t i = 0; i < members.size(); ++i) keys.push_back("member" + std::to_string(i));
  what_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (index == 0) {
      row.SetTitle(ModelPriceWords(model));
      SetTier(row, model.tier_id);
      row.SetNote(JoinFacts({WithoutTier(model.tier_id, Shown(model.privacy)),
                             Shown(model.holder), Shown(model.reason),
                             JoinFacts(ShownNames(model.efforts))}));
      return;
    }
    // the name that `ur` and a harness's settings take, to copy
    const auto& member = members[index - 1];
    row.SetTitle(Shown(member.name));
    SetTier(row, member.tier_id);
    row.SetNote(LinesOf({Shown(member.full_name), ModelMemberWords(member, false)}));
    if (member.full_name.empty()) {
      row.SetValue("");
    } else {
      row.SetAction(
          {T_("copy", "Copy"), [this, name = member.full_name] { CopyText(*this, name); }});
    }
  });

  pickKey_ = model.key;
  pickRevision_ = model.revision;
  usePick_->set_visible(model.can_pick && !model.picked);
  usePick_->set_label(Format(T_("picker_use_for", "Use for {}"), ModelTaskWords(snapshot.task)));
  WrapButton(*usePick_);

  file_.Show(
      model.on_device ? std::vector<std::string>{"file"} : std::vector<std::string>{},
      [&](Row& row, size_t) {
        if (model.on_device->state != urnet::SidecarModelFileWhole) {
          DrawModelFile(row, model, acts_);
          return;
        }
        row.SetBusy(false);
        row.SetTitle(T_("models_downloaded_computer", "On this computer"));
        row.SetNote(ModelFileWords(*model.on_device));
        row.SetNoteLines(-1);
        row.SetAction({T_("remove", "Remove"),
                       [this, key = model.key, name = Shown(model.name)] {
                         Confirm(*this,
                                 {Format(T_("models_remove_title", "Remove {}?"), InSentence(name)),
                                  T_("models_remove_line_computer",
                                     "Its files leave this computer. You can download it "
                                     "again."),
                                  T_("remove", "Remove"), true},
                                 [this, key, alive = alive()] {
                                   if (alive.expired()) return;
                                   Act([key](const Controller& c) { c.remove(key); });
                                 });
                       },
                       true});
      });

  const auto& cells = ValuesOf(open.cells);
  cells_.Show(KeysOf(cells, [](const auto& cell) { return cell.task; }), [&](Row& row,
                                                                             size_t index) {
    const auto& cell = cells[index];
    row.SetTitle(ModelTaskWords(cell.task));
    // this device's own model beside it
    row.SetNote(cell.own_tag ? JoinFacts({Shown(cell.own_name), T_("picker_free", "Local · free"),
                                          ModelTagWords(cell.own_tag)})
                             : std::string());
    row.SetNoteLines(-1);
    const bool reading = !cell.absent && !cell.tag && cell.state != urnet::SidecarReadFailed;
    row.SetValue(cell.absent ? std::string(T_("picker_cant", "Can’t do this"))
                 : cell.tag  ? ModelTagWords(cell.tag)
                 : reading   ? std::string()
                             : std::string("—"));
    row.SetBusy(reading);
  });

  std::vector<std::string> figures;
  if (open.figures) {
    figures.push_back("own");
    if (open.reference) figures.push_back("reference");
    if (model.tag && !model.tag->measured.empty()) figures.push_back("measured");
  }
  figures_.Show(figures, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (figures[index] == "measured") {
      row.SetTitle(Format(T_("picker_rounds", "Measured {} · 8 tasks, 3 rounds each"),
                          DayOf(model.tag->measured)));
      row.SetNote("");
      return;
    }
    const bool own = figures[index] == "own";
    row.SetTitle(own ? Shown(model.name) : Shown(snapshot.baseline));
    row.SetNote(ModelFiguresWords(own ? *open.figures : *open.reference));
  });
  const std::string source =
      open.figures ? JoinFacts({DayOf(open.price_date), Shown(open.source)}) : std::string();
  SetWords(*source_, source);
  source_->set_visible(!source.empty());

  // only a real offer's price stands here: without one there is no row at all
  seller_.Show(model.seller_eligible && model.sellers ? std::vector<std::string>{"seller"}
                                                      : std::vector<std::string>{},
               [&](Row& row, size_t) {
                 row.SetTitle(T_("models_any_seller", "Any verified seller"));
                 row.SetNote(ModelSellersWords(*model.sellers));
                 row.SetNoteLines(-1);
                 row.SetSwitch(model.any_seller, [this, key = model.key](bool on) {
                   Act([key, on](const Controller& c) { c.setAnySeller(key, on); });
                 });
               });

  const auto& others = ValuesOf(open.alternates);
  alternatesTitle_->set_visible(!others.empty());
  alternates_.Show(
      KeysOf(others, [](const auto& row) { return row.key; }), [&](Row& row, size_t index) {
        const auto& other = others[index];
        row.ShowWhole();
        row.SetNoteLines(-1);
        row.SetTitle(Shown(other.provider_name.empty() ? other.name : other.provider_name));
        SetTier(row, other.tier_id);
        row.SetNote(ModelLines(other.full_names,
                               {JoinFacts({Shown(other.price), Shown(other.disclosure)})}));
        row.SetSwitch(other.on, [this, key = other.key](bool on) {
          Act([key, on](const Controller& c) { c.setAlternate(key, on); });
        });
      });
}

void PickerScreen::DrawSheets() {
  const auto* review = page_ && page_->confirm ? &*page_->confirm : nullptr;
  Keep(
      pick_, review != nullptr,
      [&] {
        return std::make_unique<PickSheet>(
            *this, *review,
            [this](const std::string& revision) {
              Act([revision](const Controller& c) { c.confirmPick(revision); });
            },
            [this] { Act([](const Controller& c) { c.cancelPick(); }); });
      },
      [&](PickSheet& sheet) { sheet.Show(*review, page_->task); });
}

void PickerScreen::Finish(const Snapshot& snapshot) {
  if (done_ || (!snapshot.saved && snapshot.chosen.empty())) return;
  if (use_ == urnet::SidecarModelUsePersonal) return;
  done_ = true;
  // the page that asked may go with this one
  const auto takes = std::exchange(link_->takesModel, {});
  if (takes) takes(snapshot.chosen);
  Glib::signal_idle().connect_once([this, alive = alive()] {
    if (!alive.expired()) context().back();
  });
}

void PickerScreen::OpenTiers() {
  const auto drop = [this, alive = alive()] {
    // it calls this from within itself
    Glib::signal_idle().connect_once([this, alive] {
      if (!alive.expired()) tiers_.reset();
    });
  };
  tiers_ = std::make_unique<TiersTask>(*this, context().host, false, drop, drop);
}

void PickerScreen::OpenFix(const std::string& fix, const std::string& provider) {
  if (fix == urnet::SidecarModelFixProviders) context().open(ProvidersRoute());
  if (fix == urnet::SidecarModelFixPlans) context().open(PersonalPlansRoute());
  if (fix == urnet::SidecarModelFixGoogle) context().open(PersonalPlansRoute("google"));
  if (fix == urnet::SidecarModelFixKey) context().open(ProviderKeyRoute(provider));
}

void PickerScreen::OpenSession(const std::string& offer) {
  session_ = std::make_unique<AttachedTask>(*this, context(), offer, [this, alive = alive()] {
    // it calls this from within itself
    Glib::signal_idle().connect_once([this, alive] {
      if (!alive.expired()) session_.reset();
    });
  });
}

#ifdef UR_DEVELOPER_SHELL
void PickerScreen::ShowMethod(const Snapshot& sample) {
  method_ = true;
  ShowSample(sample);
}
#endif

}  // namespace urnw::sidecar::bot
