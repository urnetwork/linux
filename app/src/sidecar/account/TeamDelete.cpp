// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamDelete.hpp"

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {

TeamDeleteSheet::TeamDeleteSheet(Gtk::Widget& over, Acts acts)
    : acts_(std::move(acts)), sheet_(over) {}

void TeamDeleteSheet::Show(const std::optional<Deletion>& deletion, bool keyAtRisk) {
  if (!deletion) {
    name_ = nullptr;
    backUp_ = takeOut_ = nullptr;
    sheet_.Show(std::nullopt);
    return;
  }
  const std::string& step = deletion->state_id;
  const int64_t id = deletion->id;
  const bool failed = step == urnet::SidecarTeamStepFailed;
  const bool done = step == urnet::SidecarTeamStepDone;
  ActSheet::Face face;
  face.id = id;
  // one phase from the check to the sending: what is typed stays
  face.phase = failed || done ? step : "ask";
  face.title = T_("team_delete_action", "Delete Team");
  if (!failed) {
    face.act = Action{T_("team_delete_action", "Delete Team"), [this, id] { acts_.confirm(id); },
                      true, deletion->can_confirm};
    face.act->approves = true;
    face.busy = done || step == urnet::SidecarTeamStepSending;
  }
  face.left = [this, id] { acts_.cancel(id); };
  if (sheet_.Show(face)) {
    name_ = nullptr;
    backUp_ = takeOut_ = nullptr;
    if (failed) {
      sheet_.column().append(*MakeParagraph(
          T_("team_delete_failed",
             "Couldn’t confirm Team deletion. Check your access before trying again.")));
      // the server's own words, where it gave some
      if (!deletion->error_message.empty())
        sheet_.column().append(*MakeNote(Outside(deletion->error_message)));
    } else if (done) {
      // what this computer keeps of it goes now, and the sign-in after it
      sheet_.column().append(*MakeParagraph(T_("deleted_network_erasing", "Erasing…")));
    } else {
      Ask(*deletion, keyAtRisk);
    }
  }
  if (name_) name_->set_sensitive(step == urnet::SidecarTeamStepConfirm);
  for (Gtk::Button* leads : {backUp_, takeOut_}) {
    if (leads) leads->set_sensitive(!face.busy);
  }
}

void TeamDeleteSheet::Ask(const Deletion& deletion, bool keyAtRisk) {
  Gtk::Box& words = sheet_.column();
  const std::string team = Outside(deletion.network_name);
  words.append(*MakeParagraph(
      Format(T_("team_delete_effect",
                "Deleting {} removes its data and ends access for every member. Everyone keeps "
                "their own account."),
             team)));
  words.append(*MakeParagraph(
      T_("team_delete_storage",
         "The Team’s mail, saved logins, bot sessions and files on URnetwork are deleted for "
         "good. Nobody can bring them back.")));
  takeOut_ = MakeButton(ButtonKind::Secondary,
                        {T_("takeout_before_delete", "Take everything out first"),
                         [this, id = deletion.id] {
                           acts_.cancel(id);
                           acts_.takeOut();
                         }});
  words.append(*takeOut_);
  if (keyAtRisk) {
    words.append(*MakeParagraph(
        T_("team_delete_key_warning",
           "Deleting this Team removes its unsaved Bittensor key from this device. URnetwork "
           "can’t recover it.")));
    backUp_ = MakeButton(ButtonKind::Secondary, {T_("bittensor_key_back_up_first", "Back up first"),
                                                 [this, id = deletion.id] {
                                                   acts_.cancel(id);
                                                   acts_.backUpKey();
                                                 }});
    words.append(*backUp_);
  }
  words.append(*MakeParagraph(
      Format(T_("delete_account_type_network_name", "Type {} to confirm."), team)));
  name_ = Gtk::make_managed<LineField>(T_("network_name_label", "Network name"),
                                       LineField::Kind::Exact);
  name_->onEdit = [this, id = deletion.id](const std::string& name) { acts_.name(id, name); };
  words.append(*name_);
}

}  // namespace urnw::sidecar::account
