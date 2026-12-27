// "Deletions to check": one card for each removed device, with two answers of the same weight
// and none chosen ahead.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/RemovedDeletions.hpp"

#include <memory>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerRules.hpp"
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = RemovedDeletionsController;
using Snapshot = RemovedDeletionsSnapshot;
using Entry = urnet::SidecarRemovedDeletion;

std::string DeviceOf(const Entry& entry) {
  if (!entry.device_name.empty()) return SanitizeExternalDisplayText(entry.device_name);
  // by its short id too, which is what ur's own prompt names it by
  return JoinFacts({T_("remote_harnesses_unnamed", "Unnamed device"),
                    SanitizeExternalDisplayText(entry.short_id)});
}

std::string NamesOf(const Entry& entry) {
  std::string text;
  for (const std::string& name : ValuesOf(entry.login_names))
    text += (text.empty() ? "" : "\n") + SanitizeExternalDisplayText(name);
  const int64_t more = entry.login_more_count;
  if (more > 0)
    text += (text.empty() ? "" : "\n") +
            Format(TN_("bridge_holds_more", "{} more", "{} more", more), CountText(more));
  return text;
}

std::string RefusedText(const std::string& errorId) {
  const std::string kind = urnet::sidecarUnlockKindOf(errorId);
  // the person closed the prompt
  if (kind == urnet::SidecarUnlockKindQuiet) return {};
  // the unlock's own words, but for those that speak of a saved login
  if (errorId == urnet::SidecarUnlockNoAgent || errorId == urnet::SidecarUnlockNotInstalled ||
      errorId == urnet::SidecarUnlockUnsupported)
    return T_("approval_unlock_unsupported",
              "URnetwork can’t ask for an unlock on this computer. Approve it on another of your "
              "devices.");
  if (kind == urnet::SidecarUnlockKindCannotAsk || errorId == urnet::SidecarUnlockStillOpen ||
      errorId == urnet::SidecarUnlockTooMany) {
    if (const Words why = burner::UnlockWords(errorId); why.key)
      return T_(why.key, why.english);
  }
  return T_("connections_refused", "That didn’t go through.");
}

class RemovedDeletionsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit RemovedDeletionsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("removed_deletions_title", "Deletions to check")) {
    column().AddCard(notice_);
    page_ = Gtk::make_managed<Column>();
    page_->set_margin(0);
    page_->SetUnder(0);
    read_ = Gtk::make_managed<ReadBox>(*page_, 3);
    read_->OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(*read_);
    page_->AddNote(T_("removed_deletions_intro",
                       "Devices you removed had deleted these. URnetwork can’t tell whether you "
                       "wanted that, so nothing is gone yet."));
    page_->AddBlock(cards_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openRemovedDeletionsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const std::string notice = snapshot ? RemovedDeletionsNotice(*snapshot) : std::string();
    notice_.Show(notice, Action{T_("dismiss", "Dismiss"),
                                [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    const bool empty = snapshot && snapshot->read &&
                       snapshot->read->state == urnet::SidecarReadEmpty;
    read_->Show(ReadViewFor(
        snapshot,
        {{}, T_("removed_deletions_failed", "Couldn’t check what removed devices had deleted.")}));
    read_->set_visible(!empty);
    const std::vector<Entry> entries = snapshot ? ValuesOf(snapshot->rows) : std::vector<Entry>{};
    std::vector<std::string> keys;
    for (const Entry& entry : entries) keys.push_back(entry.key);
    if (keys != keys_) Rebuild(keys);
    for (size_t i = 0; i < entries.size(); ++i)
      ShowEntry(*groups_[i], entries[i], snapshot->act_id, snapshot->act_key);
    if (!snapshot) return;
    // `ur` asks for the computer's own unlock here; an app that is asked has no prompt to show
    if (snapshot->unlock_number != 0)
      Act([number = snapshot->unlock_number](const Controller& c) { c.unlocked(number, false); });
    // everything is answered, and nothing is left to say of it
    if (empty && had_ && notice.empty()) context().back();
    had_ = had_ || !entries.empty();
  }

 private:
  void Rebuild(const std::vector<std::string>& keys) {
    keys_ = keys;
    for (auto& group : groups_) cards_.remove(*group);
    groups_.clear();
    for (size_t i = 0; i < keys.size(); ++i) {
      groups_.push_back(std::make_unique<KeyedGroup>());
      cards_.append(*groups_.back());
    }
  }

  void ShowEntry(KeyedGroup& group, const Entry& entry, const std::string& act,
                 const std::string& actKey) {
    std::vector<std::string> parts = {"device"};
    if (entry.login_count > 0) parts.push_back("logins");
    if (entry.message_count > 0) parts.push_back("messages");
    parts.push_back("delete");
    parts.push_back("keep");
    const bool busy = !act.empty();
    group.Show(parts, [&](Row& row, size_t i) {
      const std::string& part = parts[i];
      if (part == "device") {
        row.SetTitle(DeviceOf(entry));
        row.ShowWhole();
        row.SetBusy(busy && actKey == entry.key);
      } else if (part == "logins") {
        row.SetTitle(T_("burner_logins", "Logins"));
        row.SetNoteLines(-1);
        row.SetNote(NamesOf(entry));
        row.SetValue(CountText(entry.login_count));
      } else if (part == "messages") {
        row.SetTitle(T_("programs_count_messages", "Messages"));
        row.SetValue(CountText(entry.message_count));
      } else {
        const bool deletes = part == "delete";
        row.SetTitle(deletes ? T_("removed_deletions_delete", "Delete them")
                             : T_("removed_deletions_keep", "Keep them"));
        row.set_sensitive(!busy);
        // with the review that is shown now: one that came to more since does nothing
        row.OnPress([this, deletes, key = entry.key, review = entry.review] {
          if (deletes) return AskDelete(key, review);
          Act([key, review](const Controller& c) { c.keep(key, review); });
        });
      }
    });
  }

  void AskDelete(const std::string& key, const std::string& review) {
    Confirm(*this,
            {T_("removed_deletions_delete_title", "Delete these for good?"),
             T_("removed_deletions_delete_body",
                "These logins and messages are deleted on all your devices. This can’t be undone."),
             T_("removed_deletions_delete", "Delete them"), true},
            [this, key, review] {
              Act([key, review](const Controller& c) { c.delete_(key, review); });
            });
  }

  MessageCard notice_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::Box cards_{Gtk::Orientation::VERTICAL, 12};
  std::vector<std::string> keys_;
  std::vector<std::unique_ptr<KeyedGroup>> groups_;
  bool had_ = false;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>(urnet::SidecarReadContent);
  Entry phone;
  phone.key = "d1";
  phone.device_name = "Old phone";
  phone.short_id = "4f2a";
  phone.login_count = 5;
  phone.login_more_count = 2;
  phone.message_count = 12;
  phone.login_names = {"example.com", "shop.example", "forum.example"};
  phone.review = "r1";
  Entry other;
  other.key = "d2";
  other.short_id = "91bc";
  other.message_count = 3;
  other.review = "r2";
  snapshot.rows = {phone, other};
  return snapshot;
}
#endif

}  // namespace

std::string RemovedDeletionsNotice(const RemovedDeletionsSnapshot& snapshot) {
  const std::string& id = snapshot.notice_id;
  if (id == urnet::SidecarRemovedDeletionsNoticeDeleted)
    return T_("removed_deletions_deleted", "Deleted for good.");
  if (id == urnet::SidecarRemovedDeletionsNoticeDeletedPart)
    return T_("removed_deletions_deleted_part",
              "Not everything could be deleted yet. What’s left is still listed.");
  if (id == urnet::SidecarRemovedDeletionsNoticeKept)
    return T_("removed_deletions_kept", "Kept. This device won’t ask about them again.");
  if (id == urnet::SidecarRemovedDeletionsNoticeChanged)
    return T_("removed_deletions_changed",
              "This list changed, and nothing was deleted. Check it again.");
  if (id == urnet::SidecarRemovedDeletionsNoticeRefused) return RefusedText(snapshot.notice_error_id);
  if (id == urnet::SidecarRemovedDeletionsNoticeCheck)
    return T_("connections_check",
              "It may have been done. Check the list before you try again.");
  return {};
}

void RemovedDeletionsRow::Show(const RemovedDeletionsSnapshot* snapshot, bool tellsUnread,
                               std::function<void()> open) {
  const std::string state = snapshot && snapshot->read ? snapshot->read->state : std::string();
  const bool unread = tellsUnread && state == urnet::SidecarReadFailed;
  const bool shown = unread || state == urnet::SidecarReadContent;
  KeyedGroup::Show(shown ? std::vector<std::string>{"deletions"} : std::vector<std::string>{},
                   [&](Row& row, size_t) {
                     row.SetTitle(T_("removed_deletions_title", "Deletions to check"));
                     row.ShowWhole();
                     row.SetNoteLines(-1);
                     row.SetNote(unread ? T_("removed_deletions_failed",
                                             "Couldn’t check what removed devices had deleted.")
                                        : "");
                     row.SetGo();
                     row.OnPress(open);
                   });
}

void AddRemovedDeletions(Areas& areas) {
  areas.AddScreen(kRemovedDeletions, MakesScreen<RemovedDeletionsScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<RemovedDeletionsScreen>(sample)});
  };
  add("removed-deletions", Sample());
  Snapshot busy = Sample();
  busy.act_id = urnet::SidecarRemovedDeletionsActDelete;
  busy.act_key = "d1";
  add("removed-deletions-deleting", busy);
  Snapshot part = Sample();
  part.notice_id = urnet::SidecarRemovedDeletionsNoticeDeletedPart;
  add("removed-deletions-part", part);
  Snapshot unread;
  unread.read = SampleRead<urnet::SidecarReadState>(urnet::SidecarReadFailed);
  add("removed-deletions-failed", unread);
#endif
}

}  // namespace urnw::sidecar::settings
