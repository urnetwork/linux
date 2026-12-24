// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppBuildScreen.hpp"

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarGoAppViewController;

void SetNote(Gtk::Label& note, const std::string& text) {
  SetWords(note, text);
  note.set_visible(!text.empty());
}

// "main.go:14", "" for an error of no file.
std::string PlaceOf(const std::string& path, int64_t line) {
  if (path.empty() || line == 0) return Shown(path);
  return Shown(path) + ":" + std::to_string(line);
}

std::string FileWords(const std::string& path) {
  return path.empty() ? std::string(T_("go_app_errors_no_file", "No file")) : Shown(path);
}

}  // namespace

GoAppBuildScreen::GoAppBuildScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("go_app_build", "Build"), std::move(link)),
      act_([this](std::function<void(const Controller&)> act) { Act(std::move(act)); }),
      sections_([] { return Gtk::make_managed<KeyedGroup>(); }),
      sheets_(*this, {act_, [this] { this->context().open(Route{"ST7"}); }}) {
  content_.set_margin(0);
  content_.SetUnder(0);
  content_.AddBlock(problem_);

  cannotBuild_ = content_.AddNote({});

  // what it does now, or for want of what the last one ended
  building_.AddBlock(build_);
  content_.AddCard(building_);
  toolsFirst_ = content_.AddNote({});
  ended_ = MakeWords({}, "ur-sc-error", true);
  content_.AddBlock(*ended_);
  endedWhy_ = content_.AddNote({});
  endedWhy_->set_selectable(true);
  endedWhy_->set_focusable(false);
  content_.AddCard(modules_);

  faultsTitle_ = content_.AddTitle(T_("go_app_errors", "Errors"));
  search_ = MakeSearch(T_("go_app_errors_search", "Search errors"),
                       [this](const std::string& query) {
                         if (!shown_ || !shown_->faults) return;
                         Act([query, path = shown_->faults->path,
                              filtered = shown_->faults->filtered](const Controller& c) {
                           c.findFaults(query, path, filtered);
                         });
                       });
  content_.AddBlock(*search_);
  // one file at a time, with how many errors each has
  files_ = Gtk::make_managed<Filters>(
      T_("go_app_errors", "Errors"), [this](const std::string& path) {
        if (!shown_ || !shown_->faults) return;
        const auto& faults = *shown_->faults;
        const bool on = !(faults.filtered && faults.path == path);
        Act([search = faults.search, path, on](const Controller& c) {
          c.findFaults(search, path, on);
        });
      });
  content_.AddBlock(*files_);
  noneFound_ = content_.AddNote({});
  content_.AddCard(faults_);
  content_.AddBlock(sections_);
  content_.AddCard(more_);
  fileKept_ = content_.AddNote(
      T_("go_app_file_kept", "The file you built before is still here."));

  fileTitle_ = content_.AddTitle(T_("go_app_last_build", "Last build"));
  content_.AddCard(file_);
  moved_ = content_.AddNote(
      T_("go_app_source_moved", "The source has changed since this was built."));
  olderGo_ = content_.AddNote(
      T_("go_app_older_go", "This app builds with a newer Go version now."));
  content_.AddBlock(hole_);

  content_.AddTitle(T_("bot_thr_files", "Files"));
  folder_ = MakeWords({}, "ur-sc-code", true);
  // a path reads from the left in every language
  folder_->set_direction(Gtk::TextDirection::LTR);
  folder_->set_margin_start(kColumnEdge);
  folder_->set_margin_end(kColumnEdge);
  content_.AddBlock(*folder_);
  content_.AddCard(noSource_);
  content_.AddCard(sources_);
  moreFiles_ = content_.AddNote({});

  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);

  Open([key = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openGoAppViewController(api, key);
  });
}

void GoAppBuildScreen::Draw(const urnet::SidecarGoAppSnapshot* snapshot) {
  const bool built = shown_ && shown_->build && !shown_->build->phase_id.empty();
  shown_ = snapshot ? std::optional<urnet::SidecarGoAppSnapshot>(*snapshot) : std::nullopt;
  if (shown_ && shown_->faults) {
    held_.Show(shown_->faults->list, shown_->faults->rows);
    shown_->faults->rows.reset();
  } else {
    held_.Clear();
  }
  const std::string none = T_("go_app_not_found",
                              "There is no Go app here. A Go app is a folder with a go.mod file.");
  read_.Show(ReadViewFor(
      snapshot, GoAppReadWords(shown_ ? shown_->read : std::nullopt, none,
                               T_("go_apps_failed", "The Go apps couldn’t be read."), none)));
  const bool content = shown_ && shown_->read && shown_->read->state == urnet::SidecarReadContent;
  if (content) {
    SetTitle(shown_->name.empty() ? std::string(T_("go_app_build", "Build"))
                                  : Shown(shown_->name));
    problem_.Show(GoAppProblemWords(*shown_));
    DrawBuild();
    DrawFaults();
    DrawFile();
    DrawSources();
    sheets_.Show(*shown_);
    // how a build ended is news to who waits for it, by ear too
    if (built && shown_->build && shown_->build->phase_id.empty()) {
      const int64_t count = shown_->faults ? shown_->faults->count : 0;
      Announce(*this, count != 0 ? Counted(T_("go_app_errors", "Errors"), count)
                      : ended_->get_visible() ? ended_->get_text().raw()
                                              : std::string(T_("go_app_last_build", "Last build")));
    }
  } else {
    sheets_.Clear();
  }
  DrawParts();
}

// The row whose place is open says so.
void GoAppBuildScreen::OnInner() {
  if (!shown_) return;
  DrawFaults();
  DrawSources();
}

void GoAppBuildScreen::DrawBuild() {
  const urnet::SidecarGoAppBuild build = shown_->build.value_or(urnet::SidecarGoAppBuild{});
  SetNote(*cannotBuild_, GoAppCannotBuildWords(build));
  build_.Show(build);
  building_.set_visible(!build.phase_id.empty());
  const bool ended = build.phase_id.empty();
  SetNote(*toolsFirst_,
          ended && build.tools_byte_count != 0
              ? Format(T_("go_app_tools_first",
                          "The first build here downloads the build tools once: {}."),
                       StoredSize(build.tools_byte_count))
              : std::string());
  const auto& modules = ValuesOf(build.missing_modules);
  const bool misses = ended && !modules.empty();
  const bool failed = ended && !misses && !build.error_text.empty();
  SetNote(*ended_, misses ? T_("go_app_modules_missing",
                               "These modules aren’t kept on this device and couldn’t be fetched.")
                   : failed ? T_("go_app_build_failed", "The build didn’t finish.")
                            : "");
  SetNote(*endedWhy_, failed ? Shown(build.error_text) : std::string());
  modules_.Show(misses ? modules : std::vector<std::string>{}, [&](Row& row, size_t index) {
    row.SetExact(Shown(modules[index]));
  });
}

// ---- its errors ----------------------------------------------------------------------

// By file where there are many. While the next build runs, nothing is known to be wrong.
void GoAppBuildScreen::DrawFaults() {
  static const urnet::SidecarGoAppFaults kNone;
  const bool builds = !shown_ || !shown_->build || !shown_->build->phase_id.empty();
  const auto& faults = !builds && shown_->faults ? *shown_->faults : kNone;
  const bool any = faults.count != 0;
  faultsTitle_->set_visible(any);
  if (any) faultsTitle_->set_text(Counted(T_("go_app_errors", "Errors"), faults.count));
  search_->set_visible(any && faults.can_search);
  files_->set_visible(any && faults.can_search);
  const auto& groups = ValuesOf(faults.groups);
  if (any && faults.can_search) {
    std::vector<Option> options;
    for (const auto& group : groups)
      options.push_back({group.path, FileWords(group.path) + " " + CountText(group.count)});
    files_->Show(options, faults.filtered ? std::set<std::string>{faults.path}
                                          : std::set<std::string>{});
  }
  SetNote(*noneFound_, any && faults.found == 0
                           ? Format(T_("go_app_errors_none_found", "No errors match “{}”."),
                                    Within(faults.search))
                           : std::string());

  std::vector<std::string> keys;
  std::vector<RowSections::Section> sections;
  if (any && groups.empty()) {
    for (const Fault& fault : held_.rows()) keys.push_back(fault.key);
  } else if (any) {
    for (const Fault& fault : held_.rows()) {
      const auto at = std::find_if(sections.begin(), sections.end(),
                                   [&](const auto& section) { return section.id == fault.path; });
      if (at != sections.end()) {
        at->keys.push_back(fault.key);
      } else {
        // the first file is open
        sections.push_back({fault.path, FileWords(fault.path), sections.empty(), {fault.key}});
      }
    }
  }
  faults_.Show(keys, [&](Row& row, size_t index) {
    if (const Fault* fault = held_.Find(keys[index])) DrawFault(row, *fault);
    row.SetSelected(!openKey().empty() && keys[index] == openKey());
  });
  sections_.Show(std::move(sections), openKey(), [this](Row& row, const std::string& key) {
    if (const Fault* fault = held_.Find(key)) DrawFault(row, *fault);
  });

  const ListEnd older = any ? held_.older() : ListEnd::None;
  more_.Show(older == ListEnd::None ? std::vector<std::string>{}
                                    : std::vector<std::string>{"more"},
             [&](Row& row, size_t) {
               row.SetTitle(T_("bot_run_show_more", "Show more"));
               row.SetNote(older == ListEnd::Failed
                               ? T_("go_apps_failed", "The Go apps couldn’t be read.")
                               : "");
               row.OnPress([this] { Act([](const Controller& c) { c.loadMoreFaults(); }); });
               row.SetBusy(older == ListEnd::Loading);
             });
  fileKept_->set_visible(any && shown_->file);
}

// "main.go:14" and what is wrong there, read as one.
void GoAppBuildScreen::DrawFault(Row& row, const Fault& fault) {
  const std::string place = PlaceOf(fault.path, fault.line);
  row.SetNoteLines(-1);
  if (place.empty()) {
    row.ShowWhole();
    row.SetTitle(Shown(fault.message));
  } else {
    row.SetExact(place);
    row.SetNote(Shown(fault.message));
  }
  if (!fault.missing_import.empty()) {
    row.SetAction({T_("go_app_add_module", "Add module"), [this] { AskModules(); }, false,
                   shown_ && shown_->can_build});
  } else if (!fault.address.empty()) {
    row.SetGo();
  }
  if (!fault.address.empty()) {
    row.OnPress([this, key = fault.key, address = fault.address, line = fault.line] {
      opened_ = key;
      Edit(address, line);
    });
  }
}

// The core adds one for each of them, whichever row was pressed.
void GoAppBuildScreen::AskModules() {
  if (!shown_ || !shown_->build) return;
  std::vector<std::string> names;
  for (const std::string& name : ValuesOf(shown_->build->missing_imports))
    names.push_back(Shown(name));
  if (names.empty()) return;
  std::string all = names.front();
  for (size_t i = 1; i < names.size(); ++i) all += ", " + names[i];
  const Glib::ustring add = T_("go_app_add_module", "Add module");
  Confirm(*this,
          {add,
           names.size() == 1
               ? Format(T_("go_app_add_module_body",
                           "This adds the module that has {} to go.mod, and builds again."),
                        all)
               : Format(T_("go_app_add_modules_body",
                           "This adds the modules that have these packages to go.mod, and "
                           "builds again: {}"),
                        all),
           add, false},
          [this, alive = alive()] {
            if (alive.expired()) return;
            Act([](const Controller& c) { c.addModules(); });
          });
}

// ---- the file and the source ---------------------------------------------------------

// The file that was built last, which stays when a later build fails.
void GoAppBuildScreen::DrawFile() {
  const auto& file = shown_->file;
  fileTitle_->set_visible(file.has_value());
  file_.set_visible(file.has_value());
  moved_->set_visible(file && file->source_moved);
  olderGo_->set_visible(file && file->is_older_go && !file->has_hole);
  hole_.Show(*shown_, act_);
  if (!file) return;
  file_.Show({{T_("programs_size", "Size"), StoredSize(file->byte_count)},
              {T_("go_app_go_version", "Go version"), Shown(file->go_version)},
              {T_("go_app_built_at", "Built"), ClockText(file->built_at_millis)}});
}

// Every file of the source opens in the editor.
void GoAppBuildScreen::DrawSources() {
  SetNote(*folder_, Shown(shown_->folder));
  noSource_.Show(shown_->no_source
                     ? std::string(T_("go_app_no_source", "Add a Go file and a go.mod."))
                     : std::string());
  const auto& sources = ValuesOf(shown_->sources);
  std::vector<std::string> keys;
  for (const auto& source : sources) keys.push_back(source.path);
  sources_.Show(keys, [&](Row& row, size_t index) {
    const auto& source = sources[index];
    row.SetExact(Shown(source.path));
    if (source.address.empty()) {
      row.SetValue(StoredSize(source.byte_count));
      row.OnPress({});
    } else {
      row.SetGo(StoredSize(source.byte_count));
      row.OnPress([this, address = source.address] {
        opened_ = "file " + address;
        Edit(address, 0);
      });
    }
    row.SetSelected(!openKey().empty() && openKey() == "file " + source.address);
  });
  const auto more = static_cast<unsigned long>(
      std::max<int64_t>(0, shown_->source_count - static_cast<int64_t>(sources.size())));
  SetNote(*moreFiles_,
          more == 0 ? std::string()
                    : Format(TN_("go_app_more_files", "{} more file is in this folder.",
                                 "{} more files are in this folder.", more),
                             CountText(static_cast<int64_t>(more))));
}

// ---- the bar and the foot ------------------------------------------------------------

// Cancel while it builds, then the one thing that comes next: Build, or Run.
void GoAppBuildScreen::DrawParts() {
  const bool content = shown_ && shown_->read && shown_->read->state == urnet::SidecarReadContent;
  const bool runs = content && shown_->build_primary_id == urnet::SidecarGoAppDoRun;
  // built, and only to run: the same source can still be built once more
  const std::string menu = runs && shown_->can_build ? "again" : "";
  if (std::exchange(menu_, menu) != menu)
    SetMenu(menu.empty() ? std::vector<Action>{} : std::vector<Action>{GoAppBuildAgain(act_)});
  std::vector<FootButton> foot;
  if (content && shown_->build && !shown_->build->phase_id.empty()) {
    foot.push_back({ButtonKind::Secondary,
                    {T_("cancel", "Cancel"),
                     [this] { Act([](const Controller& c) { c.cancelBuild(); }); }, false,
                     shown_->can_cancel_build},
                    shown_->making_id == urnet::SidecarGoAppDoCancelBuild});
  } else if (runs) {
    foot.push_back(GoAppRunButton(*shown_, act_));
  } else if (content && shown_->build_primary_id == urnet::SidecarGoAppDoBuild) {
    foot.push_back(GoAppBuildButton(*shown_, act_));
  }
  ShowFoot(foot);
}

// ---- the editor ----------------------------------------------------------------------

void GoAppBuildScreen::Edit(const std::string& address, int64_t line) {
  if (!editor_) {
    OpenEditor(address, line);
  } else if (address == edited_) {
    next_.reset();
    MarkOpen(address, line);
    editor_->GoToLine(line);
  } else {
    // it keeps what was typed in the one before, and then the other opens
    next_ = Place{address, line};
    if (!editor_->GoBack()) OnEdited();
  }
}

void GoAppBuildScreen::OpenEditor(const std::string& address, int64_t line) {
  ScreenContext own = context();
  own.route = FileLineRoute(address, line);
  // later: it is asked from the editor itself
  own.back = [this, alive = alive()] {
    Glib::signal_idle().connect_once([this, alive] {
      if (!alive.expired()) OnEdited();
    });
  };
  editor_ = Gtk::make_managed<FileScreen>(own);
  editor_->onBuild = [this] {
    Act([](const Controller& c) { c.build(); });
    // over the list nobody would see it build
    if (!isInnerBeside()) GoBack();
  };
  edited_ = address;
  MarkOpen(address, line);
}

void GoAppBuildScreen::MarkOpen(const std::string& address, int64_t line) {
  OpenBeside(opened_, PlaceOf(address.substr(address.rfind('/') + 1), line), *editor_, [this] {
    next_.reset();
    if (!editor_->GoBack()) OnEdited();
  });
}

void GoAppBuildScreen::OnEdited() {
  if (const auto next = std::exchange(next_, std::nullopt)) {
    OpenEditor(next->address, next->line);
    return;
  }
  editor_ = nullptr;
  edited_.clear();
  CloseInner();
}

}  // namespace urnw::sidecar::bot
