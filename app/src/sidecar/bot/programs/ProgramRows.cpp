// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramRows.hpp"

#include <algorithm>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int kEdge = 16;
// a list this wide shows all of its groups
constexpr int kWideList = 600;

}  // namespace

// ---- what waits on the person --------------------------------------------------------

NeedsYou::NeedsYou(std::function<void()> open) {
  add_css_class("ur-bot-line");
  set_halign(Gtk::Align::START);
  chip_ = MakeChip({}, Tone::Caution);
  set_child(*chip_);
  signal_clicked().connect([open = std::move(open)] {
    if (open) open();
  });
  set_visible(false);
}

void NeedsYou::Show(int64_t count) {
  const std::string words = Format(T_("program_status_needs_you", "Needs you ({})"), CountText(count));
  SetWords(*chip_, words);
  kit::SetAccessibleLabel(*this, words);
  set_visible(count > 0);
}

// ---- a program -----------------------------------------------------------------------

ProgramRow::ProgramRow(std::shared_ptr<const ProgramRowActs> acts)
    : acts_(std::move(acts)),
      work_([this] { acts_->plan(id_, run_); }),
      needs_([this] { acts_->run(run_, name_); }) {
  ShowWhole();
  // the kit's line, and under it what is more than a row
  Gtk::Widget* line = get_child();
  unset_child();
  whole_.append(*line);
  under_.set_margin_start(kEdge);
  under_.set_margin_end(kEdge);
  under_.set_margin_bottom(8);
  under_.append(work_);
  under_.append(needs_);
  whole_.append(under_);
  set_child(whole_);
  OnPress([this] { acts_->open(id_); });
}

void ProgramRow::Show(const urnet::SidecarProgramRow& row) {
  id_ = row.key;
  name_ = row.name;
  run_ = row.run_id;
  SetTitle(Shown(row.name));
  SetNote(ProgramRowWords(row));
  ShowMenu(row);
  const auto* status = row.status ? &*row.status : nullptr;
  work_.Show(status);
  needs_.Show(status ? status->needs_you : 0);
  under_.set_visible(work_.get_visible() || needs_.get_visible());
}

// Made anew only as what it offers changes: an open menu stays open.
void ProgramRow::ShowMenu(const urnet::SidecarProgramRow& row) {
  const bool stopping = row.making == urnet::SidecarProgramActStop;
  const std::string menu = row.key + (row.favorite ? " favorite" : "") +
                           (row.making.empty() ? "" : " busy") +
                           (row.can_schedule ? " schedule" : "") + (row.can_stop ? " stop" : "") +
                           (stopping ? " stopping" : "");
  if (std::exchange(menu_, menu) == menu) return;
  if (stopping) {
    SetValue("");
    SetBusy(true);
    return;
  }
  SetBusy(false);
  std::vector<Action> actions;
  actions.push_back({row.favorite ? T_("remove_from_favorites", "Remove from favorites")
                                  : T_("add_to_favorites", "Add to favorites"),
                     [this, on = !row.favorite] { acts_->favorite(id_, on); }, false,
                     row.making.empty()});
  actions.push_back({T_("programs_export", "Export"), [this] { acts_->exportFile(id_); }});
  actions.push_back({T_("share", "Share"), [this] { acts_->share(id_); }});
  if (row.can_schedule) {
    actions.push_back({T_("programs_schedule", "Schedule"), [this] { acts_->schedule(id_); }});
  }
  if (row.can_stop) {
    actions.push_back({T_("bot_run_stop", "Stop"), [this] { acts_->stop(id_, name_); }, true});
  }
  SetMenu(actions);
}

// ---- groups that fold ----------------------------------------------------------------

RowSections::RowSections(std::function<KeyedGroup*()> makeCard)
    : SizeWatch(*Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16)),
      makeCard_(std::move(makeCard)),
      column_(dynamic_cast<Gtk::Box&>(*get_first_child())) {
  set_vexpand(false);
  onSize = [this] { Fold(); };
  set_visible(false);
}

void RowSections::Show(std::vector<Section> sections, const std::string& open,
                       std::function<void(Row&, const std::string&)> draw) {
  sections.erase(std::remove_if(sections.begin(), sections.end(),
                                [](const Section& section) { return section.keys.empty(); }),
                 sections.end());
  sections_ = std::move(sections);
  open_ = open;
  draw_ = std::move(draw);
  for (auto each = held_.begin(); each != held_.end();) {
    const bool stays = std::any_of(sections_.begin(), sections_.end(),
                                   [&](const Section& section) { return section.id == each->first; });
    if (!stays) column_.remove(*each->second.fold);
    each = stays ? std::next(each) : held_.erase(each);
  }
  Gtk::Widget* before = nullptr;
  for (const Section& section : sections_) {
    Held& held = held_[section.id];
    if (!held.fold) {
      held.card = makeCard_();
      held.fold = Gtk::make_managed<FoldSection>(section.title, *held.card);
      held.fold->onChosen = [this, id = section.id](bool shows) { chosen_[id] = shows; };
      column_.append(*held.fold);
    }
    // in the controller's order, moving only what stands elsewhere
    if (held.fold->get_prev_sibling() != before) {
      if (before) {
        column_.reorder_child_after(*held.fold, *before);
      } else {
        column_.reorder_child_at_start(*held.fold);
      }
    }
    before = held.fold;
    held.fold->SetCount(static_cast<int64_t>(section.keys.size()));
  }
  Redraw();
  Fold();
  set_visible(!sections_.empty());
}

void RowSections::Redraw() {
  if (!draw_) return;
  for (const Section& section : sections_) {
    held_[section.id].card->Show(section.keys, [&](Row& row, size_t index) {
      draw_(row, section.keys[index]);
      row.SetSelected(!open_.empty() && section.keys[index] == open_);
    });
  }
}

void RowSections::Fold() {
  int64_t count = 0;
  std::vector<GroupInfo> groups;
  for (const Section& section : sections_) {
    GroupInfo group;
    group.key = section.id;
    group.count = static_cast<int64_t>(section.keys.size());
    group.urgent = section.urgent;
    group.selected = !open_.empty() && std::find(section.keys.begin(), section.keys.end(), open_) !=
                                           section.keys.end();
    count += group.count;
    groups.push_back(std::move(group));
  }
  const Tier tier = TierOf(count);
  // before it is laid out it is taken for wide, so nothing folds only to open again
  const bool wide = get_width() == 0 || get_width() >= kWideList * TextScale();
  const std::set<std::string> open = OpenGroups(groups, tier, wide, chosen_);
  for (const Section& section : sections_) {
    held_[section.id].fold->SetOpen(open.count(section.id) > 0, GroupsFold(tier, wide));
  }
}

}  // namespace urnw::sidecar::bot
