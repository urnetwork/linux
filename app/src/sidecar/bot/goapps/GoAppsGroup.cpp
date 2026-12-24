// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppsGroup.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarGoAppsViewController;

std::string GroupWords(const std::string& group) {
  if (group == urnet::SidecarGoAppGroupNeedsYou)
    return T_("programs_group_needs_you", "Needs you");
  if (group == urnet::SidecarGoAppGroupRunning) return T_("go_app_state_running", "Running");
  return T_("programs_group_not_running", "Not running");
}

// Its name, where it runs and what it does now.
void DrawRow(Row& row, const urnet::SidecarGoAppRow& app) {
  std::vector<std::string> devices;
  if (app.on_this_device) devices.push_back(T_("manage_devices_this_device", "This device"));
  for (const std::string& name : ValuesOf(app.device_names)) devices.push_back(name);
  row.SetTitle(Shown(app.name));
  row.SetNoteLines(-1);
  row.SetNote(JoinFacts(
      {NamesText(devices), Shown(app.host),
       // the others are on its page
       app.more_host_count == 0 ? std::string() : "+" + CountText(app.more_host_count),
       app.building ? T_("go_app_building", "Building") : "", GoAppSeenWords(app.seen_at_millis),
       app.agent_name.empty()
           ? std::string()
           : Format(T_("go_app_built_by", "Built by {}"), Within(app.agent_name)),
       app.has_hole
           ? T_("go_app_hole", "Built with a Go version that has a known security hole.")
           : ""}));
  if (app.state_id == urnet::SidecarGoAppStateWaiting) {
    row.SetChip(GoAppStateWords(app.state_id), Tone::Caution);
  } else if (app.idle) {
    row.SetChip(T_("go_app_still_needed", "Still needed?"), Tone::Caution);
  } else {
    row.SetStatus(GoAppDot(app.state_id, app.seen_at_millis != 0),
                  GoAppStateWords(app.state_id));
  }
}

}  // namespace

bool ShowsGoApps(const std::optional<urnet::SidecarGoAppsSnapshot>& snapshot) {
  return snapshot && snapshot->read &&
         (snapshot->read->state == urnet::SidecarReadContent ||
          snapshot->read->state == urnet::SidecarReadFailed);
}

GoAppsGroup::GoAppsGroup(Acts acts, bool titled)
    : acts_(std::move(acts)),
      titled_(titled),
      sections_([] { return Gtk::make_managed<KeyedGroup>(); }) {
  set_margin(0);
  SetUnder(0);
  title_ = AddTitle(T_("go_apps_title", "Go apps"));
  title_->set_visible(titled_);
  search_ = MakeSearch(T_("go_apps_search", "Search Go apps"), [this](const std::string& query) {
    acts_.ask([query](const Controller& c) { c.setSearch(query); });
  });
  AddBlock(*search_);
  AddBlock(read_);
  read_.OnRetry([this] { acts_.ask([](const Controller& c) { c.refresh(); }); });
  none_ = AddNote({});
  AddCard(rows_);
  AddBlock(sections_);
  AddCard(more_);
  if (titled_) set_visible(false);
}

void GoAppsGroup::Show(const Snapshot* snapshot, const std::string& open) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  open_ = open;
  if (snapshot) {
    held_.Show(snapshot->list, snapshot->rows);
    shown_->rows.reset();
  } else {
    held_.Clear();
  }
  // alone on its page it says itself why there are none
  if (titled_) set_visible(ShowsGoApps(shown_));
  const bool content = shown_ && shown_->read && shown_->read->state == urnet::SidecarReadContent;
  search_->set_visible(content && shown_->can_search);
  const std::string failed = T_("go_apps_failed", "The Go apps couldn’t be read.");
  read_.Show(ReadViewFor(
      snapshot, GoAppReadWords(shown_ ? shown_->read : std::nullopt, failed, failed, failed)));
  const bool none = content && shown_->found == 0 && shown_->count > 0;
  none_->set_visible(none);
  if (none) {
    SetWords(*none_, Format(T_("go_apps_none_found", "No Go apps match “{}”."),
                            Within(shown_->search)));
  }
  DrawRows();
}

void GoAppsGroup::SetOpen(const std::string& open) {
  if (std::exchange(open_, open) != open) DrawRows();
}

std::string GoAppsGroup::NameOf(const std::string& key) const {
  const auto* row = held_.Find(key);
  return row ? row->name : std::string();
}

void GoAppsGroup::DrawRows() {
  static const Snapshot kNone;
  const Snapshot& shown = ShowsGoApps(shown_) ? *shown_ : kNone;
  const auto draw = [this](Row& row, const std::string& key) {
    const auto* app = held_.Find(key);
    if (!app) return;
    DrawRow(row, *app);
    row.OnPress([this, key] { acts_.open(key); });
  };
  const auto& groups = ValuesOf(shown.groups);
  std::vector<std::string> keys;
  if (groups.empty()) {
    for (const auto& app : held_.rows()) keys.push_back(app.key);
  }
  rows_.Show(keys, [&](Row& row, size_t index) {
    draw(row, keys[index]);
    row.SetSelected(!open_.empty() && keys[index] == open_);
  });
  std::vector<RowSections::Section> sections;
  for (const auto& group : groups) {
    RowSections::Section section{group.id, GroupWords(group.id), group.urgent, {}};
    for (const auto& app : held_.rows()) {
      if (app.group_id == group.id) section.keys.push_back(app.key);
    }
    sections.push_back(std::move(section));
  }
  sections_.Show(std::move(sections), open_, draw);

  const ListEnd older = held_.older();
  more_.Show(older == ListEnd::None ? std::vector<std::string>{}
                                    : std::vector<std::string>{"more"},
             [&](Row& row, size_t) {
               row.SetTitle(T_("bot_run_show_more", "Show more"));
               row.SetNote(older == ListEnd::Failed
                               ? T_("go_apps_failed", "The Go apps couldn’t be read.")
                               : "");
               row.OnPress([this] { acts_.ask([](const Controller& c) { c.loadOlder(); }); });
               row.SetBusy(older == ListEnd::Loading);
             });
}

void GoAppsLink::Show(const std::optional<urnet::SidecarGoAppsSnapshot>& snapshot) {
  KeyedGroup::Show(
      ShowsGoApps(snapshot) ? std::vector<std::string>{"go-apps"} : std::vector<std::string>{},
      [&](Row& row, size_t) {
        row.SetTitle(T_("go_apps_title", "Go apps"));
        row.SetNote(snapshot->needs_you_count == 0
                        ? std::string()
                        : Format(T_("program_status_needs_you", "Needs you ({})"),
                                 CountText(snapshot->needs_you_count)));
        row.SetGo(CountText(snapshot->count));
        row.OnPress(open_);
      });
}

}  // namespace urnw::sidecar::bot
