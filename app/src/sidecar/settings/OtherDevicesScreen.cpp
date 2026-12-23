// Other devices: the person's others, and taking one away. Why it goes, what that
// undoes, whole, and only then the button that does it.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <chrono>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarOtherDevicesViewController;
using Snapshot = urnet::SidecarOtherDevicesSnapshot;
using Device = urnet::SidecarOtherDeviceRow;
using Revocation = urnet::SidecarDeviceRevocation;
using Line = urnet::SidecarRevokeRow;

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

std::string EffectWords(const std::string& effect) {
  if (effect == urnet::SidecarRevokeEffectVoid) return T_("other_device_void", "Stops working");
  if (effect == urnet::SidecarRevokeEffectPark)
    return T_("other_device_park", "Paused until confirmed");
  if (effect == urnet::SidecarRevokeEffectReseal)
    return T_("other_device_reseal", "May hold a readable backup. Review this device too.");
  if (effect == urnet::SidecarRevokeEffectKey)
    return T_("other_device_keys_removed", "Keys removed with it");
  return T_("other_device_stands", "Stays in effect");
}

int64_t CountOf(const Revocation& revocation, const std::string& effect) {
  if (effect == urnet::SidecarRevokeEffectVoid) return revocation.void_count;
  if (effect == urnet::SidecarRevokeEffectPark) return revocation.park_count;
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

std::string RefusalWords(const Revocation& revocation) {
  if (revocation.refusal_id == urnet::SidecarCodeRevokeParksSelf)
    return T_("other_device_parks_self",
              "This would pause this device too. Pick a later time if you still had the other "
              "device then, choose “It’s lost”, or use another device to revoke it.");
  if (revocation.refusal_id == urnet::SidecarCodeRevokeStale)
    return T_("other_device_stale_plan", "Something changed. Check the device list again.");
  if (revocation.refusal_id == urnet::SidecarCodeUnavailable)
    return T_("other_device_unreachable", "Cannot reach the network to check the plan.");
  return revocation.refusal_text.empty()
             ? T_("other_device_refused", "The network did not accept this plan.")
             : revocation.refusal_text;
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
    head().AddBlock(read());
    list().MakeCards([this](Row& row, const Device& device) {
      row.SetTitle(DeviceName(device.name));
      row.SetNote(device.changed_at_millis
                      ? Format(T_("bot_sessions_last_active", "Last active {}"),
                               InSentence(AgoText(device.changed_at_millis)))
                      : std::string());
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

    // why, and for a device someone may have used, since when
    inner().AddCard(refusal_);
    reading_ = MakeSkeletonRows(4);
    inner().AddBlock(*reading_);
    inner().AddCard(reasons_);
    inner().AddCard(held_);

    // what taking it away does
    planHead_.SetUnder(kGapBlock);
    presence_ = planHead_.AddNote(
        T_("other_device_no_key_here",
           "This needs a presence check, and this device has no key for it. Use another device."));
    planHead_.AddCard(facts_);
    cosign_ = planHead_.AddNote(T_("other_device_admin_approval",
                                   "Another admin must approve. Until then the device would be "
                                   "paused and receive nothing new."));
    lost_ = planHead_.AddNote(T_("other_device_lost_effect",
                                 "The device will receive nothing new and cannot act for you. It "
                                 "keeps what it already downloaded."));
    plan_.SetHead(planHead_);
    plan_.failed = T_("other_device_plan_failed", "Couldn’t load more.");
    plan_.onOlder = [this] { Act([](const Controller& c) { c.loadMorePlan(); }); };
    plan_.onNewer = [this] { Act([](const Controller& c) { c.loadPlanBefore(); }); };
    plan_.MakeCards([this](Row& row, const Line& line) { DrawLine(row, line); },
                    [this](const Line& line) { return effects_[line.effect_id]; });

    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openOtherDevicesViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, {T_("other_devices_none", "No other devices."),
                        T_("manage_devices_load_failed", "Couldn't load your devices.")});
    outcome_.Show(snapshot ? OutcomeWords(snapshot->outcome_id, snapshot->outcome_name) : "",
                  Action{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissOutcome(); }); }});
    if (!snapshot || !snapshot->revocation) {
      device_.clear();
      ShowFoot({});
      CloseInner();
      return;
    }
    const Revocation& revocation = *snapshot->revocation;
    if (device_ != revocation.device_key) {
      device_ = revocation.device_key;
      reason_ = revocation.reason_id.empty() ? urnet::SidecarRevokeLost : revocation.reason_id;
      heldAt_ = revocation.held_at_millis;
    }
    title_ = DeviceName(revocation.device_name);
    const std::string& step = revocation.step_id;
    revoking_ = step == urnet::SidecarRevokeStepRevoking;
    if (step == urnet::SidecarRevokeStepPlan || revoking_) {
      ShowPlan(revocation);
      return;
    }
    const bool refused = step == urnet::SidecarRevokeStepRefused;
    choosing_ = step == urnet::SidecarRevokeStepReason;
    reading_->set_visible(!refused && !choosing_);
    std::optional<Action> again;
    if (revocation.refusal_id != urnet::SidecarCodeRevokeParksSelf) {
      again = Action{T_("retry", "Retry"),
                     [this] { Act([](const Controller& c) { c.previewAgain(); }); }};
    }
    refusal_.Show(refused ? RefusalWords(revocation) : "", again);
    ShowReason();
    OpenInner(device_, title_, Leave());
  }

 private:
  std::function<void()> Leave() {
    return [this] { Act([](const Controller& c) { c.back(); }); };
  }

  void ShowReason() {
    const std::vector<std::string> reasons = {urnet::SidecarRevokeLost,
                                              urnet::SidecarRevokeCompromise};
    reasons_.Show(choosing_ ? reasons : std::vector<std::string>{}, [&](Row& row, size_t index) {
      row.SetTitle(index == 0 ? T_("other_device_lost", "It’s lost")
                              : T_("other_device_compromise", "Someone may have used it"));
      row.ShowWhole();
      row.SetNote(index == 0 ? T_("other_device_lost_effect",
                                  "The device will receive nothing new and cannot act for you. It "
                                  "keeps what it already downloaded.")
                             : T_("other_device_compromise_effect",
                                  "What the device did since you last had it is undone too."));
      row.SetChoice(reasons[index] == reason_);
      row.OnPress([this, id = reasons[index]] {
        reason_ = id;
        ShowReason();
      });
    });
    const bool used = reason_ == urnet::SidecarRevokeCompromise;
    held_.Show(choosing_ && used ? std::vector<std::string>{"held"} : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("other_device_last_held", "When did you last have this device?"));
                 row.ShowWhole();
                 row.SetGo(heldAt_ ? TimeText(heldAt_) : std::string());
                 row.OnPress([this] { PickTime(); });
               });
    if (!choosing_) {
      ShowFoot({});
      return;
    }
    ShowFoot({{ButtonKind::Primary,
               {T_("continue_txt", "Continue"),
                [this, used] {
                  Act([reason = reason_, held = used ? heldAt_ : 0](const Controller& c) {
                    c.preview(reason, held, 0);
                  });
                },
                false, !used || heldAt_ != 0}}});
  }

  void PickTime() {
    auto* sheet =
        new HeldTimeSheet(*this, heldAt_, [this, alive = alive(), device = device_](int64_t held) {
          // of the device it was asked for, and no other
          if (alive.expired() || device_ != device) return;
          heldAt_ = held;
          ShowReason();
        });
    sheet->present();
  }

  void ShowPlan(const Revocation& revocation) {
    const bool used = revocation.reason_id == urnet::SidecarRevokeCompromise;
    FactsCard::Facts facts = {{T_("approval_field_reason", "Reason"),
                               used ? T_("other_device_compromise", "Someone may have used it")
                                    : T_("other_device_lost", "It’s lost")}};
    if (used)
      facts.emplace_back(T_("other_device_last_held", "When did you last have this device?"),
                         TimeText(revocation.held_at_millis));
    if (revocation.since_at_millis) {
      facts.emplace_back(T_("other_device_undone_from", "Undone from"),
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
    // each effect with how much it reaches, over its rows
    for (const char* effect : {urnet::SidecarRevokeEffectVoid, urnet::SidecarRevokeEffectPark,
                               urnet::SidecarRevokeEffectReseal, urnet::SidecarRevokeEffectStands,
                               urnet::SidecarRevokeEffectKey}) {
      effects_[effect] = JoinFacts({EffectWords(effect), CountText(CountOf(revocation, effect))});
    }
    if (revocation.list) plan_.ShowRows(*revocation.list, revocation.rows);
    if (drawnRevoking_ != revoking_) {
      drawnRevoking_ = revoking_;
      plan_.RedrawRows();
    }
    ShowFoot({{ButtonKind::Primary,
               {T_("agent_prefs_revoke", "Revoke"),
                [this, version = revocation.version] { AskRevoke(version); }, true,
                revocation.can_revoke},
               revoking_}});
    OpenInner(device_, title_, Leave(), &plan_);
  }

  void DrawLine(Row& row, const Line& line) {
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

  void AskRevoke(int64_t version) {
    Confirm(*this,
            {Format(T_("other_device_confirm", "Revoke {}?"), InSentence(title_)),
             T_("other_device_confirm_body",
                "This can’t be undone. To use the device again, it has to be added anew."),
             T_("agent_prefs_revoke", "Revoke"), true},
            // the version of the plan the person read
            [this, version] { Act([version](const Controller& c) { c.revoke(version); }); });
  }

  std::string device_;  // the open one's key
  std::string title_;
  std::string reason_;
  int64_t heldAt_ = 0;
  bool choosing_ = false;
  bool revoking_ = false;
  bool drawnRevoking_ = false;

  MessageCard outcome_;
  MessageCard refusal_;
  Gtk::Widget* reading_ = nullptr;
  KeyedGroup reasons_;
  KeyedGroup held_;

  Column planHead_;
  Gtk::Label* presence_ = nullptr;
  FactsCard facts_;
  Gtk::Label* cosign_ = nullptr;
  Gtk::Label* lost_ = nullptr;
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
    device.changed_at_millis = 1'766'000'000'000;
    rows.push_back(device);
  };
  add("1", "sam-phone", urnet::SidecarDeviceLive, true);
  add("2", "nas", urnet::SidecarDeviceLive, true);
  add("3", "travel-laptop-with-a-long-name-from-the-office", urnet::SidecarDeviceParked, true);
  add("4", "", urnet::SidecarDevicePending, false);
  add("5", "old-phone", urnet::SidecarDeviceRevoked, false);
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
  revocation.can_revoke = true;
  revocation.signature_count = 1;
  return snapshot;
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
  Snapshot refused = SampleStep(urnet::SidecarRevokeStepRefused, urnet::SidecarRevokeLost);
  refused.revocation->refusal_id = urnet::SidecarCodeRevokeStale;
  add("device-refused", refused);
#endif
}

}  // namespace urnw::sidecar::settings
