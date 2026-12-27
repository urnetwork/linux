// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramsScreen.hpp"

#include <mutex>
#include <set>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarProgramsViewController;
using ProgramController = urnet::SidecarProgramViewController;
using GoAppsController = urnet::SidecarGoAppsViewController;

// A card of a program's own rows.
class ProgramCard : public KeyedGroup {
 public:
  explicit ProgramCard(std::shared_ptr<const ProgramRowActs> acts) : acts_(std::move(acts)) {}

 protected:
  Row* MakeRow() override { return Gtk::make_managed<ProgramRow>(acts_); }

 private:
  const std::shared_ptr<const ProgramRowActs> acts_;
};

std::string KindWords(const std::string& kind) {
  if (kind == urnet::SidecarProgramKindPrompt) return T_("programs_prompt", "From a session");
  if (kind == urnet::SidecarProgramKindTemplate) return T_("templates", "Templates");
  if (kind == urnet::SidecarProgramKindImport) return T_("programs_imported", "Imported");
  return T_("programs_derived", "From another program");
}

std::string PlaceKindWords(const std::string& kind) {
  urnet::SidecarProgramPlace place;
  place.kind = kind;
  return ProgramPlaceWords(place);
}

}  // namespace

// The program whose page is open, for the worker that opens its controller.
struct ProgramsScreen::Told {
  std::mutex lock;
  std::string program;
};

ProgramsScreen::ProgramsScreen(const ScreenContext& context, BotLinkPtr link)
    : GoAppHost(context, T_("bot_programs_title", "Programs"), std::move(link)),
      told_(std::make_shared<Told>()),
      sections_([this] { return Gtk::make_managed<ProgramCard>(acts_); }),
      rows_(ListWindow::Newest::Top, T_("bot_programs_title", "Programs")),
      goApps_({[this](std::function<void(const GoAppsController&)> act) {
                 AskGoApps(std::move(act));
               },
               [this](const std::string& key) { OpenGoAppOf(key); }},
              true),
      goAppsLink_([this] { this->context().open(GoAppsRoute()); }),
      newGoApp_(*this, {[this](const std::string& name) {
                          AskGoApps([name](const GoAppsController& c) { c.makeGoApp(name); });
                        },
                        [this] {
                          AskGoApps([](const GoAppsController& c) { c.dismissMake(); });
                        },
                        [this](const std::string& key) { OpenGoAppOf(key); }}),
      page_(inner(), {*this, context, link_,
                      [this](std::function<void(const ProgramController&)> act) {
                        if (program_) program_->Act(std::move(act));
                      },
                      [this](bool on) {
                        if (!memory_) return;
                        memory_->Act([on](const urnet::SidecarMemoryViewController& c) {
                          c.setEnabled(on);
                        });
                      },
                      [this] { DrawParts(); }}),
      opener_(*this, context, link_) {
  acts_->open = [this](const std::string& program) { OpenProgram(program); };
  acts_->plan = [this](const std::string& program, const std::string& run) {
    this->context().open(ProgramPlanRoute(program, run));
  };
  acts_->run = [this](const std::string& run, const std::string& name) {
    if (!run.empty()) opener_.Open(run, name);
  };
  acts_->favorite = [this](const std::string& program, bool on) {
    Act([program, on](const Controller& c) { c.setFavorite(program, on); });
  };
  acts_->exportFile = [this](const std::string& program) {
    this->context().open(ProgramExportRoute(program));
  };
  acts_->share = [this](const std::string& program) {
    this->context().open(ProgramShareRoute(program));
  };
  acts_->schedule = [this](const std::string& program) {
    this->context().open(ProgramScheduleRoute(program));
  };
  acts_->stop = [this](const std::string& program, const std::string& name) {
    AskStop(program, name);
  };

  search_ =
      MakeSearch(T_("programs_search", "Search programs"), [this](const std::string& query) {
        Act([query](const Controller& c) { c.setSearch(query); });
      });
  head_.AddBlock(*search_);
  // one of each kind at a time, as the controller filters
  filters_ = Gtk::make_managed<Filters>(
      T_("bot_programs_title", "Programs"), [this](const std::string& id) {
        if (!shown_) return;
        std::string activity = shown_->activity_group;
        std::string kind = shown_->kind;
        std::string place = shown_->place;
        std::string& one = id[0] == 'a' ? activity : id[0] == 'k' ? kind : place;
        one = one == id.substr(2) ? std::string() : id.substr(2);
        Act([activity, kind, place](const Controller& c) { c.setFilter(activity, kind, place); });
      });
  head_.AddBlock(*filters_);
  head_.AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  partial_ = head_.AddNote(
      T_("programs_partial", "Some details of your programs couldn't be read."));
  head_.AddCard(none_);
  head_.set_margin(0);
  head_.SetUnder(0);
  column().AddBlock(head_);
  column().AddBlock(sections_);
  externalTitle_ = column().AddTitle(T_("programs_external", "External agents"));
  column().AddCard(external_);
  column().AddTitle(static_cast<Gtk::Widget&>(goApps_));

  rows_.failed = T_("programs_failed", "Couldn't load your programs.");
  rows_.MakeCards([](Row&, const RowT&) {},
                  [](const RowT& row) { return Glib::ustring(ProgramGroupWords(row.group)); });
  rows_.make = [this] {
    auto* card = Gtk::make_managed<Group>();
    card->Add(*Gtk::make_managed<ProgramRow>(acts_));
    return card;
  };
  rows_.draw = [this](Gtk::Widget& card, const RowT& value, const std::string&) {
    auto& row = static_cast<ProgramRow&>(*card.get_first_child());
    row.Show(value);
    row.SetSelected(!OpenedKey().empty() && OpenedKey() == value.key);
  };
  rows_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  rows_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  rows_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openProgramsViewController(api);
  });
  program_ = &Hold<ProgramController, urnet::SidecarProgramSnapshot>(
      [told = told_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        std::string program;
        {
          std::scoped_lock lock(told->lock);
          program = told->program;
        }
        return program.empty() ? ProgramController()
                               : sidecar.openProgramViewController(api, program);
      },
      [this](const urnet::SidecarProgramSnapshot* snapshot) {
        if (!page_.program().empty()) page_.Draw(snapshot);
      });
  // read only for a program that is open
  memory_ = &Hold<urnet::SidecarMemoryViewController, urnet::SidecarMemorySnapshot>(
      [told = told_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        std::scoped_lock lock(told->lock);
        return told->program.empty() ? urnet::SidecarMemoryViewController()
                                     : sidecar.openMemoryViewController(api);
      },
      [this](const urnet::SidecarMemorySnapshot* snapshot) {
        if (!page_.program().empty()) page_.DrawMemory(snapshot);
      });
  goAppsHeld_ = &Hold<GoAppsController, urnet::SidecarGoAppsSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openGoAppsViewController(api);
      },
      [this](const urnet::SidecarGoAppsSnapshot* snapshot) { DrawGoApps(snapshot); });
  HoldGoApp();
  DrawParts();
  if (route().screen == "T14") OpenProgram(route().argument);
  if (route().screen == "T76") OpenGoAppOf(route().argument);
}

// ---- one program -----------------------------------------------------------------------

void ProgramsScreen::OpenProgram(const std::string& program) {
  if (program.empty() || program == page_.program()) return;
  LeaveGoApp();
  const RowT* row = held_.Find(program);
  page_.Enter(program, row ? row->name : std::string());
  {
    std::scoped_lock lock(told_->lock);
    told_->program = program;
  }
  const Attached& attached = context().host.attached();
  if (attached.sidecar) {
    program_->Open([attached, program] {
      return attached.sidecar->openProgramViewController(*attached.api, program);
    });
    memory_->Open([attached] { return attached.sidecar->openMemoryViewController(*attached.api); });
  }
  DrawParts();
}

void ProgramsScreen::LeaveProgram() {
  if (page_.program().empty()) return;
  {
    std::scoped_lock lock(told_->lock);
    told_->program.clear();
  }
  if (program_) program_->Close();
  if (memory_) memory_->Close();
  page_.Leave();
}

// The one or the other stands in the pane beside the list.
void ProgramsScreen::OpenGoAppOf(const std::string& key) {
  LeaveProgram();
  OpenGoApp(key, goApps_.NameOf(key));
}

void ProgramsScreen::DrawParts() {
  if (isGoAppOpen()) {
    DrawGoAppParts(parts_);
    return;
  }
  const bool open = !page_.program().empty();
  if (open) {
    OpenInner(page_.program(), page_.title(), [this] {
      LeaveProgram();
      CloseInner();
    });
  }
  const bool makes = goApps_.shown() && goApps_.shown()->can_make;
  const std::string parts = open    ? "program " + page_.menuKey()
                            : makes ? std::string("list, and a new Go app")
                                    : std::string("list");
  if (std::exchange(parts_, parts) != parts) {
    if (open) {
      SetBarAction(nullptr);
      SetMenu(page_.menu());
    } else {
      SetBarAction(MakeIconButton("list-add-symbolic",
                                  T_("programs_new_template", "New from template"),
                                  [this] { context().open(TemplatesRoute()); }));
      std::vector<Action> menu;
      if (makes) menu.push_back({T_("go_app_new", "New Go app"), [this] { newGoApp_.Open(); }});
      menu.push_back({T_("programs_import_file", "Import from a file"),
                      [this] { context().open(ProgramImportRoute()); }});
      menu.push_back({T_("skills_featured", "Featured skills"),
                      [this] { context().open(SkillsRoute()); }});
      menu.push_back({T_("skills_link", "Import from a link"),
                      [this] { context().open(SkillLinkRoute()); }});
      SetMenu(menu);
    }
  }
  ShowFoot(open ? page_.foot() : std::vector<FootButton>{});
}

// The row whose page is open says so, and with none open the list has its bar again.
void ProgramsScreen::OnInner() {
  DrawRows();
  goApps_.SetOpen(goApp().key());
  if (page_.program().empty() && !isGoAppOpen()) DrawParts();
}

// ---- the list --------------------------------------------------------------------------

void ProgramsScreen::Draw(const urnet::SidecarProgramsSnapshot* snapshot) {
  shown_ = snapshot ? std::optional<urnet::SidecarProgramsSnapshot>(*snapshot) : std::nullopt;
  if (snapshot) {
    // each view holds its own rows, and has every edit of them
    held_.Show(snapshot->list, snapshot->rows);
    rows_.Show(*snapshot);
    shown_->rows.reset();
    if (!large_ && snapshot->size == urnet::SidecarSizeLarge) {
      large_ = true;
      column().Clear();
      head_.set_margin_start(16);
      head_.set_margin_end(16);
      head_.set_margin_top(16);
      head_.SetUnder(kGapBlock);
      externalTitle_ = head_.AddTitle(T_("programs_external", "External agents"));
      head_.AddCard(external_);
      head_.AddCard(goAppsLink_);
      rows_.SetHead(head_);
      SetBody(rows_);
    }
  }
  DrawHead();
  DrawRows();
  DrawExternal();
}

void ProgramsScreen::DrawHead() {
  const auto* shown = shown_ ? &*shown_ : nullptr;
  const bool content = shown && shown->read && shown->read->state == urnet::SidecarReadContent;
  const bool searches = shown && shown->can_search;
  search_->set_visible(searches);
  filters_->set_visible(searches);
  if (searches) DrawFilters();
  const std::string failed = T_("programs_failed", "Couldn't load your programs.");
  read_.Show(ReadViewFor(shown, ReadWords{T_("programs_empty", "No programs yet"), failed}),
             Action{T_("programs_new_template", "New from template"),
                    [this] { context().open(TemplatesRoute()); }});
  partial_->set_visible(content && (shown->partial || shown->status_failed));
  none_.Show(content && shown->found == 0 && shown->count > 0
                 ? shown->search.empty()
                       ? std::string(T_("bot_agents_no_match", "Nothing here matches."))
                       : Format(T_("programs_none_found", "No programs match “{}”."),
                                Within(shown->search))
                 : std::string());
  // over nothing else to see it takes no room
  head_.set_visible(searches || read_.get_visible() || partial_->get_visible() ||
                    none_.get_visible() || large_);
}

void ProgramsScreen::DrawFilters() {
  std::vector<Option> options;
  for (const auto& group : ValuesOf(shown_->groups)) {
    options.push_back(
        {"a:" + group.id, ProgramGroupWords(group.id) + " " + CountText(group.count)});
  }
  for (const char* kind : {urnet::SidecarProgramKindPrompt, urnet::SidecarProgramKindTemplate,
                           urnet::SidecarProgramKindImport, urnet::SidecarProgramKindDerived}) {
    options.push_back({std::string("k:") + kind, KindWords(kind)});
  }
  for (const char* place : {urnet::SidecarProgramPlaceThisDevice, urnet::SidecarProgramPlaceDevice,
                            urnet::SidecarProgramPlaceEnclave}) {
    options.push_back({std::string("p:") + place, PlaceKindWords(place)});
  }
  filters_->Show(options, {"a:" + shown_->activity_group, "k:" + shown_->kind,
                           "p:" + shown_->place});
}

void ProgramsScreen::DrawRows() {
  if (large_) {
    rows_.RedrawRows();
    return;
  }
  static const urnet::SidecarProgramsSnapshot kNone;
  std::vector<RowSections::Section> sections;
  for (const auto& group : ValuesOf((shown_ ? *shown_ : kNone).groups)) {
    RowSections::Section section{group.id, ProgramGroupWords(group.id), group.urgent, {}};
    for (const RowT& row : held_.rows()) {
      if (row.group == group.id) section.keys.push_back(row.key);
    }
    sections.push_back(std::move(section));
  }
  sections_.Show(std::move(sections), OpenedKey(), [this](Row& row, const std::string& key) {
    if (const RowT* value = held_.Find(key)) static_cast<ProgramRow&>(row).Show(*value);
  });
}

// Agents of no program, seen on one of the person's devices. A row opens the agent's card.
void ProgramsScreen::DrawExternal() {
  static const std::vector<urnet::SidecarProgramExternal> kNone;
  const auto& agents = shown_ ? ValuesOf(shown_->external) : kNone;
  std::vector<std::string> keys;
  for (const auto& agent : agents) keys.push_back(agent.name);
  externalTitle_->set_visible(!keys.empty());
  external_.Show(keys, [&](Row& row, size_t index) {
    const auto& agent = agents[index];
    row.SetTitle(Shown(agent.name));
    row.SetNote(JoinFacts({Shown(agent.harness), Shown(agent.model),
                           agent.place ? ProgramPlaceWords(*agent.place) : std::string()}));
    if (agent.running) {
      row.SetStatus(Dot::Working, T_("program_status_working", "Working"));
    } else {
      row.SetGo();
    }
    row.OnPress([this, name = agent.name] { context().open(AgentRoute(name)); });
  });
}

void ProgramsScreen::DrawGoApps(const urnet::SidecarGoAppsSnapshot* snapshot) {
  goApps_.Show(snapshot, goApp().key());
  goAppsLink_.Show(goApps_.shown());
  if (snapshot) newGoApp_.Show(snapshot->make);
  DrawParts();
}

void ProgramsScreen::AskGoApps(std::function<void(const GoAppsController&)> act) {
  if (goAppsHeld_) goAppsHeld_->Act(std::move(act));
}

void ProgramsScreen::AskStop(const std::string& program, const std::string& name) {
  Confirm(*this,
          {Format(T_("programs_stop_title", "Stop {}?"), Within(name)),
           T_("programs_stop_local", "Stop only the agents running on this device."),
           T_("bot_run_stop", "Stop"), true},
          [this, program, alive = alive()] {
            if (alive.expired()) return;
            Act([program](const Controller& c) { c.stopProgram(program); });
          });
}

#ifdef UR_DEVELOPER_SHELL
void ProgramsScreen::ShowSample(const urnet::SidecarProgramsSnapshot& list,
                                const std::optional<urnet::SidecarProgramSnapshot>& program) {
  GoAppHost::ShowSample(list);
  if (!program) return;
  page_.Enter(program->program_id, {});
  urnet::SidecarMemorySnapshot memory;
  memory.read = SampleRead<urnet::SidecarReadState>("content");
  memory.enabled = memory.can_act = true;
  page_.DrawMemory(&memory);
  if (program->sheet.empty()) {
    page_.Draw(&*program);
    return;
  }
  urnet::SidecarProgramSnapshot under = *program;
  under.sheet.clear();
  page_.Draw(&under);
  // over a window that is there
  signal_map().connect([this, sample = *program] {
    Glib::signal_idle().connect_once([this, sample, alive = alive()]() mutable {
      if (alive.expired()) return;
      sample.runs_list.reset();
      page_.Draw(&sample);
    });
  });
}

void ProgramsScreen::ShowGoApps(const urnet::SidecarGoAppsSnapshot& list,
                                const std::optional<urnet::SidecarGoAppSnapshot>& app,
                                const std::optional<urnet::SidecarGoAppLogSnapshot>& log) {
  DrawGoApps(&list);
  if (!app) return;
  if (!isGoAppOpen()) OpenGoAppOf(app->key);
  goApp().Draw(&*app);
  if (log) goApp().DrawLog(&*log);
}
#endif

}  // namespace urnw::sidecar::bot
