// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/InboxLoss.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"

namespace urnw::sidecar::account {
namespace {

std::string MovedWords(const std::string& keys) {
  if (keys == urnet::SidecarInboxKeysWaiting)
    return T_("inbox_loss_moved_waiting",
              "This device hasn’t read what was moved into it, and nobody else can sign for that. "
              "Open the project here first, or devices that join later can’t read it.");
  if (keys == urnet::SidecarInboxKeysNobody)
    return T_("inbox_loss_moved_nobody",
              "Nobody who stays can sign for what was moved into it, so devices that join later "
              "can’t read it. Make another device its admin first.");
  if (keys == urnet::SidecarInboxKeysUnread)
    return T_("inbox_loss_moved_unread",
              "Nobody who stays manages it, and this device can’t tell whether anything was moved "
              "into it. Ask somebody who reads it first.");
  return T_("inbox_loss_moved_others",
            "Another device that manages it signs for what was moved into it once it’s online. "
            "Keep one on until then.");
}

}  // namespace

std::string InboxLossName(const std::string& kind, const std::string& name) {
  if (kind == urnet::SidecarInboxKindRecord) return T_("inbox_loss_record", "The Team’s record");
  if (kind == urnet::SidecarInboxKindAdmin) return T_("inbox_loss_admin", "The admins’ inbox");
  if (kind == urnet::SidecarInboxKindMoved)
    return name.empty() ? std::string(T_("inbox_loss_project", "A project"))
                        : SanitizeExternalDisplayText(name);
  return T_("inbox_loss_inbox", "A shared inbox");
}

std::string InboxLossWords(const std::string& kind, const std::string& keys) {
  if (kind == urnet::SidecarInboxKindMoved) return MovedWords(keys);
  if (keys == urnet::SidecarInboxKeysNobody)
    return kind == urnet::SidecarInboxKindRecord
               ? T_("inbox_loss_record_nobody",
                    "Nobody else reads it, so what it holds becomes unreadable for everyone. Make "
                    "another member an Owner or Admin first.")
               : T_("inbox_loss_nobody",
                    "Nobody else reads it, so its mail becomes unreadable for everyone. Add "
                    "somebody to it first.");
  if (keys == urnet::SidecarInboxKeysWaiting)
    return T_("inbox_loss_waiting",
              "This device doesn’t have its keys, so what it holds may become unreadable for "
              "everyone. Keep a device that reads it online until this one has them.");
  if (keys == urnet::SidecarInboxKeysUnhanded)
    return T_("inbox_loss_unhanded",
              "No other device is known to have its keys, so what it holds may become unreadable "
              "for everyone. Stay signed in here until somebody else reads it.");
  return T_("inbox_loss_others",
            "This device doesn’t read it, so it can’t tell whether those who still do have its "
            "keys. Ask one of them first.");
}

std::vector<std::string> InboxLossLines(
    const std::optional<urnet::SidecarInboxKeysLossList>& losses) {
  std::vector<std::string> lines;
  for (const auto& loss : ValuesOf(losses))
    lines.push_back(InboxLossName(loss.kind_id, loss.name) + "\n" +
                    InboxLossWords(loss.kind_id, loss.keys_id));
  return lines;
}

void AddInboxLoss(Gtk::Box& into, const std::optional<urnet::SidecarInboxKeysLossList>& losses,
                 LosesAsk ask) {
  if (ValuesOf(losses).empty()) return;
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
