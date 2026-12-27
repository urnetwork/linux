// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/AgentAddress.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerRules.hpp"

namespace urnw::sidecar::bot {

AgentAddress::AgentAddress(Gtk::Widget& over, Column& into, Act act)
    : over_(over), act_(std::move(act)) {
  title_ = into.AddTitle(T_("burner_agent_address", "Email address"));
  into.AddCard(rows_);
  line_ = into.AddNote(T_("burner_agent_address_line",
                          "Mail to it comes to your Burner, in an inbox of its own. The agent "
                          "treats every message as a stranger’s words."));
  said_ = into.AddNote({});
  Show(nullptr, false);
}

void AgentAddress::Show(const Snapshot* snapshot, bool ended) {
  const std::string state = snapshot ? snapshot->state_id : std::string();
  const bool own = state == urnet::SidecarAgentMailAddressOwn;
  const bool none = state == urnet::SidecarAgentMailAddressNone;
  const bool taken = state == urnet::SidecarAgentMailAddressTaken;
  const bool refused = state == urnet::SidecarAgentMailAddressRefused;
  const bool shows = own || (!ended && (none || taken || refused));
  address_ = snapshot ? snapshot->address : std::string();
  const std::string address = burner::AddressText(address_);
  const bool runs =
      shows && snapshot->task && snapshot->task->state == urnet::SidecarMailTaskRunning;
  title_->set_visible(shows);
  std::vector<std::string> keys;
  if (shows) keys.push_back(state);
  if (shows && none && (snapshot->can_create || runs)) keys.push_back("create");
  if (shows && own && (snapshot->can_delete || runs)) keys.push_back("delete");
  rows_.Show(keys, [&](Row& row, size_t at) {
    row.ShowWhole();
    if (keys[at] == "create") {
      row.SetTitle(Format(T_("burner_agent_address_create", "Create {}"), address));
      row.OnPress([this] { AskCreate(); });
      row.set_sensitive(!runs);
      row.SetBusy(runs);
    } else if (keys[at] == "delete") {
      row.SetTitle(T_("burner_agent_address_delete", "Delete address"));
      row.OnPress([this] { AskDelete(); });
      row.set_sensitive(!runs);
      row.SetBusy(runs);
    } else if (own) {
      row.SetTitle(address);
      row.SetAction({T_("copy", "Copy"), [this] { CopyText(over_, address_); }});
    } else {
      row.SetTitle(none    ? std::string(T_("burner_agent_address_none",
                                            "This agent has no email address of its own."))
                   : taken ? Format(T_("burner_agent_address_taken",
                                       "{} is already in use in your network."), address)
                           : std::string(T_("burner_agent_address_refused",
                                            "No email address can have this agent’s name.")));
    }
  });
  line_->set_visible(shows && none);
  burner::ShowSaid(
      *said_,
      shows ? burner::TaskText(snapshot->task,
                               burner::TaskWords{{"burner_group_write_unknown", "Couldn’t confirm the change."},
                                [](const std::string&) {
                                  return Words{"models_change_failed",
                                                       "The change wasn’t saved. Try again."};
                                }})
            : Glib::ustring());
}

void AgentAddress::AskCreate() {
  Confirm(over_,
          {Format(T_("burner_agent_address_create_ask", "Create {}?"),
                  burner::AddressText(address_)),
           T_("burner_agent_address_line",
              "Mail to it comes to your Burner, in an inbox of its own. The agent treats every "
              "message as a stranger’s words."),
           Format(T_("burner_agent_address_create", "Create {}"), burner::AddressText(address_))},
          [this] { act_([](const Controller& c) { c.create(); }); });
}

void AgentAddress::AskDelete() {
  Confirm(over_,
          {Format(T_("burner_agent_address_delete_ask", "Delete {}?"),
                  burner::AddressText(address_)),
           T_("burner_agent_address_delete_line",
              "Mail to it is refused from then on. Mail that’s already here stays."),
           T_("burner_agent_address_delete", "Delete address"), true},
          [this] { act_([](const Controller& c) { c.delete_(); }); });
}

}  // namespace urnw::sidecar::bot
