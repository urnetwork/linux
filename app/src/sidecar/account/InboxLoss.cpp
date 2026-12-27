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
    return T_("inbox_keys_moved_waiting",
              "This device hasn’t read what was moved into it yet, and nobody else can sign for "
              "that. Open the project here first. Otherwise, devices that start or join later "
              "can’t read what was moved.");
  if (keys == urnet::SidecarInboxKeysNobody)
    return T_("inbox_keys_moved_nobody",
              "Nobody who stays can sign for what was moved into it, so devices that start or join "
              "later can’t read that. Make another device its admin first.");
  if (keys == urnet::SidecarInboxKeysUnread)
    return T_("inbox_keys_moved_unread",
              "Nobody who stays manages it, and this device doesn’t read it, so it can’t tell "
              "whether something was moved into it. Ask somebody who reads it first.");
  return T_("inbox_keys_moved_others",
            "Another device that manages it signs for what was moved into it, by itself, once it’s "
            "online. Until then, devices that start or join later can’t read what was moved.");
}

}  // namespace

std::string InboxLossName(const std::string& kind, const std::string& name) {
  if (kind == urnet::SidecarInboxKindRecord) return T_("inbox_keys_record", "The Team’s record");
  if (kind == urnet::SidecarInboxKindAdmin) return T_("inbox_keys_admin", "The admins’ inbox");
  if (kind == urnet::SidecarInboxKindMoved)
    return name.empty() ? std::string(T_("inbox_keys_moved", "A project"))
                        : SanitizeExternalDisplayText(name);
  return T_("inbox_keys_group", "A shared inbox");
}

std::string InboxLossWords(const std::string& kind, const std::string& keys) {
  if (kind == urnet::SidecarInboxKindMoved) return MovedWords(keys);
  if (keys == urnet::SidecarInboxKeysNobody)
    return T_("inbox_keys_nobody",
              "Nobody else reads it, so what it holds becomes unreadable for everyone. Let "
              "somebody else read it first.");
  if (keys == urnet::SidecarInboxKeysWaiting)
    return T_("inbox_keys_waiting",
              "Its keys haven’t reached this device yet, so what it holds may become unreadable "
              "for everyone. Keep a device that reads it online, and look again later.");
  if (keys == urnet::SidecarInboxKeysUnhanded)
    return T_("inbox_keys_unhanded",
              "No other device is known to have its keys, so what it holds may become unreadable "
              "for everyone. Keep this device signed in until somebody else reads it.");
  return T_("inbox_keys_others",
            "This device doesn’t read it, so it can’t tell whether those who do have its keys. "
            "Ask one of them first.");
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
