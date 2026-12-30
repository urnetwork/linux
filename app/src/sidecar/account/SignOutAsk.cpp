// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/SignOutAsk.hpp"

#include <initializer_list>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "Ui.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/account/InboxLoss.hpp"

namespace urnw::sidecar::account {
namespace {

using Snapshot = SignOutAsk::Snapshot;
using Controller = SignOutAsk::Controller;

// What each press does. One that names nothing isn't offered.
struct Acts {
  std::function<void()> signOut;
  std::function<void()> deleteStorage;
  std::function<void()> leaveStorage;
  std::function<void()> leave;
  std::function<void()> tryAgain;
  std::function<void()> devices;
  std::function<void()> exportStorage;
};

// What the sheet says at one step.
struct Face {
  std::string title;
  std::vector<std::string> lines;
  std::vector<Action> links;  // under the lines
  Action act;                 // beside Cancel; one that `approves` waits for the lines' end
  bool reading = false;
  bool leaves = false;  // it can't be taken back

  void Say(std::initializer_list<std::string> said) {
    for (const std::string& line : said) {
      if (!line.empty()) lines.push_back(line);
    }
  }
  std::string Digest() const {
    std::string digest = title + "\n" + std::string(act.label) + (leaves ? "\nleaves" : "\n");
    for (const std::string& line : lines) digest += "\n" + line;
    return digest;
  }
};

unsigned long Many(int64_t count) { return static_cast<unsigned long>(count); }

std::string Unsaved(int64_t count) {
  if (count <= 0) return {};
  return Format(TN_("sign_out_unsaved",
                    "{} session has work that isn’t saved. Signing out deletes it.",
                    "{} sessions have work that isn’t saved. Signing out deletes it.",
                    Many(count)),
                CountText(count));
}

// The changes made here that the storage doesn't have: those that wait, and those it didn't take.
std::string UnsavedChanges(int64_t count) {
  if (count <= 0) return {};
  return Format(TN_("sign_out_unsaved_changes",
                    "{} change isn’t in your storage. Signing out deletes it.",
                    "{} changes aren’t in your storage. Signing out deletes them.", Many(count)),
                CountText(count));
}

// "nas · sam-phone · 1 more device"
std::string Others(const Snapshot& now) {
  std::vector<std::string> others;
  for (const std::string& name : ValuesOf(now.other_names))
    others.push_back(SanitizeExternalDisplayText(name));
  if (const int64_t devices = now.more_device_count; devices > 0)
    others.push_back(Format(TN_("sign_out_storage_more_devices", "{} more device",
                                "{} more devices", Many(devices)),
                            CountText(devices)));
  if (const int64_t people = now.more_person_count; people > 0)
    others.push_back(Format(TN_("sign_out_storage_more_people", "{} more person",
                                "{} more people", Many(people)),
                            CountText(people)));
  return InSentence(JoinFacts(others));
}

// What the storage's deletion takes.
std::string Stored(const Snapshot& now) {
  std::vector<std::string> facts;
  if (const int64_t folders = now.folder_count; folders > 0)
    facts.push_back(
        Format(TN_("sign_out_storage_folders", "{} folder", "{} folders", Many(folders)),
               CountText(folders)));
  if (const int64_t mailboxes = now.mailbox_count; mailboxes > 0)
    facts.push_back(
        Format(TN_("sign_out_storage_mailboxes", "{} mailbox", "{} mailboxes", Many(mailboxes)),
               CountText(mailboxes)));
  if (const int64_t vaults = now.vault_count; vaults > 0)
    facts.push_back(Format(TN_("sign_out_storage_vaults", "{} vault of saved logins",
                               "{} vaults of saved logins", Many(vaults)),
                           CountText(vaults)));
  if (now.byte_count > 0) facts.push_back(StoredSize(now.byte_count));
  return JoinFacts(facts);
}

std::string WhereItStays(const Snapshot& now) {
  if (!now.where) return {};
  if (now.where->id == urnet::SidecarStorageWhereHosted)
    return T_("sign_out_storage_hosted",
              "URnetwork keeps your network’s storage. It stays there.");
  if (now.where->holder_name.empty()) return {};
  return Format(T_("sign_out_storage_elsewhere",
                   "Your network’s storage is on {}. It stays there."),
                InSentence(SanitizeExternalDisplayText(now.where->holder_name)));
}

std::string DeviceStays() {
  return T_("sign_out_device_stays",
            "This device can’t leave your network right now. You can still sign out and leave "
            "everything here.");
}

// Where the storage stays behind for now, the next sign-in here has it.
std::string FoundAgain() {
  return T_("sign_out_found_again", "Signing in to this network here again finds everything.");
}

// It didn't go through, or can't now.
void SayFailed(Face& face, const std::string& error, const Acts& acts) {
  const Action leave{T_("sign_out_leave", "Sign out and leave it here"), acts.leave};
  face.act = leave;
  if (error == urnet::SidecarSignOutOffline) {
    face.Say({T_("sign_out_offline",
                 "You’re offline, so this device stays one of your devices. Its keys and what it "
                 "stores stay here, and the next sign-in here finds them. To remove this device, "
                 "sign out while you’re online.")});
  } else if (error == urnet::SidecarSignOutLocked) {
    face.Say({T_("sign_out_unlock_first", "Unlock Burner and Bot first, then sign out."),
              DeviceStays(), FoundAgain()});
  } else if (error == urnet::SidecarSignOutNotHere) {
    // the person's own ur runs the services: this computer stays in its network with it
    face.Say({Format(T_("sign_out_own_ur",
                        "The ur you installed on this computer runs Burner and Bot, so this "
                        "computer stays one of your devices. Its keys and what it stores stay "
                        "here, and ur keeps running. To take this computer out of your network, "
                        "run {}."),
                     InSentence("ur logout"))});
  } else if (error == urnet::SidecarSignOutNotOpen || error == urnet::SidecarSignOutStartOver) {
    face.Say({DeviceStays(), FoundAgain()});
  } else {
    // the services don't answer, so nobody can say what stays, or the sign-out failed
    face.Say({error == urnet::SidecarSignOutNoAnswer
                  ? T_("sign_out_no_answer",
                       "Burner and Bot aren’t answering on this computer. If you sign out now, it "
                       "stays one of your devices, everything stays here, and they may keep "
                       "running.")
                  : T_("sign_out_failed", "You weren’t signed out. Nothing changed. Try again.")});
    face.links.push_back(leave);
    face.act = {T_("try_again", "Try again"), acts.tryAgain};
  }
}

Face FaceOf(const Snapshot& now, const Acts& acts) {
  const std::string& step = now.step_id;
  Face face;
  face.title = T_("sign_out_title", "Sign out?");
  const Action leave{T_("sign_out_leave", "Sign out and leave it here"), acts.leave};
  if (step == urnet::SidecarSignOutStepAsk) {
    face.Say({now.last_device
                  ? T_("sign_out_last_device",
                       "This is your only device, and you have no recovery code. If you sign out, "
                       "you can’t use Burner and Bot on this account again.")
                  : T_("sign_out_device_leaves",
                       "This device leaves your network and its keys are deleted. When you sign in "
                       "here again, another of your devices or your recovery code has to let it "
                       "in."),
              Unsaved(now.unsaved_session_count),
              now.unsaved_id == urnet::SidecarSignOutUnsavedUnknown || now.unread_session_count > 0
                  ? T_("sign_out_unsaved_unknown",
                       "Some sessions couldn’t be checked. They may have work that isn’t saved.")
                  : "",
              UnsavedChanges(now.unsaved_change_count),
              // also beside a count: there may be more
              now.changes_unread
                  ? T_("sign_out_unsaved_changes_unknown",
                       "Changes that aren’t in your storage yet couldn’t be counted. Signing out "
                       "deletes them.")
                  : "",
              WhereItStays(now),
              now.losses_unread
                  ? T_("sign_out_lost_unread",
                       "This device can’t tell whether something will be lost with it, as before "
                       "it was online for the first time.")
                  : ""});
    for (const std::string& loss : InboxLossLines(now.lost_inboxes)) face.Say({loss});
    face.act = {T_("sign_out", "Sign out"), acts.signOut, true};
    face.act.approves = true;
  } else if (step == urnet::SidecarSignOutStepStorage) {
    face.title = T_("sign_out_storage_title", "Delete this network’s storage?");
    // a computer that was removed: others may have used the storage, so it is never called
    // this device's alone, and Export stands before the yes
    if (!now.removed) {
      face.Say({T_("sign_out_storage_own",
                   "Only this device uses this network’s storage. Signing out deletes it for good: "
                   "files, mail, saved logins and sessions. URnetwork has no copy."),
                Stored(now)});
    } else {
      // where only our servers say it was removed, the sentence says whose word it is
      face.Say(
          {now.removed_by_servers
               ? T_("sign_out_storage_removed_servers",
                    "URnetwork says that this device was removed from your network. Its own "
                    "records don’t say so. Signing out deletes the storage on it for good: files, "
                    "mail, saved logins and sessions. URnetwork has no copy. To keep what was "
                    "saved only here, export it first.")
               : T_("sign_out_storage_removed",
                    "This device was removed from your network and still has the storage it kept. "
                    "Signing out deletes it for good: files, mail, saved logins and sessions. "
                    "URnetwork has no copy. To keep what was saved only here, export it first."),
           Stored(now)});
      if (const std::string others = Others(now); !others.empty())
        face.Say({Format(T_("sign_out_storage_removed_others",
                            "Others used this storage too: {}. What they saved only here is "
                            "deleted with it."),
                         others)});
      if (acts.exportStorage)
        face.links.push_back(Action{T_("storage_export", "Export"), acts.exportStorage});
    }
    face.act = {T_("sign_out_storage_delete", "Delete storage and sign out"), acts.deleteStorage,
                true};
    face.act.approves = true;
  } else if (step == urnet::SidecarSignOutStepShared) {
    face.Say({Format(T_("sign_out_storage_shared",
                        "Others use your network’s storage on this device: {}. So this device has "
                        "to stay in your network. You can still sign out and leave everything "
                        "here."),
                     Others(now)),
              T_("sign_out_storage_shared_reach",
                 "They can’t reach it until you sign in again.")});
    if (acts.devices) face.links.push_back(Action{T_("devices", "Devices"), acts.devices});
    face.act = leave;
  } else if (step == urnet::SidecarSignOutStepMoving) {
    face.Say({T_("sign_out_storage_moving",
                 "Your storage is being moved. This device can leave your network once that’s "
                 "finished. You can still sign out and leave everything here."),
              FoundAgain()});
    face.act = leave;
  } else if (step == urnet::SidecarSignOutStepUnreadable) {
    face.Say({T_("sign_out_storage_unreadable",
                 "The storage on this device can’t be read. If you sign out, it stays here, and "
                 "other devices of your network may still need it. Signing in to this network here "
                 "finds it again. Without another device, you need a recovery code to open it.")});
    face.links.push_back(Action{T_("try_again", "Try again"), acts.tryAgain});
    face.act = leave;
    face.act.run = acts.leaveStorage;
  } else if (step == urnet::SidecarSignOutStepFailed) {
    SayFailed(face, now.error_id, acts);
  } else {
    // it finds out what goes, or the sign-out is on its way
    face.leaves = step == urnet::SidecarSignOutStepSigningOut;
    face.reading = !face.leaves;
    face.act = {T_("sign_out", "Sign out"), {}, true, false};
  }
  return face;
}

void Fill(LiveSheet& sheet, const Face& face) {
  // the heading of what waited for its end stands among the words, and stays
  if (sheet.primary()) sheet.SetAccept(*sheet.primary(), {}, true);
  sheet.SetHeading(face.title);
  Gtk::Box& words = sheet.column();
  while (Gtk::Widget* child = words.get_first_child()) words.remove(*child);
  std::string asked;
  for (const std::string& line : face.lines) {
    words.append(*MakeParagraph(line));
    asked += line + "\n";
  }
  if (face.reading) words.append(*MakeSkeletonRows(1));
  for (const Action& link : face.links) {
    auto* button = MakeButton(ButtonKind::Text, link);
    button->set_halign(Gtk::Align::START);
    words.append(*button);
  }
  Action act = face.act;
  if (act.approves) {
    act.approves = false;
    act.run = [&sheet, run = face.act.run] {
      if (sheet.isRead() && run) run();
    };
  }
  sheet.SetFoot(act);
  if (face.act.approves) sheet.SetAccept(*sheet.primary(), asked, true);
  SetButtonBusy(*sheet.primary(), face.leaves);
  sheet.SetHeld(face.leaves);
  if (!asked.empty()) Announce(sheet, asked);
}

}  // namespace

SignOutAsk::SignOutAsk(Gtk::Widget& over, Host& host)
    : over_(over), host_(host), holder_(host.loops(), [this](const auto& now) {
        if (now) {
          Draw(*now);
        } else {
          DrawUnanswered();
        }
      }) {
  // the sign-in ended otherwise: there is nothing left to ask
  state_ = host.signal_state().connect([this] {
    if (start_ && !host_.state().open) End();
  });
}

SignOutAsk::~SignOutAsk() { state_.disconnect(); }

void SignOutAsk::Begin(SignOutStart start) {
  if (start_) {
    if (start.stayed) start.stayed();
    return;
  }
  start_ = std::move(start);
  if (!start_->confirmed) {
    // a press has an answer at once, however long the services take
    Snapshot reading;
    reading.step_id = urnet::SidecarSignOutStepReading;
    Draw(reading);
  }
  Open();
}

void SignOutAsk::Open() {
  holder_.Open(host_.SignOutOpener());
  holder_.SetShown(true);
  Act([confirmed = start_->confirmed](const Controller& c) {
    // this app has the words for a storage that a removed computer still keeps
    c.setShowsRemoved(true);
    if (confirmed) {
      c.askIfAnythingIsLost();
    } else {
      c.ask();
    }
  });
}

void SignOutAsk::Draw(const Snapshot& now) {
  // nothing asked yet, or it is found out without a word
  if (!start_ || now.step_id == urnet::SidecarSignOutStepNone) return;
  if (now.step_id == urnet::SidecarSignOutStepDone) {
    SignedOut();
    return;
  }
  const bool unanswered = now.error_id == urnet::SidecarSignOutNoAnswer && !holder_.snapshot();
  // each yes names what it was given to
  const auto yes = [this, version = now.version](void (Controller::*act)(int64_t) const) {
    return [this, version, act] {
      Act([version, act](const Controller& c) { (c.*act)(version); });
    };
  };
  Acts acts;
  acts.signOut = yes(&Controller::signOut);
  acts.deleteStorage = yes(&Controller::deleteStorageAndSignOut);
  acts.leaveStorage = yes(&Controller::leaveStorageAndSignOut);
  acts.leave = unanswered ? std::function<void()>([this] { SignedOut(); })
                          : yes(&Controller::signOutAndLeave);
  acts.tryAgain = [this, unanswered] {
    if (unanswered) {
      Open();
    } else {
      Act([](const Controller& c) { c.tryAgain(); });
    }
  };
  if (host_.window().showDevices) {
    acts.devices = [this] {
      Stay();
      host_.window().showDevices();
    };
  }
  if (host_.window().showStorage) {
    // it keeps everything, and the page it opens copies it out
    acts.exportStorage = [this] {
      Stay();
      host_.window().showStorage();
    };
  }
  const Face face = FaceOf(now, acts);
  const std::string digest = std::to_string(now.version) + "\n" + face.Digest();
  if (sheet_ && sheet_->get_visible() && shown_ == digest) return;
  if (!sheet_) sheet_ = std::make_unique<LiveSheet>(over_, face.title, [this] { Stay(); });
  shown_ = digest;
  Fill(*sheet_, face);
  if (!sheet_->get_visible()) sheet_->present();
}

// There is no controller to ask.
void SignOutAsk::DrawUnanswered() {
  if (!start_) return;
  Snapshot unanswered;
  unanswered.step_id = urnet::SidecarSignOutStepFailed;
  unanswered.error_id = urnet::SidecarSignOutNoAnswer;
  Draw(unanswered);
}

void SignOutAsk::Stay() {
  if (!start_) return;
  Act([](const Controller& c) { c.cancel(); });
  const SignOutStart start = End();
  if (start.stayed) start.stayed();
}

void SignOutAsk::SignedOut() {
  if (!start_) return;
  const SignOutStart start = End();
  if (start.signedOut) start.signedOut();
}

SignOutStart SignOutAsk::End() {
  SignOutStart start = *std::move(start_);
  start_.reset();
  holder_.Close();
  shown_.clear();
  // a press on it may be what ended it, so it goes once that is over
  if (sheet_) {
    sheet_->Finish();
    PostToMain([sheet = std::shared_ptr<LiveSheet>(std::move(sheet_))] {});
  }
  return start;
}

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
void SignOutAsk::ShowSample(const Snapshot& sample) {
  start_ = SignOutStart{};
  Draw(sample);
}

namespace {

class SignOutPreview : public Screen {
 public:
  SignOutPreview(const ScreenContext& context, const Snapshot& sample)
      : Screen(context, T_("account", "Account")), ask_(*this, context.host) {
    ShowsWithoutSidecar();
    shown_ = signal_map().connect([this, sample] { ask_.ShowSample(sample); });
  }
  ~SignOutPreview() override { shown_.disconnect(); }

 private:
  SignOutAsk ask_;
  sigc::connection shown_;
};

Snapshot Sample(const char* step, const char* error = "") {
  Snapshot now;
  now.version = 1;
  now.step_id = step;
  now.unsaved_id = urnet::SidecarSignOutUnsavedKnown;
  now.error_id = error;
  return now;
}

}  // namespace

void AddSignOutPreviews(Areas& areas) {
  const auto add = [&areas](const char* name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, [sample](const ScreenContext& context) {
                              return Gtk::make_managed<SignOutPreview>(context, sample);
                            }});
  };
  add("sign-out-reading", Sample(urnet::SidecarSignOutStepReading));
  Snapshot ask = Sample(urnet::SidecarSignOutStepAsk);
  ask.unsaved_session_count = 2;
  ask.unread_session_count = 1;
  ask.unsaved_change_count = 3;
  ask.changes_unread = true;
  ask.where = urnet::SidecarStorageWhere{};
  ask.where->id = urnet::SidecarStorageWhereIndexer;
  ask.where->holder_name = "nas";
  add("sign-out", ask);
  ask.last_device = true;
  ask.where->id = urnet::SidecarStorageWhereHosted;
  add("sign-out-last-device", ask);
  Snapshot storage = Sample(urnet::SidecarSignOutStepStorage);
  storage.folder_count = 12;
  storage.mailbox_count = 2;
  storage.vault_count = 1;
  storage.byte_count = 3'400'000'000;
  add("sign-out-storage", storage);
  Snapshot removed = storage;
  removed.removed = true;
  removed.other_names = urnet::StringList{"nas", "sam-phone"};
  removed.more_person_count = 1;
  add("sign-out-storage-removed", removed);
  removed.removed_by_servers = true;
  add("sign-out-storage-removed-servers", removed);
  Snapshot shared = Sample(urnet::SidecarSignOutStepShared);
  shared.other_names =
      urnet::StringList{"nas", "sam-phone", "a-laptop-with-a-long-name-from-the-office"};
  shared.more_device_count = 1;
  shared.more_person_count = 2;
  add("sign-out-shared", shared);
  add("sign-out-moving", Sample(urnet::SidecarSignOutStepMoving));
  add("sign-out-unreadable", Sample(urnet::SidecarSignOutStepUnreadable));
  const char* const failed = urnet::SidecarSignOutStepFailed;
  add("sign-out-offline", Sample(failed, urnet::SidecarSignOutOffline));
  add("sign-out-failed", Sample(failed, urnet::SidecarSignOutFailed));
  add("sign-out-own-ur", Sample(failed, urnet::SidecarSignOutNotHere));
  add("sign-out-no-answer", Sample(failed, urnet::SidecarSignOutNoAnswer));
  add("sign-out-leaving", Sample(urnet::SidecarSignOutStepSigningOut));
}
#endif

}  // namespace urnw::sidecar::account
