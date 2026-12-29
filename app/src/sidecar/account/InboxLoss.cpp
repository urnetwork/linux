// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/InboxLoss.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"

namespace urnw::sidecar::account {

void AddInboxLoss(Gtk::Box& into, const std::optional<urnet::SidecarInboxKeysLossList>& losses,
                 LosesAsk ask) {
  if (ValuesOf(losses).empty()) return;
  into.append(*MakeSectionTitle(T_("team_loses_title", "May be lost for good")));
  auto* card = Gtk::make_managed<Group>();
  for (const auto& loss : ValuesOf(losses)) {
    auto* row = Gtk::make_managed<Row>(InboxLossName(loss.kind_id, loss.name));
    row->ShowWhole();
    row->SetNoteLines(-1);
    row->SetNote(InboxLossWords(loss.kind_id, loss.keys_id));
    if (loss.holds) row->SetIcon("dialog-warning-symbolic");
    card->Add(*row);
  }
  into.append(*card);
  if (!ask.asks) return;
  auto* yes = Gtk::make_managed<Group>();
  auto* row = Gtk::make_managed<Row>(ask.words);
  row->ShowWhole();
  row->SetSwitch(ask.loses, std::move(ask.set));
  yes->Add(*row);
  into.append(*yes);
}

std::string InboxLossMark(const std::optional<urnet::SidecarInboxKeysLossList>& losses) {
  std::string mark;
  for (const auto& loss : ValuesOf(losses))
    mark += " " + loss.kind_id + "/" + loss.repo_id + "/" + loss.keys_id;
  return mark;
}

}  // namespace urnw::sidecar::account
