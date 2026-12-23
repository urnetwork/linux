// Edit inbox (B9): see EditInboxSheet.hpp.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/EditInboxSheet.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

EditInboxSheet::EditInboxSheet(Gtk::Widget& over, const std::string& address,
                               std::function<void()> deleted)
    : Sheet(over, T_("burner_edit_inbox", "Edit inbox")),
      address_(address),
      deleted_(std::move(deleted)) {
  page_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
  auto* line = MakeNote(AddressText(address_));
  line->set_margin(0);
  page_->append(*line);
  name_ = Gtk::make_managed<TextField>(T_("burner_inbox_name", "Name in Burner"));
  name_->onEdit = [this](const std::string& name) {
    Act([name](const Edit& edit) { edit.editName(name); });
  };
  page_->append(*name_);
  auto* card = Gtk::make_managed<Group>();
  inAll_ = Gtk::make_managed<Row>(T_("burner_inbox_in_all", "Show in All inboxes"));
  card->Add(*inAll_);
  page_->append(*card);
  read_ = Gtk::make_managed<ReadBox>(*page_, 2);
  read_->OnRetry([this] { Act([](const Edit& edit) { edit.refresh(); }); });
  column().append(*read_);
  said_ = MakeNote({});
  said_->set_margin(0);
  said_->set_visible(false);
  column().append(*said_);
  delete_ = MakeButton(ButtonKind::Text, {T_("burner_inbox_delete", "Delete address"),
                                          [this] { AskDelete(); }, true});
  Flush(*delete_);
  column().append(*delete_);
  SetFoot({T_("save", "Save"), [this] { Act([](const Edit& edit) { edit.save(); }); }});
  Show(nullptr);
}

void EditInboxSheet::Connect(Host& host) {
  const Attached& attached = host.attached();
  if (!attached.sidecar) return;
  edit_ = std::make_unique<ControllerHolder<Edit, EditSnapshot>>(
      host.loops(),
      [this](const std::shared_ptr<const EditSnapshot>& snapshot) { Show(snapshot.get()); });
  edit_->SetShown(true);
  edit_->Open([attached, address = address_] {
    Edit edit = attached.sidecar->openMailInboxEditViewController(*attached.api);
    if (edit) edit.showInbox(address);
    return edit;
  });
}

void EditInboxSheet::Show(const EditSnapshot* snapshot) {
  const EditSnapshot now = snapshot ? *snapshot : EditSnapshot{};
  if (over_) return;
  const std::string task = now.task ? now.task->state : std::string();
  const bool deletes = now.act == urnet::SidecarMailInboxActDelete;
  if (now.deleted ||
      (now.act == urnet::SidecarMailInboxActSave && task == urnet::SidecarMailTaskDone)) {
    over_ = true;
    const auto deleted = now.deleted ? deleted_ : std::function<void()>();
    close();
    if (deleted) deleted();
    return;
  }
  const bool running = task == urnet::SidecarMailTaskRunning;
  only_ = now.only;

  ReadWords words;
  words.empty = T_("burner_unavailable", "Mail isn’t available right now.");
  words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
  words.unavailable = T_("burner_unavailable", "Mail isn’t available right now.");
  const ReadView view = ViewOf(now.read, words);
  read_->Show(view);
  const bool shows = view.body == ReadBody::Content;
  // filled again only when the sdk says so, and otherwise the person's
  if (shows && filled_ != now.fill_number) {
    filled_ = now.fill_number;
    name_->Fill(now.name);
  }
  const bool edits = now.can_edit && !running;
  name_->entry().set_sensitive(edits);
  inAll_->SetSwitch(now.in_all_inboxes,
                    [this](bool on) { Act([on](const Edit& edit) { edit.setInAllInboxes(on); }); });
  inAll_->set_sensitive(edits);

  ShowSaid(*said_,
           TaskText(now.task, {{"burner_group_write_unknown", "Couldn’t confirm the change."},
                               [](const std::string&) {
                                 return Words{"models_change_failed",
                                              "The change wasn't saved. Try again."};
                               }}));
  delete_->set_visible(shows && (now.can_delete || (running && deletes)));
  SetButtonBusy(*delete_, running && deletes);
  delete_->set_sensitive(!running);
  SetButtonBusy(*primary(), running && !deletes);
  primary()->set_sensitive(now.can_save && !running);
}

void EditInboxSheet::Act(std::function<void(const Edit&)> act) {
  if (edit_) edit_->Act(std::move(act));
}

void EditInboxSheet::AskDelete() {
  std::string line = Format(T_("burner_inbox_delete_line",
                               "New mail to {} will be refused. The mail you already have "
                               "stays."),
                            AddressText(address_));
  if (only_)
    line += std::string(" ") + T_("burner_inbox_delete_only", "This is your only address.");
  Confirm(*this,
          {T_("burner_inbox_delete", "Delete address"), line,
           T_("burner_inbox_delete", "Delete address"), true},
          [this, alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired()) return;
            Act([address = address_](const Edit& edit) { edit.delete_(address); });
          });
}

}  // namespace urnw::sidecar::burner
