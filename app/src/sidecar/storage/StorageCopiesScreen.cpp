// "Full copies": which of the network's devices keep everything it stores beside the one that
// holds the storage, how far each is, and one of them taking its place once that is lost. A row
// says until when a copy has everything and never more than that. What each row offers is the
// sdk's.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/storage/OtherHolderAsk.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageBrought.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStorageCopiesViewController;
using Snapshot = urnet::SidecarStorageCopiesSnapshot;
using Copy = urnet::SidecarStorageCopyRow;

std::string StateText(const Copy& copy) {
  const std::string& id = copy.state_id;
  const std::string until = InSentence(MomentText(copy.current_at_millis));
  if (id == urnet::SidecarStorageCopyAsked)
    return Format(T_("storage_copy_asked", "Starts when {} is online"),
                  DeviceIn(copy.device_name));
  if (id == urnet::SidecarStorageCopyCopying)
    return Format(T_("storage_copy_copying", "Copying, {0} of {1}"),
                  SizeInSentence(copy.done_byte_count), SizeInSentence(copy.total_byte_count));
  if (id == urnet::SidecarStorageCopyCurrent || id == urnet::SidecarStorageCopyPartial)
    return Format(T_("storage_copy_current", "Copied until {}"), until);
  if (id == urnet::SidecarStorageCopyBehind)
    return Format(T_("storage_copy_behind", "Catching up. Copied until {}"), until);
  if (id == urnet::SidecarStorageCopyFull)
    return Format(T_("storage_copy_full", "No room left on {}"), DeviceIn(copy.device_name));
  if (id == urnet::SidecarStorageCopyDamaged)
    return T_("storage_copy_damaged", "Part of it is damaged and is copied again");
  if (id == urnet::SidecarStorageCopyLeaving) return T_("storage_copy_leaving", "Being deleted");
  if (id == urnet::SidecarStorageCopyLeft)
    return T_("storage_copy_left", "Has your storage from before it moved");
  if (id == urnet::SidecarStorageCopyAhead)
    return T_("storage_copy_ahead",
              "Has changes that your network’s storage doesn’t have, so it stays as it is. “Bring "
              "files back” on that device can add them");
  return {};
}

class StorageCopiesScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit StorageCopiesScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("storage_copy_title", "Full copies")) {
    ShowsNetwork();
    column().AddCard(notice_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    about_ = MakeParagraph({});
    column().AddBlock(*about_);
    holder_ = column().AddNote({});
    work_.AddBlock(progress_);
    column().AddCard(work_);
    column().AddCard(lost_);
    column().AddCard(copies_);
    otherTitle_ = column().AddTitle(T_("other_device_title", "Other devices"));
    column().AddCard(other_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStorageCopiesViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, {T_("storage_unread", "Your storage couldn’t be read."),
                   T_("storage_unread", "Your storage couldn’t be read.")});
    read_.Show(view);
    const Snapshot now = view.body == ReadBody::Content ? *snapshot : Snapshot{};
    // what the question's "I still have it" says stands only once the question is closed
    notice_.Show(snapshot && !snapshot->other_holder
                     ? NoticeText(snapshot->notice_id, snapshot->notice_text)
                     : "",
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    PasswordRefused(snapshot && snapshot->notice_id == urnet::SidecarStorageNoticeNoUnlock);
    const std::string holder = DeviceIn(now.holder_name);
    // the network's own storage is no device that can be lost
    Set(*about_, view.body == ReadBody::Content &&
                         now.holder_kind_id != urnet::SidecarStorageHolderHosted
                     ? Format(T_("storage_copy_about",
                                 "A full copy on another device keeps your files if {} is lost."),
                              holder)
                     : std::string());
    std::string away =
        now.holder_removed
            ? Format(T_("storage_copy_removed", "{} is no longer in your network."), holder)
        : 0 < now.away_since_millis
            ? Format(T_("storage_copy_away", "{0} hasn’t been online since {1}."), holder,
                     InSentence(MomentText(now.away_since_millis)))
            : std::string();
    // nothing is lost yet, so no row offers to go on without it
    if (now.holder_locked)
      away += (away.empty() ? "" : "\n") +
              Format(T_("storage_copy_holder_locked",
                        "{} may only be locked, with everything on it. Unlock it. If it’s gone "
                        "for good, delete it on the device that made it, and use the copy there."),
                     holder);
    Set(*holder_, away);
    DrawTakeOver(now);
    DrawRows(now);
    DrawQuestion(now);
    otherHolder_.Show(
        *this, now.other_holder,
        [this] { Act([](const Controller& c) { c.cancelHolderLost(); }); },
        [this](const std::string& key) {
          Act([key](const Controller& c) { c.confirmHolderLost(key); });
        });
  }

 private:
  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  void DrawTakeOver(const Snapshot& now) {
    const std::string& id = now.take_over_id;
    work_.set_visible(!id.empty());
    // the storage is there already, and the lost device is still in the network
    const bool waits = id == urnet::SidecarStorageTakeOverWaits;
    const std::string old = DeviceIn(now.take_over_old_name);
    lost_.Show(waits ? std::vector<std::string>{"lost"} : std::vector<std::string>{},
               [&](Row& row, size_t) {
                 row.ShowWhole();
                 row.SetNoteLines(-1);
                 row.SetTitle(Format(T_("storage_copy_lost_remove", "Remove {}"), old));
                 const std::string signs = settings::SignsOutText(now.sign_out_hint_id);
                 row.SetNote(Format(T_("storage_copy_lost_stays",
                                       "{} still has access to your network. Remove it so that "
                                       "it can’t bring old files back."),
                                    old) +
                             (signs.empty() ? "" : "\n" + signs));
                 row.OnPress([this] { Act([](const Controller& c) { c.removeLost(); }); });
                 row.set_sensitive(now.act_id.empty());
                 row.SetBusy(now.act_id == urnet::SidecarStorageCopyActionRemoveLost);
               });
    if (id.empty()) return;
    const std::string device = DeviceIn(now.take_over_name);
    if (waits || id == urnet::SidecarStorageTakeOverDone) {
      progress_.Show(ProgressOfCount(1, 0, 1),
                     Format(T_("storage_copy_took_over", "Your network’s storage is on {} now."),
                            device));
      return;
    }
    ShowBringing(progress_, now, now.take_over_name,
                 Format(T_("storage_copy_taking_over", "{} is taking over your storage"), device));
  }

  void DrawRows(const Snapshot& now) {
    std::vector<Copy> copies, others;
    for (const Copy& row : ValuesOf(now.rows))
      (row.group_id == urnet::SidecarStorageCopyGroupCopies ? copies : others).push_back(row);
    otherTitle_->set_visible(!others.empty());
    ShowGroup(copies_, copies, now);
    ShowGroup(other_, others, now);
  }

  void ShowGroup(KeyedGroup& group, const std::vector<Copy>& rows, const Snapshot& now) {
    std::vector<std::string> keys;
    for (const Copy& row : rows) keys.push_back(row.key);
    group.Show(keys, [&](Row& row, size_t at) { DrawCopy(row, rows[at], now); });
  }

  void DrawCopy(Row& row, const Copy& copy, const Snapshot& now) {
    row.ShowWhole();
    row.SetTitle(copy.device_name.empty() ? T_("remote_harnesses_unnamed", "Unnamed device")
                                          : account::Outside(copy.device_name));
    row.SetPill(copy.this_device
                    ? std::optional<Pill>(Pill{T_("manage_devices_this_device", "This device")})
                    : std::nullopt);
    row.SetNoteLines(-1);
    std::string note = StateText(copy);
    if (0 < copy.unread_count)
      note += (note.empty() ? "" : "\n") +
              Format(TN_("storage_copy_unread",
                         "{} repository isn’t copied, since this device can’t read it",
                         "{} repositories aren’t copied, since this device can’t read them",
                         copy.unread_count),
                     CountText(copy.unread_count));
    row.SetNote(note);
    row.SetCaution(0 < copy.left_out_count ? LeftOutText() : std::string());
    const std::string key = copy.key;
    const Action remove{T_("storage_copy_remove", "Remove copy"),
                        [this, key, name = copy.device_name] { AskRemove(key, name); }, true};
    if (!now.act_id.empty()) {
      row.SetValue({});
    } else if (copy.action_id == urnet::SidecarStorageCopyActionAdd) {
      row.SetAction({T_("storage_copy_add", "Keep a copy"),
                     [this, key] { Act([key](const Controller& c) { c.add(key); }); }});
    } else if (copy.action_id == urnet::SidecarStorageCopyActionTakeOver) {
      const Action takeOver{T_("storage_copy_take_over", "Use this copy"),
                            [this, key] { Act([key](const Controller& c) { c.askTakeOver(key); }); },
                            true};
      if (copy.can_remove) {
        row.SetMenu({takeOver, remove});
      } else {
        row.SetAction(takeOver);
      }
    } else if (copy.action_id == urnet::SidecarStorageCopyActionDelete) {
      const Action erase{T_("storage_copy_delete", "Delete this copy"),
                         [this, key, name = copy.device_name] { AskDelete(key, name); }, true};
      if (copy.can_remove) {
        row.SetMenu({erase, remove});
      } else {
        row.SetAction(erase);
      }
    } else if (copy.action_id == urnet::SidecarStorageCopyActionRemove) {
      row.SetAction(remove);
    } else {
      row.SetValue({});
    }
    row.SetBusy(!now.act_id.empty() && now.act_key == copy.key);
  }

  // This device's own, whose changes the network's storage lacks: nothing brings them back.
  void AskDelete(const std::string& key, const std::string& name) {
    Confirm(*this,
            {Format(T_("storage_copy_delete_title", "Delete the copy on {}?"), DeviceIn(name)),
             T_("storage_copy_delete_body",
                "This copy has changes that your network’s storage doesn’t have. They may be "
                "nowhere else, and nobody can bring them back."),
             T_("storage_copy_delete", "Delete this copy"), true},
            [this, key] { Act([key](const Controller& c) { c.delete_(key); }); });
  }

  void AskRemove(const std::string& key, const std::string& name) {
    Confirm(*this,
            {Format(T_("storage_copy_remove_title", "Remove the copy on {}?"), DeviceIn(name)),
             T_("storage_copy_remove_body", "Your files stay in your network’s storage."),
             T_("storage_copy_remove", "Remove copy"), true},
            [this, key] { Act([key](const Controller& c) { c.remove(key); }); });
  }

  // What the copy doesn't have is gone with this, so all of it stands over the button, and
  // another list is another question.
  // What a yes signs out may be read after the rest: the words are then made anew.
  void DrawQuestion(const Snapshot& now) {
    if (!now.take_over_question) {
      question_.Show(std::nullopt);
      return;
    }
    const auto& asked = *now.take_over_question;
    const std::string device = DeviceIn(asked.device_name);
    const std::string old = DeviceIn(asked.old_name);
    account::ActSheet::Face face;
    face.id = asked.question_version;
    face.phase = "asks " + now.sign_out_hint_id;
    face.title = Format(T_("storage_copy_take_over_title", "Use the copy on {}?"), device);
    face.act = Action{T_("storage_copy_take_over", "Use this copy"),
                      [this, version = asked.question_version] {
                        Act([version](const Controller& c) { c.confirmTakeOver(version); });
                      },
                      true, asked.can_confirm};
    face.act->approves = true;
    face.left = [this] { Act([](const Controller& c) { c.cancelTakeOver(); }); };
    if (!question_.Show(face)) return;
    Gtk::Box& words = question_.column();
    words.append(*MakeParagraph(
        Format(T_("storage_copy_take_over_body",
                  "{0} keeps your network’s storage from now on, and {1} loses its access to your "
                  "network."),
               device, old)));
    if (const std::string signs = settings::SignsOutText(now.sign_out_hint_id); !signs.empty())
      words.append(*MakeParagraph(signs));
    words.append(*MakeParagraph(
        0 < asked.current_at_millis
            ? Format(T_("storage_copy_take_over_time",
                        "The copy is from {0}. What was saved only on {1} after that isn’t in it "
                        "and stays on that device."),
                     InSentence(MomentText(asked.current_at_millis)), old)
            : std::string(T_("storage_copy_take_over_unfinished",
                             "This copy was never finished. What it doesn’t have stays on the lost "
                             "device."))));
    if (0 < asked.left_out_count) words.append(*MakeStatus(Dot::Caution, LeftOutText()));
    if (!asked.missing_known) {
      words.append(*MakeParagraph(
          T_("storage_copy_take_over_checking", "Checking what this copy doesn’t have")));
      words.append(*MakeSkeletonRows(1));
      return;
    }
    if (asked.missing_count <= 0) return;
    words.append(*MakeParagraph(Format(
        TN_("storage_copy_take_over_missing",
            "{} repository isn’t whole in this copy. What’s missing stays on the lost device.",
            "{} repositories aren’t whole in this copy. What’s missing stays on the lost device.",
            asked.missing_count),
        CountText(asked.missing_count))));
    std::string names;
    for (const std::string& name : ValuesOf(asked.missing_names))
      names += (names.empty() ? "" : "\n") + account::Outside(name);
    if (!names.empty()) words.append(*MakeParagraph(names));
    if (0 < asked.more_count)
      words.append(*MakeParagraph(
          Format(TN_("storage_copy_take_over_missing_more", "{} more repository",
                     "{} more repositories", asked.more_count),
                 CountText(asked.more_count))));
  }

  MessageCard notice_;
  HeadRead read_;
  Gtk::Label* about_ = nullptr;
  Gtk::Label* holder_ = nullptr;
  Group work_;
  Progress progress_;
  KeyedGroup lost_;
  KeyedGroup copies_;
  Gtk::Label* otherTitle_ = nullptr;
  KeyedGroup other_;
  account::ActSheet question_{*this};
  OtherHolderAsk otherHolder_;
};

#ifdef UR_DEVELOPER_SHELL
Copy SampleCopy(const char* key, const char* group, const char* name, const char* state,
                const char* action) {
  Copy copy;
  copy.key = key;
  copy.group_id = group;
  copy.device_name = name;
  copy.state_id = state;
  copy.action_id = action;
  copy.current_at_millis = 1'766'000'000'000;
  return copy;
}

Snapshot Sample() {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.offered = true;
  now.holder_kind_id = urnet::SidecarStorageHolderDevice;
  now.holder_name = "nas";
  constexpr const char* kCopies = urnet::SidecarStorageCopyGroupCopies;
  constexpr const char* kOther = urnet::SidecarStorageCopyGroupOther;
  constexpr const char* kRemove = urnet::SidecarStorageCopyActionRemove;
  std::vector<Copy> rows = {
      SampleCopy("1", kCopies, "sam-laptop", urnet::SidecarStorageCopyCurrent, kRemove),
      SampleCopy("2", kCopies, "studio", urnet::SidecarStorageCopyCopying, kRemove),
      SampleCopy("3", kCopies, "travel-laptop-with-a-long-name", urnet::SidecarStorageCopyFull,
                 kRemove),
      SampleCopy("4", kOther, "office-desktop", urnet::SidecarStorageCopyNone,
                 urnet::SidecarStorageCopyActionAdd)};
  rows[0].this_device = true;
  rows[0].unread_count = 2;
  rows[1].done_byte_count = 1'200'000'000;
  rows[1].total_byte_count = 3'000'000'000;
  now.rows = rows;
  now.copy_count = 1;
  return now;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<StorageCopiesScreen>(sample)});
  };
  add("storage-copies", Sample());
  Snapshot hosted = Sample();
  hosted.holder_kind_id = urnet::SidecarStorageHolderHosted;
  hosted.holder_name.clear();
  hosted.rows = std::vector<Copy>{SampleCopy("1", urnet::SidecarStorageCopyGroupCopies,
                                             "sam-laptop", urnet::SidecarStorageCopyAhead,
                                             urnet::SidecarStorageCopyActionDelete)};
  hosted.rows->front().this_device = true;
  add("storage-copies-ahead", hosted);
  Snapshot lost = Sample();
  lost.away_since_millis = 1'766'000'000'000;
  lost.rows->at(0).action_id = urnet::SidecarStorageCopyActionTakeOver;
  lost.rows->at(0).can_remove = true;
  add("storage-copies-lost", lost);
  auto& asked = lost.take_over_question.emplace();
  asked.question_version = 1;
  asked.device_name = "sam-laptop";
  asked.old_name = "nas";
  add("storage-copies-asks-checking", lost);
  asked.question_version = 2;
  asked.current_at_millis = 1'766'000'000'000;
  asked.missing_known = asked.can_confirm = true;
  asked.missing_count = 53;
  asked.missing_names = std::vector<std::string>(50, "projects/a-website");
  asked.more_count = 3;
  add("storage-copies-asks", lost);
  lost.take_over_question.reset();
  lost.away_since_millis = 0;
  lost.holder_removed = true;
  lost.take_over_id = urnet::SidecarStorageTakeOverRunning;
  lost.take_over_name = "sam-laptop";
  lost.done_byte_count = 1'000'000'000;
  lost.total_byte_count = 3'000'000'000;
  add("storage-copies-taking-over", lost);
  Snapshot locked = Sample();
  locked.away_since_millis = 1'766'000'000'000;
  locked.holder_locked = true;
  locked.rows->at(1).state_id = urnet::SidecarStorageCopyLeft;
  add("storage-copies-locked", locked);
  lost.take_over_id = urnet::SidecarStorageTakeOverWaits;
  lost.take_over_old_name = "nas";
  add("storage-copies-lost-stays", lost);
  lost.take_over_id = urnet::SidecarStorageTakeOverDone;
  add("storage-copies-took-over", lost);
  Snapshot other = Sample();
  other.rows->at(1).state_id = urnet::SidecarStorageCopyPartial;
  other.rows->at(1).left_out_count = 1;
  other.notice_id = urnet::SidecarStorageNoticeOtherHolder;
  add("storage-copies-other-holder-kept", other);
  auto& holder = other.other_holder.emplace();
  holder.key = "o1";
  holder.name = "studio";
  holder.short_id = "0192aa10";
  holder.since_millis = 1'766'000'000'000;
  add("storage-copies-other-holder", other);
  holder.name.clear();
  holder.since_millis = 0;
  add("storage-copies-other-holder-unnamed", other);
}
#endif

}  // namespace

void AddStorageCopies(Areas& areas) {
  areas.AddScreen(kStorageCopies, MakesScreen<StorageCopiesScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
