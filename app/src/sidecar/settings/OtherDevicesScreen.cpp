// Other devices: those that wait to be let in, the person's others, and taking one away.
// Whether the person still has it, what taking it away undoes, whole, and only then the
// button that does it.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <chrono>
#include <utility>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/LetIn.hpp"
#include "sidecar/account/InboxLoss.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/HiddenTexts.hpp"
#include "sidecar/settings/RemovedAccess.hpp"
#include "sidecar/settings/RemovedDeletions.hpp"
#include "sidecar/settings/Settings.hpp"
#include "sidecar/settings/ToConfirm.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarOtherDevicesViewController;
using Snapshot = urnet::SidecarOtherDevicesSnapshot;
using Device = urnet::SidecarOtherDeviceRow;
using Revocation = urnet::SidecarDeviceRevocation;
using Line = urnet::SidecarRevokeRow;
using WaitingController = urnet::SidecarWaitingDevicesViewController;
using WaitingSnapshot = urnet::SidecarWaitingDevicesSnapshot;
using WaitingDevice = urnet::SidecarWaitingDeviceRow;

std::string DeviceName(const std::string& name) {
  return name.empty() ? T_("remote_harnesses_unnamed", "Unnamed device")
                      : SanitizeExternalDisplayText(name);
}

std::string StateWords(const std::string& state) {
  if (state == urnet::SidecarDevicePending)
    return T_("other_device_pending", "Waiting for another admin");
  if (state == urnet::SidecarDeviceParked) return T_("other_device_park", "Paused until confirmed");
  if (state == urnet::SidecarDeviceRevoked) return T_("other_device_revoked", "Revoked");
  if (state == urnet::SidecarDeviceLive) return T_("other_device_live", "Active");
  return T_("other_device_inactive", "Inactive");
}

std::string OutcomeWords(const std::string& outcome, const std::string& device) {
  if (outcome.empty()) return {};
  const std::string name = InSentence(DeviceName(device));
  if (outcome == urnet::SidecarRevokeOutcomeDone)
    return Format(T_("other_device_done", "{} no longer has access."), name);
  if (outcome == urnet::SidecarRevokeOutcomeCosign)
    return Format(T_("other_device_cosign", "Signed. {} is paused until another admin signs."),
                  name);
  if (outcome == urnet::SidecarRevokeOutcomeSending)
    return Format(T_("other_device_sending", "Signed. The revocation of {} is still being sent."),
                  name);
  return T_("other_device_unknown", "No answer came. Check the list before you try again.");
}

// What came of the notes and settings that the removed device wrote last, "" for nothing to
// say: of those that weren't kept because they are looser, each by its name.
std::string KeptWords(const Snapshot& snapshot) {
  std::string kept;
  if (snapshot.outcome_kept_id == urnet::SidecarRevokeKeptAll) {
    kept = T_("other_device_keep_done", "Its notes and settings are yours now.");
  } else if (snapshot.outcome_kept_id == urnet::SidecarRevokeKeptSaving) {
    kept = T_("other_device_keep_saving", "Its notes and settings are still being saved.");
  } else if (snapshot.outcome_kept_id == urnet::SidecarRevokeKeptNot) {
    kept = T_("other_device_keep_not_now", "Its notes and settings weren’t kept.");
  }
  const auto& again = ValuesOf(snapshot.outcome_set_again);
  if (!again.empty()) {
    kept += (kept.empty() ? "" : "\n") +
            std::string(T_("other_device_set_again",
                           "These settings are looser than yours, so they weren’t kept. Set them "
                           "again if you want them:"));
    for (const std::string& key : again) kept += "\n" + ToConfirmLabel(key);
  }
  return kept;
}

std::string EffectWords(const std::string& effect) {
  if (effect == urnet::SidecarRevokeEffectVoid) return T_("other_device_void", "Stops working");
  if (effect == urnet::SidecarRevokeEffectPark)
    return T_("other_device_park", "Paused until confirmed");
  if (effect == urnet::SidecarRevokeEffectLose)
    return T_("other_device_lose", "May be lost with this device");
  if (effect == urnet::SidecarRevokeEffectReseal)
    return T_("other_device_reseal", "May hold a readable backup. Review this device too.");
  if (effect == urnet::SidecarRevokeEffectKey)
    return T_("other_device_keys_removed", "Keys removed with it");
  return T_("other_device_stands", "Stays in effect");
}

int64_t CountOf(const Revocation& revocation, const std::string& effect) {
  if (effect == urnet::SidecarRevokeEffectVoid) return revocation.void_count;
  if (effect == urnet::SidecarRevokeEffectPark) return revocation.park_count;
  if (effect == urnet::SidecarRevokeEffectLose) return revocation.lose_count;
  if (effect == urnet::SidecarRevokeEffectReseal) return revocation.reseal_count;
  if (effect == urnet::SidecarRevokeEffectKey) return revocation.key_count;
  return revocation.stands_count;
}

// A kind this build has no words for shows its own name.
std::string KindWords(const std::string& kind) {
  if (kind == "device") return T_("device", "Device");
  if (kind == "key") return T_("other_device_key", "Registered key");
  if (kind == "recovery_binding") return T_("other_device_kind_recovery", "Recovery sign-in");
  if (kind == "evs_share") return T_("other_device_kind_share", "Shared folder");
  if (kind == "delegation") return T_("other_device_kind_delegation", "Permission it gave");
  return kind;
}

// The ordinary removal is refused while the network's storage still comes from this device.
bool IsStillMoving(const Revocation& revocation) {
  return revocation.refusal_id == urnet::SidecarCodeRevokeMoving;
}

std::string RefusalWords(const Revocation& revocation) {
  if (IsStillMoving(revocation))
    return Format(T_("other_device_moving",
                     "Your storage is still moving from {}. What hasn’t arrived yet is only there, "
                     "so it can’t be removed now."),
                  InSentence(DeviceName(revocation.device_name)));
  if (revocation.refusal_id == urnet::SidecarCodeRevokeParksSelf)
    return revocation.another_can_revoke
               ? T_("other_device_parks_self_another",
                    "This would pause this device too. Pick a later time if you still had the "
                    "other device then, or remove it from another device.")
               : T_("other_device_parks_self",
                    "This would pause this device too. Pick a later time if you still had the "
                    "other device then.");
  if (revocation.refusal_id == urnet::SidecarCodeRevokeStale)
    return T_("other_device_stale_plan", "Something changed. Check the device list again.");
  if (revocation.refusal_id == urnet::SidecarCodeUnavailable)
    return T_("other_device_unreachable", "Cannot reach the network to check the plan.");
  return revocation.refusal_text.empty()
             ? T_("other_device_refused", "The network did not accept this plan.")
             : revocation.refusal_text;
}

std::string ReasonWords(const std::string& reason) {
  return reason == urnet::SidecarRevokeCompromise
             ? T_("other_device_gone", "Lost or stolen")
             : T_("other_device_removal_ordinary", "Ordinary removal");
}

// The day it was added: when it was last used nobody knows.
std::string AddedText(int64_t atMillis) {
  return atMillis ? Format(T_("approval_device_added", "Added {}"), InSentence(DayText(atMillis)))
                  : std::string();
}

// Why the last press on a device that waits led to no request.
std::string WaitingErrorWords(const std::string& error) {
  if (error == urnet::SidecarWaitingDeviceApproved)
    return T_("team_wait_admitted", "This device is already approved.");
  if (error == urnet::SidecarWaitingDeviceGone)
    return T_("team_wait_gone", "This device is no longer waiting.");
  if (error == urnet::SidecarWaitingDeviceOther)
    return T_("team_wait_other", "An Owner, Admin or IT admin has to approve this device.");
  if (error == urnet::SidecarWaitingDeviceUnproven)
    return T_("waiting_device_not_provable",
              "This device can’t be approved. Sign out there, and sign in again.");
  if (error == urnet::SidecarWaitingDeviceOffline)
    return T_("load_failed", "Couldn't load. Check your connection and try again.");
  return T_("something_went_wrong", "Something went wrong.");
}

int64_t NowMillis() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

std::string TimeText(int64_t millis) { return InOwnDigits(LocalDateTime(millis / 1000)); }

// When the person last had the device: a day and a time, never later than now.
class HeldTimeSheet : public Sheet {
 public:
  HeldTimeSheet(Gtk::Widget& over, int64_t heldAtMillis, std::function<void(int64_t)> picked)
      : Sheet(over, T_("other_device_last_held", "When did you last have this device?")),
        hour_(Gtk::Adjustment::create(0, 0, 23)),
        minute_(Gtk::Adjustment::create(0, 0, 59)) {
    const auto at =
        Glib::DateTime::create_now_local((heldAtMillis ? heldAtMillis : NowMillis()) / 1000);
    calendar_.select_day(at);
    urnw::kit::SetAccessibleLabel(
        calendar_, T_("other_device_last_held", "When did you last have this device?"));
    column().append(calendar_);
    auto* time = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    time->set_halign(Gtk::Align::CENTER);
    time->set_direction(Gtk::TextDirection::LTR);
    const auto two = [](Gtk::SpinButton& spin) {
      spin.signal_output().connect(
          [&spin] {
            const int value = spin.get_value_as_int();
            spin.set_text(InOwnDigits((value < 10 ? "0" : "") + std::to_string(value)));
            return true;
          },
          false);
      // typed in any language's digits, which GTK's own reading refuses; what is no hour
      // or minute leaves the one before
      spin.signal_input().connect(
          [&spin](double& value) -> int {
            const Glib::ustring text = spin.get_text();
            if (text.empty()) return GTK_INPUT_ERROR;
            value = 0;
            for (const gunichar digit : text) {
              if (!g_unichar_isdigit(digit)) return GTK_INPUT_ERROR;
              value = value * 10 + g_unichar_digit_value(digit);
            }
            return true;
          },
          false);
      spin.set_orientation(Gtk::Orientation::VERTICAL);
      spin.set_update_policy(Gtk::SpinButton::UpdatePolicy::IF_VALID);
      spin.set_wrap(true);
    };
    two(hour_);
    two(minute_);
    hour_.set_value(at.get_hour());
    minute_.set_value(at.get_minute());
    time->append(hour_);
    time->append(*Gtk::make_managed<Gtk::Label>(":"));
    time->append(minute_);
    column().append(*time);
    SetFoot({T_("save", "Save"), [this, picked = std::move(picked)] {
               const auto day = calendar_.get_date();
               const auto held = Glib::DateTime::create_local(
                   day.get_year(), day.get_month(), day.get_day_of_month(),
                   hour_.get_value_as_int(), minute_.get_value_as_int(), 0);
               picked(std::min<int64_t>(held.to_unix() * 1000, NowMillis()));
               close();
             }});
    signal_hide().connect([this] { delete this; });
  }

 private:
  Gtk::Calendar calendar_;
  Gtk::SpinButton hour_;
  Gtk::SpinButton minute_;
};

class OtherDevicesScreen : public ListScreen<Controller, Snapshot, Device> {
 public:
  explicit OtherDevicesScreen(const ScreenContext& context)
      : ListScreen(context, T_("other_device_title", "Other devices")),
        plan_(ListWindow::Newest::Top, T_("other_device_title", "Other devices")) {
    head().AddCard(outcome_);
    head().AddCard(thisDevice_);
    waitingTitle_ = head().AddTitle(T_("waiting_for_approval", "Waiting for approval"));
    head().AddCard(waiting_);
    head().AddCard(waitingError_);
    head().AddCard(access_);
    head().AddCard(deletions_);
    head().AddBlock(hidden_);
    // the others have a name of their own only beside these
    devicesTitle_ = head().AddTitle(T_("other_device_title", "Other devices"));
    head().AddBlock(read());
    ShowWaiting(nullptr);
    list().MakeCards([this](Row& row, const Device& device) {
      row.SetTitle(DeviceName(device.name));
      std::string note = AddedText(device.admitted_at_millis);
      if (device.keep_saving) {
        note += "\n" + std::string(T_("other_device_keep_saving",
                                      "Its notes and settings are still being saved."));
      } else if (device.not_kept) {
        note += "\n" + Format(T_("other_device_keep_not",
                                 "The notes and settings from {} weren’t kept, because another "
                                 "removal of it came first."),
                              InSentence(DeviceName(device.name)));
      }
      if (const std::string in = account::LetInText(device.let_in); !in.empty()) note += "\n" + in;
      row.SetNote(note);
      row.SetNoteLines(-1);
      const std::string state =
          device.state_id == urnet::SidecarDeviceLive ? "" : StateWords(device.state_id);
      row.SetSelected(device.key == openKey());
      if (!device.can_revoke) {
        row.SetValue(StateWords(device.state_id));
        row.OnPress({});
        return;
      }
      row.SetGo(state);
      row.OnPress([this, key = device.key] { Act([key](const Controller& c) { c.choose(key); }); });
    });

    // whether the person still has it, and for one that is lost or stolen, since when
    inner().AddCard(refusal_);
    inner().AddCard(ways_);
    reading_ = MakeSkeletonRows(4);
    inner().AddBlock(*reading_);
    question_ = inner().AddTitle({});
    gone_ = inner().AddNote(GoneEffect());
    inner().AddCard(reasons_);
    inner().AddCard(held_);
    notSure_ = inner().AddNote(T_("other_device_not_sure",
                                  "Not sure? Choose the last day you’re certain you had it. What "
                                  "it did after that no longer counts."));

    // what taking it away does
    planHead_.SetUnder(kGapBlock);
    presence_ = planHead_.AddNote(
        T_("other_device_no_key_here",
           "This needs a presence check, and this device has no key for it. Use another device."));
    // files that nobody opens any more afterwards, before all else of the plan
    lossTitle_ =
        planHead_.AddTitle(T_("other_device_files_title", "These files would no longer open"));
    lossBody_ = planHead_.AddNote(
        T_("other_device_files_body",
           "This device brought them in when its storage moved to us. If it was already lost or "
           "stolen then, nobody can open them any more, on any device. That can’t be undone."));
    planHead_.AddCard(loss_);
    lossHint_ = planHead_.AddNote({});
    planHead_.AddCard(lossWay_);
    // asked before the device goes, and answered by nobody else
    keepTitle_ = planHead_.AddTitle({});
    keepLine_ = planHead_.AddNote({});
    planHead_.AddCard(keepUnread_);
    planHead_.AddCard(keep_);
    planHead_.AddCard(facts_);
    cosign_ = planHead_.AddNote(T_("other_device_admin_approval",
                                   "Another admin must approve. Until then the device would be "
                                   "paused and receive nothing new."));
    lost_ = planHead_.AddNote(LostEffect());
    // no other device had that sign-in, so only the company can end it
    planHead_.AddNote(T_("plans_lost_device",
                         "If you signed in to ChatGPT or Grok on this device, also remove "
                         "URnetwork in that account’s settings."));
    signsOut_ = planHead_.AddNote({});
    plan_.SetHead(planHead_);
    plan_.failed = T_("other_device_plan_failed", "Couldn’t load more.");
    plan_.onOlder = [this] { Act([](const Controller& c) { c.loadMorePlan(); }); };
    plan_.onNewer = [this] { Act([](const Controller& c) { c.loadPlanBefore(); }); };
    plan_.MakeCards([this](Row& row, const Line& line) { DrawLine(row, line); },
                    [this](const Line& line) { return effects_[line.effect_id]; });

    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openOtherDevicesViewController(api);
    });
    waitingHolder_ = &Hold<WaitingController, WaitingSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openWaitingDevicesViewController(api);
        },
        [this](const WaitingSnapshot* waiting) { ShowWaiting(waiting); });
    hiddenTexts_ = &Hold<HiddenTextsController, HiddenTextsSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openHiddenTextsViewController(api, "");
        },
        [this](const HiddenTextsSnapshot* hidden) { ShowHidden(hidden); });
    Hold<RemovedDeletionsController, RemovedDeletionsSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openRemovedDeletionsViewController(api);
        },
        [this](const RemovedDeletionsSnapshot* deletions) { ShowDeletions(deletions); });
  }

  // What removed devices erased of the conversations, on its own page too.
  void ShowHidden(const HiddenTextsSnapshot* snapshot) {
    hidden_.Show(
        snapshot, true, [this] { context().open(Route{kHiddenTexts}); },
        [this] {
          if (hiddenTexts_)
            hiddenTexts_->Act([](const HiddenTextsController& c) { c.refresh(); });
        });
  }

  // What removed devices had deleted, which waits for the person's answer on its own page.
  void ShowDeletions(const RemovedDeletionsSnapshot* snapshot) {
    deletions_.Show(snapshot, true, [this] { context().open(Route{kRemovedDeletions}); });
  }

  // The devices that wait, which have a controller of their own. Whose one is nobody has
  // signed, so its row doesn't say: the request's page does, with the number.
  void ShowWaiting(const WaitingSnapshot* snapshot) {
    const std::vector<WaitingDevice> none;
    const std::vector<WaitingDevice>& devices = snapshot ? ValuesOf(snapshot->rows) : none;
    const std::string opening = snapshot ? snapshot->opening_key : std::string();
    std::vector<std::string> keys;
    for (const WaitingDevice& device : devices) keys.push_back(device.key);
    waiting_.Show(keys, [&](Row& row, size_t index) {
      const WaitingDevice& device = devices[index];
      row.SetTitle(DeviceName(device.name));
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({device.browser ? T_("waiting_device_browser", "Browser") : "",
                             AddedText(device.created_at_millis)}));
      row.SetGo({});
      row.SetBusy(device.key == opening);
      row.OnPress(opening.empty() ? std::function<void()>([this, key = device.key] {
        ActOnWaiting([key](const WaitingController& c) { c.open(key); });
      })
                                  : std::function<void()>());
    });
    const bool failed = snapshot && !snapshot->error_id.empty();
    waitingError_.Show(failed ? Format(T_("waiting_device_says", "{0}: {1}"),
                                       InSentence(DeviceName(snapshot->error_name)),
                                       WaitingErrorWords(snapshot->error_id))
                              : std::string(),
                       Action{T_("dismiss", "Dismiss"), [this] {
                                ActOnWaiting([](const WaitingController& c) { c.shown(); });
                              }});
    waitingTitle_->set_visible(!devices.empty() || failed);
    devicesTitle_->set_visible(!devices.empty() || failed);

    const std::string approval = snapshot ? snapshot->approval_id : std::string();
    if (approval == approval_) return;
    approval_ = approval;
    if (approval.empty()) return;
    // told before the page goes, so that coming back doesn't open it again
    ActOnWaiting([](const WaitingController& c) { c.shown(); });
    context().open({account::kDeviceApproval, approval + "/" + snapshot->approval_key});
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    // the answer to an alarm that the page was opened for, once: at its plan, which asks again
    if (const size_t cut = route().argument.find('/');
        snapshot && cut != std::string::npos && !std::exchange(answered_, true)) {
      Act([alarm = route().argument.substr(0, cut),
           device = route().argument.substr(cut + 1)](const Controller& c) {
        c.chooseAlarm(alarm, device);
      });
    }
    ShowRows(snapshot, {T_("other_devices_none", "No other devices."),
                        T_("manage_devices_load_failed", "Couldn't load your devices.")});
    const std::string in =
        snapshot ? account::LetInText(snapshot->this_let_in) : std::string();
    thisDevice_.Show(in.empty() ? std::vector<std::string>{} : std::vector<std::string>{"this"},
                     [&in](Row& row, size_t) {
                       row.SetTitle(T_("manage_devices_this_device", "This device"));
                       row.SetNoteLines(-1);
                       row.SetNote(in);
                     });
    std::string outcome =
        snapshot ? OutcomeWords(snapshot->outcome_id, snapshot->outcome_name) : std::string();
    if (const std::string kept = outcome.empty() ? std::string() : KeptWords(*snapshot);
        !kept.empty())
      outcome += "\n" + kept;
    if (!outcome.empty() && snapshot->outcome_still_signed_in)
      outcome += std::string("\n") +
                 T_("other_device_still_signed_in",
                    "It’s still signed in to URnetwork, and this device can’t end that. In an app "
                    "that’s signed in to this account, go to Account > Sessions and sign it out.");
    outcome_.Show(outcome,
                  Action{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissOutcome(); }); }});
    ShowAccess(snapshot);
    if (!snapshot || !snapshot->revocation) {
      device_.clear();
      ShowFoot({});
      CloseInner();
      return;
    }
    const Revocation& revocation = *snapshot->revocation;
    device_ = revocation.device_key;
    title_ = DeviceName(revocation.device_name);
    const std::string& step = revocation.step_id;
    revoking_ = step == urnet::SidecarRevokeStepRevoking;
    if (step == urnet::SidecarRevokeStepPlan || revoking_) {
      ShowPlan(revocation);
      return;
    }
    const bool refused = step == urnet::SidecarRevokeStepRefused;
    const bool asks = step == urnet::SidecarRevokeStepReason;
    reading_->set_visible(!refused && !asks);
    // the same question to this device has the same answer
    std::optional<Action> again;
    if (revocation.refusal_id != urnet::SidecarCodeRevokeParksSelf) {
      again = Action{T_("retry", "Retry"),
                     [this] { Act([](const Controller& c) { c.previewAgain(); }); }};
    }
    refusal_.Show(refused ? RefusalWords(revocation) : "", again);
    ShowWays(refused && IsStillMoving(revocation));
    ShowReason(revocation, asks);
    OpenInner(device_, title_, Leave());
  }

 private:
  std::function<void()> Leave() {
    return [this] { Act([](const Controller& c) { c.back(); }); };
  }

  static std::string GoneEffect() {
    return T_("other_device_compromise_effect",
              "What it did since you last had it no longer counts.");
  }

  void ActOnWaiting(std::function<void(const WaitingController&)> act) {
    if (waitingHolder_) waitingHolder_->Act(std::move(act));
  }

  // What the person can do about a device that their storage still comes from: go on without
  // it, or remove it as lost or stolen, which always works and asks since when.
  void ShowWays(bool shown) {
    ways_.Show(shown ? std::vector<std::string>{"without", "gone"} : std::vector<std::string>{},
               [this](Row& row, size_t index) {
                 row.ShowWhole();
                 row.SetNoteLines(-1);
                 row.SetGo();
                 if (index == 0) {
                   row.SetTitle(T_("storage_move_lost_go_on", "Continue without it"));
                   row.SetNote(Format(
                       T_("storage_move_lost_gone",
                          "What was only on {} is gone: mail, sessions and files that no other "
                          "device of yours has."),
                       InSentence(title_)));
                   row.OnPress([this] { context().open(Route{"ST7"}); });
                   return;
                 }
                 row.SetTitle(T_("other_device_gone", "Lost or stolen"));
                 row.SetNote(GoneEffect());
                 row.OnPress([this] {
                   Act([](const Controller& c) {
                     c.back();
                     c.answer(urnet::SidecarRevokeCompromise);
                   });
                 });
               });
  }

  // What removed devices may still sign in to, all of it seen to in Connected services: here
  // how many there are, or that it couldn't be read.
  void ShowAccess(const Snapshot* snapshot) {
    const RemovedAccessBody body =
        snapshot ? RemovedAccessBodyOf(snapshot->replaces_read) : RemovedAccessBody::None;
    const size_t count =
        body == RemovedAccessBody::Listed ? ValuesOf(snapshot->replaces).size() : 0;
    const bool shown = body == RemovedAccessBody::Unread || count > 0;
    access_.Show(shown ? std::vector<std::string>{"access"} : std::vector<std::string>{},
                 [this, count](Row& row, size_t) {
                   row.SetTitle(RemovedAccessTitle());
                   row.ShowWhole();
                   row.SetNoteLines(-1);
                   row.SetNote(count > 0 ? RemovedAccessIntro() : RemovedAccessUnread());
                   row.SetGo(count > 0 ? CountText(static_cast<int64_t>(count)) : std::string());
                   row.OnPress([this] { this->context().open(Route{"connected_services"}); });
                 });
  }

  // The controller holds the answers: none is chosen before the person gives it. Of a device
  // that already went the ordinary way only the time is left to ask.
  void ShowReason(const Revocation& revocation, bool asks) {
    question_->set_text(revocation.removed
                            ? T_("other_device_was_gone", "It was lost or stolen")
                            : T_("other_device_question", "Do you still have this device?"));
    question_->set_visible(asks);
    gone_->set_visible(asks && revocation.removed);
    const std::vector<std::string> reasons = {urnet::SidecarRevokeCompromise,
                                              urnet::SidecarRevokeLost};
    reasons_.Show(
        asks && !revocation.removed ? reasons : std::vector<std::string>{},
        [&](Row& row, size_t index) {
          row.SetTitle(index == 0 ? T_("other_device_gone", "Lost or stolen")
                                  : T_("other_device_have", "I still have it"));
          row.ShowWhole();
          row.SetNoteLines(-1);
          row.SetNote(index == 0 ? GoneEffect() : LostEffect());
          row.SetChoice(reasons[index] == revocation.reason_id);
          row.OnPress([this, id = reasons[index]] {
            Act([id](const Controller& c) { c.answer(id); });
          });
        });
    const bool gone = asks && revocation.reason_id == urnet::SidecarRevokeCompromise;
    const int64_t heldAt = revocation.held_at_millis;
    held_.Show(gone ? std::vector<std::string>{"held"} : std::vector<std::string>{},
               [this, heldAt](Row& row, size_t) {
                 row.SetTitle(T_("other_device_last_held", "When did you last have this device?"));
                 row.ShowWhole();
                 row.SetGo(heldAt ? TimeText(heldAt) : std::string());
                 row.OnPress([this, heldAt] { PickTime(heldAt); });
               });
    notSure_->set_visible(gone);
    if (!asks) {
      ShowFoot({});
      return;
    }
    ShowFoot({{ButtonKind::Primary,
               {T_("continue_txt", "Continue"),
                [this] { Act([](const Controller& c) { c.preview(0); }); }, false,
                revocation.can_preview}}});
  }

  void PickTime(int64_t heldAt) {
    auto* sheet =
        new HeldTimeSheet(*this, heldAt, [this, alive = alive(), device = device_](int64_t held) {
          // of the device it was asked for, and no other
          if (alive.expired() || device_ != device) return;
          Act([held](const Controller& c) { c.setHeldAt(held); });
        });
    sheet->present();
  }

  static std::string LostEffect() {
    return T_("other_device_lost_effect",
              "The device will receive nothing new and cannot act for you. It keeps what it "
              "already downloaded.");
  }

  // "Keep the notes and settings from it?": neither answer is chosen for the person, and the
  // controller lets nobody revoke before there is one.
  void ShowKeep(const Revocation& revocation) {
    const bool asks = revocation.asks_keep;
    const std::string name = InSentence(DeviceName(revocation.device_name));
    keepTitle_->set_visible(asks);
    keepLine_->set_visible(asks && !revocation.keep_unread);
    if (asks) {
      keepTitle_->set_text(
          Format(T_("other_device_keep_question", "Keep the notes and settings from {}?"), name));
      keepLine_->set_text(
          Format(T_("other_device_keep_line",
                    "It last changed them {}. Once it’s removed, they no longer count unless you "
                    "keep them."),
                 InSentence(TimeText(revocation.keep_at_millis))));
    }
    keepUnread_.Show(
        asks && revocation.keep_unread
            ? Format(T_("other_device_keep_unread",
                        "The notes and settings from {} couldn’t be read, so they can’t be kept "
                        "now. Try again, or remove it without them."),
                     name)
            : std::string(),
        Action{T_("try_again", "Try again"),
               [this] { Act([](const Controller& c) { c.previewAgain(); }); }, false, !revoking_});
    std::vector<std::string> answers;
    if (asks && !revocation.keep_unread) answers.push_back(urnet::SidecarRevokeKeepAll);
    if (asks) answers.push_back(urnet::SidecarRevokeKeepLeave);
    keep_.Show(answers, [&](Row& row, size_t i) {
      const bool keeps = answers[i] == urnet::SidecarRevokeKeepAll;
      row.ShowWhole();
      row.SetTitle(keeps ? T_("other_device_keep_yes", "Keep")
                         : T_("other_device_keep_no", "Don’t keep"));
      row.SetNoteLines(-1);
      row.SetNote(keeps ? std::string()
                        : std::string(T_("other_device_keep_no_line",
                                         "They stay in the history, and nothing uses them.")));
      row.SetChoice(answers[i] == revocation.keep_id);
      row.OnPress([this, answer = answers[i]] {
        Act([answer](const Controller& c) { c.setKeep(answer); });
      });
      row.set_sensitive(!revoking_);
    });
  }

  // What opens on no device any more once this plan is signed: how much of it, and what the
  // person can still do about it. Of an alarm's device no later time is named, since the
  // device may be somebody else's.
  void ShowLoss(const Revocation& revocation) {
    const bool loses = !revocation.loss_id.empty();
    const bool later = loses && revocation.loss_hint_id == urnet::SidecarRevokeLossHintLater;
    FactsCard::Facts lost;
    const auto add = [&lost](const Glib::ustring& name, int64_t count) {
      if (0 < count) lost.emplace_back(name, CountText(count));
    };
    if (loses) {
      add(T_("other_device_files_projects", "Projects"), revocation.lost_project_count);
      add(T_("other_device_files_vaults", "Vaults"), revocation.lost_vault_count);
      add(T_("other_device_files_other", "Agents, programs and mail"),
          revocation.lost_other_count);
    }
    loss_.Show(lost);
    lossTitle_->set_visible(loses);
    lossBody_->set_visible(loses);
    std::string hint;
    if (later) {
      hint = Format(T_("other_device_files_keep",
                       "Did you still have it after the move? Then choose {} or later, and all of "
                       "them still open."),
                    InSentence(TimeText(revocation.keeps_from_millis)));
    } else if (loses && revocation.loss_hint_id == urnet::SidecarRevokeLossHintForeign) {
      hint = T_("other_device_files_foreign",
                "If you didn’t add this device, these aren’t your files.");
    }
    lossHint_->set_text(hint);
    lossHint_->set_visible(!hint.empty());
    lossWay_.Show(later ? std::vector<std::string>{"time"} : std::vector<std::string>{},
                  [this](Row& row, size_t) {
                    row.ShowWhole();
                    row.SetTitle(T_("other_device_files_choose", "Choose another time"));
                    row.SetGo();
                    row.OnPress([this] { Act([](const Controller& c) { c.back(); }); });
                    row.set_sensitive(!revoking_);
                  });
  }

  void ShowPlan(const Revocation& revocation) {
    ShowLoss(revocation);
    ShowKeep(revocation);
    const bool used = revocation.reason_id == urnet::SidecarRevokeCompromise;
    FactsCard::Facts facts = {
        {T_("approval_field_reason", "Reason"), ReasonWords(revocation.reason_id)}};
    if (used)
      facts.emplace_back(T_("other_device_last_held", "When did you last have this device?"),
                         TimeText(revocation.held_at_millis));
    if (revocation.since_at_millis) {
      facts.emplace_back(T_("other_device_undone_from", "No longer counts from"),
                         TimeText(revocation.since_at_millis));
    }
    if (revocation.signature_count > 1) {
      facts.emplace_back(T_("other_device_signatures", "Signatures required"),
                         CountText(revocation.signature_count));
    }
    if (revocation.asks_presence) {
      facts.emplace_back(T_("approval_field_confirm", "Confirmation"),
                         T_("other_device_presence_required", "Presence check required"));
    }
    facts_.Show(facts);
    presence_->set_visible(revocation.no_presence);
    cosign_->set_visible(revocation.signature_count > 1);
    lost_->set_visible(!used);
    signs_ = SignsOutText(revocation.sign_out_hint_id);
    signsOut_->set_text(signs_);
    signsOut_->set_visible(!signs_.empty());
    // each effect with how much it reaches, over its rows
    for (const char* effect : {urnet::SidecarRevokeEffectVoid, urnet::SidecarRevokeEffectPark,
                               urnet::SidecarRevokeEffectLose, urnet::SidecarRevokeEffectReseal,
                               urnet::SidecarRevokeEffectStands, urnet::SidecarRevokeEffectKey}) {
      effects_[effect] = JoinFacts({EffectWords(effect), CountText(CountOf(revocation, effect))});
    }
    if (revocation.list) plan_.ShowRows(*revocation.list, revocation.rows);
    if (drawnRevoking_ != revoking_) {
      drawnRevoking_ = revoking_;
      plan_.RedrawRows();
    }
    ShowFoot({{ButtonKind::Primary,
               {RevokeAct(revocation.loss_id),
                [this, version = revocation.version, removed = revocation.removed,
                 loss = revocation.loss_id] { AskRevoke(version, removed, loss); },
                true,
                revocation.can_revoke},
               revoking_}});
    OpenInner(device_, title_, Leave(), &plan_);
  }

  void DrawLine(Row& row, const Line& line) {
    if (line.effect_id == urnet::SidecarRevokeEffectLose) {
      const std::string what =
          line.kind_id == urnet::SidecarRevokeKindMoved ? urnet::SidecarInboxKindMoved
                                                        : line.inbox_id;
      row.SetTitle(account::InboxLossName(what, line.name));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(account::InboxLossWords(what, line.keys_id));
      row.SetValue({});
      row.OnPress({});
      row.set_sensitive(!revoking_);
      return;
    }
    const std::string kind = KindWords(line.kind_id);
    row.SetTitle(line.name.empty() ? kind : SanitizeExternalDisplayText(line.name));
    row.ShowWhole();
    row.SetNote(line.name.empty() ? line.id_text : kind);
    if (line.can_choose) {
      row.SetSwitch(line.on, [this, key = line.key](bool on) {
        Act([key, on](const Controller& c) { c.setKeyOn(key, on); });
      });
    } else {
      row.SetValue({});
      row.OnPress({});
    }
    row.set_sensitive(!revoking_);
  }

  // Named by what it does, where files go with the device.
  static std::string RevokeAct(const std::string& loss) {
    return loss.empty() ? T_("agent_prefs_revoke", "Revoke")
                        : T_("other_device_files_confirm", "Remove it and lose these files");
  }

  void AskRevoke(int64_t version, bool removed, const std::string& loss) {
    if (!loss.empty()) {
      Confirm(*this,
              {T_("other_device_files_title", "These files would no longer open"),
               T_("other_device_files_body",
                  "This device brought them in when its storage moved to us. If it was already "
                  "lost or stolen then, nobody can open them any more, on any device. That can’t "
                  "be undone."),
               RevokeAct(loss), true},
              // of the counts the person read: another loss has another id, and is refused
              [this, version, loss] {
                Act([version, loss](const Controller& c) { c.revokeLosing(version, loss); });
              });
      return;
    }
    Confirm(*this,
            {removed ? std::string(T_("other_device_was_gone", "It was lost or stolen"))
                     : Format(T_("other_device_confirm", "Revoke {}?"), InSentence(title_)),
             (removed ? GoneEffect()
                      : std::string(T_("other_device_confirm_body",
                                       "This can’t be undone. To use the device again, it has to "
                                       "be added anew."))) +
                 (signs_.empty() ? "" : "\n") + signs_,
             T_("agent_prefs_revoke", "Revoke"), true},
            // the version of the plan the person read
            [this, version] { Act([version](const Controller& c) { c.revoke(version); }); });
  }

  bool answered_ = false;  // the alarm that the page was opened for
  std::string device_;  // the open one's key
  std::string title_;
  bool revoking_ = false;
  bool drawnRevoking_ = false;

  MessageCard outcome_;
  KeyedGroup thisDevice_;  // what let this one in
  KeyedGroup access_;
  RemovedDeletionsRow deletions_;
  HiddenTextsDoor hidden_;
  ControllerHolder<HiddenTextsController, HiddenTextsSnapshot>* hiddenTexts_ = nullptr;
  Gtk::Label* waitingTitle_ = nullptr;
  KeyedGroup waiting_;
  MessageCard waitingError_;
  Gtk::Label* devicesTitle_ = nullptr;
  ControllerHolder<WaitingController, WaitingSnapshot>* waitingHolder_ = nullptr;
  std::string approval_;  // the request whose page was opened

  MessageCard refusal_;
  KeyedGroup ways_;
  Gtk::Widget* reading_ = nullptr;
  Gtk::Label* question_ = nullptr;
  Gtk::Label* gone_ = nullptr;
  KeyedGroup reasons_;
  KeyedGroup held_;
  Gtk::Label* notSure_ = nullptr;

  Column planHead_;
  Gtk::Label* presence_ = nullptr;
  Gtk::Label* lossTitle_ = nullptr;
  Gtk::Label* lossBody_ = nullptr;
  FactsCard loss_;
  Gtk::Label* lossHint_ = nullptr;
  KeyedGroup lossWay_;
  Gtk::Label* keepTitle_ = nullptr;
  Gtk::Label* keepLine_ = nullptr;
  MessageCard keepUnread_;
  KeyedGroup keep_;
  FactsCard facts_;
  Gtk::Label* cosign_ = nullptr;
  Gtk::Label* lost_ = nullptr;
  Gtk::Label* signsOut_ = nullptr;
  std::string signs_;  // whether removing it signs the app on it out too
  std::map<std::string, Glib::ustring> effects_;
  WindowedList<Line> plan_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  urnet::SidecarOtherDeviceRowList rows;
  const auto add = [&rows](const char* key, const char* name, const char* state, bool can) {
    Device device;
    device.key = key;
    device.name = name;
    device.state_id = state;
    device.can_revoke = can;
    device.admitted_at_millis = 1'766'000'000'000;
    rows.push_back(device);
  };
  add("1", "sam-phone", urnet::SidecarDeviceLive, true);
  add("2", "nas", urnet::SidecarDeviceLive, true);
  add("3", "travel-laptop-with-a-long-name-from-the-office", urnet::SidecarDeviceParked, true);
  add("4", "", urnet::SidecarDevicePending, false);
  // it went the ordinary way, and can still be reported as lost or stolen
  add("5", "old-phone", urnet::SidecarDeviceRevoked, true);
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}

Snapshot SampleStep(const char* step, const char* reason) {
  Snapshot snapshot = Sample();
  snapshot.revocation = Revocation{};
  Revocation& revocation = *snapshot.revocation;
  revocation.version = 7;
  revocation.device_key = "1";
  revocation.device_name = "sam-phone";
  revocation.step_id = step;
  revocation.reason_id = reason;
  revocation.held_at_millis = 1'765'900'000'000;
  revocation.can_preview = revocation.can_revoke = true;
  revocation.signature_count = 1;
  return snapshot;
}

WaitingSnapshot SampleWaiting() {
  WaitingSnapshot waiting;
  waiting.rows = urnet::SidecarWaitingDeviceRowList{};
  for (const auto& [key, name] :
       {std::pair{"11", "sam-laptop"}, {"12", "a-new-phone-with-a-long-name-from-the-office"},
        {"13", ""}}) {
    WaitingDevice device;
    device.key = key;
    device.name = name;
    device.created_at_millis = 1'766'000'000'000;
    device.browser = key == std::string("13");
    waiting.rows->push_back(device);
  }
  return waiting;
}
#endif

}  // namespace

void AddOtherDevices(Areas& areas) {
  areas.AddScreen("other_devices", MakesScreen<OtherDevicesScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<OtherDevicesScreen>(sample)});
  };
  add("devices", Sample());
  Snapshot access = Sample();
  access.replaces_read = SampleRead<urnet::SidecarReadState>("content");
  access.replaces = urnet::SidecarConnectionReplaceList(3);
  add("devices-removed-access", access);
  access.replaces_read = SampleRead<urnet::SidecarReadState>("failed");
  access.replaces.reset();
  add("devices-removed-access-unread", access);
  const auto addWaiting = [&areas](const std::string& name, const WaitingSnapshot& waiting) {
    areas.AddPreview(name, {Section::Account, {}, [waiting](const ScreenContext& context) {
                              auto* screen = Gtk::make_managed<OtherDevicesScreen>(context);
                              screen->ShowSample(Sample());
                              screen->ShowWaiting(&waiting);
                              return screen;
                            }});
  };
  addWaiting("devices-waiting", SampleWaiting());
  WaitingSnapshot opening = SampleWaiting();
  opening.opening_key = "11";
  addWaiting("devices-waiting-opening", opening);
  WaitingSnapshot unproven = SampleWaiting();
  unproven.error_id = urnet::SidecarWaitingDeviceUnproven;
  unproven.error_name = "sam-laptop";
  addWaiting("devices-waiting-refused", unproven);
  Snapshot question = SampleStep(urnet::SidecarRevokeStepReason, "");
  question.revocation->can_preview = false;
  question.revocation->held_at_millis = 0;
  add("device-question", question);
  Snapshot removed =
      SampleStep(urnet::SidecarRevokeStepReason, urnet::SidecarRevokeCompromise);
  removed.revocation->removed = true;
  removed.revocation->can_preview = false;
  removed.revocation->held_at_millis = 0;
  add("device-was-gone", removed);
  add("device-reason", SampleStep(urnet::SidecarRevokeStepReason, urnet::SidecarRevokeCompromise));
  Snapshot plan = SampleStep(urnet::SidecarRevokeStepPlan, urnet::SidecarRevokeCompromise);
  plan.revocation->asks_presence = true;
  plan.revocation->signature_count = 2;
  plan.revocation->since_at_millis = 1'765'900'000'000;
  plan.revocation->void_count = 2;
  plan.revocation->key_count = 1;
  urnet::SidecarRevokeRowList lines;
  for (const auto& [name, effect, kind] :
       {std::tuple{"added-by-it", urnet::SidecarRevokeEffectVoid, "device"},
        {"", urnet::SidecarRevokeEffectVoid, "delegation"},
        {"Laptop key", urnet::SidecarRevokeEffectKey, "key"}}) {
    Line line;
    line.key = std::string(effect) + kind;
    line.effect_id = effect;
    line.kind_id = kind;
    line.name = name;
    line.id_text = "a81f27c0-88f1-4a4f";
    line.can_choose = std::string(effect) == "key";
    lines.push_back(line);
  }
  SampleRows(plan.revocation->list, plan.revocation->rows, std::move(lines));
  add("device-plan", plan);
  plan.revocation->loss_id = "1";
  plan.revocation->loss_hint_id = urnet::SidecarRevokeLossHintLater;
  plan.revocation->lost_project_count = 12;
  plan.revocation->lost_other_count = 3;
  plan.revocation->keeps_from_millis = 1'765'950'000'000;
  add("device-loses", plan);
  plan.revocation->loss_hint_id = urnet::SidecarRevokeLossHintForeign;
  plan.revocation->lost_vault_count = 1;
  add("device-loses-alarm", plan);
  // the sdk's "lost" is a device that the person still has, which alone is asked about; one
  // that is lost or stolen is its "compromise"
  Snapshot keep = SampleStep(urnet::SidecarRevokeStepPlan, urnet::SidecarRevokeLost);
  keep.revocation->asks_keep = true;
  keep.revocation->keep_at_millis = 1'765'900'000'000;
  keep.revocation->can_revoke = false;
  SampleRows(keep.revocation->list, keep.revocation->rows, urnet::SidecarRevokeRowList{});
  add("device-keep", keep);
  keep.revocation->keep_unread = true;
  keep.revocation->keep_id = urnet::SidecarRevokeKeepLeave;
  keep.revocation->can_revoke = true;
  add("device-keep-unread", keep);
  Snapshot kept = Sample();
  kept.outcome_id = urnet::SidecarRevokeOutcomeDone;
  kept.outcome_name = "sam-phone";
  kept.outcome_kept_id = urnet::SidecarRevokeKeptAll;
  kept.outcome_set_again = std::vector<std::string>{urnet::SidecarSettingApprovals,
                                                    urnet::SidecarSettingModelsAllow};
  add("device-kept", kept);
  Snapshot refused = SampleStep(urnet::SidecarRevokeStepRefused, urnet::SidecarRevokeLost);
  refused.revocation->refusal_id = urnet::SidecarCodeRevokeStale;
  add("device-refused", refused);
  Snapshot parks = SampleStep(urnet::SidecarRevokeStepRefused, urnet::SidecarRevokeCompromise);
  parks.revocation->refusal_id = urnet::SidecarCodeRevokeParksSelf;
  parks.revocation->another_can_revoke = true;
  add("device-refused-here", parks);
  Snapshot moving = SampleStep(urnet::SidecarRevokeStepRefused, urnet::SidecarRevokeLost);
  moving.revocation->refusal_id = urnet::SidecarCodeRevokeMoving;
  add("device-refused-moving", moving);
#endif
}

}  // namespace urnw::sidecar::settings
