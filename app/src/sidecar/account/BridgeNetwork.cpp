// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/BridgeNetwork.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::account {
namespace {

using Device = urnet::SidecarBridgeDeviceRow;
using Harness = urnet::SidecarBridgeHarness;

constexpr const char* kCathedral = "cathedral";

std::string Join(const std::vector<std::string>& names, int64_t more) {
  std::string joined;
  for (const std::string& name : names) joined += (joined.empty() ? "" : ", ") + name;
  if (more > 0) {
    joined += (joined.empty() ? "" : ", ") +
              Format(TN_("bridge_holds_more", "{} more", "{} more", more), CountText(more));
  }
  return joined;
}

std::string HourText(int64_t nanoUsd) {
  return Format(T_("compute_tier_per_hour", "{}/h"), MoneyText(nanoUsd, Money::Exact));
}

std::string EnclaveWords(const std::string& stateId) {
  if (stateId == urnet::SidecarBridgeEnclaveStarting) return T_("cloud_state_starting", "Starting");
  if (stateId == urnet::SidecarBridgeEnclaveRunning)
    return T_("bridge_enclave_running", "Running");
  if (stateId == urnet::SidecarBridgeEnclaveStopping)
    return T_("cloud_state_stopping", "Stopping");
  if (stateId == urnet::SidecarBridgeEnclaveStopped)
    return T_("bridge_enclave_stopped", "Stopped");
  if (stateId == urnet::SidecarBridgeEnclaveFailed) return T_("bridge_enclave_failed", "Failed");
  return {};
}

std::string CathedralWords() {
  return T_("compute_holder_cathedral",
            "Cathedral: URnetwork and Cathedral can run commands inside");
}

std::string FailedWords() {
  return T_("compute_launch_failed",
            "That didn’t go through. Check your enclaves, then try again.");
}

// How a harness stands, with a chevron where a press opens something.
void ShowHarnessState(Row& row, const std::string& statusId, bool opens) {
  if (statusId == urnet::SidecarHarnessWorking) {
    row.SetStatus(Dot::Working, T_("bot_harnesses_working", "Working"), opens);
  } else if (statusId == urnet::SidecarBridgeHarnessWaiting) {
    row.SetStatus(Dot::Waiting, T_("bot_agent_status_waiting", "Waiting"), opens);
  } else if (statusId == urnet::SidecarHarnessReady) {
    row.SetStatus(Dot::Good, T_("bot_harnesses_ready", "Ready"), opens);
  } else if (statusId == urnet::SidecarHarnessDenied) {
    row.SetStatus(Dot::Offline, T_("bot_run_denied", "Denied"), opens);
  } else if (statusId == urnet::SidecarHarnessNotAnswering) {
    row.SetStatus(Dot::Offline, T_("remote_harnesses_state_not_answering", "Not answering"),
                  opens);
  } else if (statusId == urnet::SidecarHarnessStopped) {
    row.SetStatus(Dot::Idle, T_("bot_harnesses_not_ready", "Not ready"), opens);
  } else if (opens) {
    row.SetGo();
  } else {
    row.SetValue({});
  }
}

Gtk::Label* Centred(const Glib::ustring& text) {
  auto* label = MakeNote(text);
  label->set_margin(0);
  label->set_justify(Gtk::Justification::CENTER);
  label->set_xalign(0.5);
  label->set_visible(!text.empty());
  return label;
}

void Put(Gtk::Label& label, const std::string& words) {
  if (label.get_text().raw() != words) label.set_text(words);
  label.set_visible(!words.empty());
}

}  // namespace

std::string BridgeHolds(const Device& device) {
  std::vector<std::string> names;
  if (device.holds) {
    for (const auto& hold : *device.holds) {
      names.push_back(hold.kind_id == urnet::SidecarBridgeHoldEnclave
                          ? std::string(T_("bridge_enclave", "Enclave"))
                      : hold.text.empty() ? std::string(T_("bridge_harness", "Harness"))
                                          : Outside(hold.text));
    }
  }
  return Join(names, device.holds_more_count);
}

std::string BridgeGoApps(const Device& device) {
  if (!device.go_apps || device.go_apps->empty()) return {};
  std::vector<std::string> names;
  for (const std::string& name : *device.go_apps) names.push_back(Outside(name));
  return Format(T_("bridge_go_apps", "Go apps: {}"),
                Join(names, device.go_apps_more_count));
}

bool ShowEnclaveState(Row& row, const Device& device) {
  const std::string& state = device.enclave_state_id;
  if (state.empty()) return false;
  const std::string words = EnclaveWords(state);
  if (words.empty()) {
    row.SetGo();
  } else {
    const bool moves = state == urnet::SidecarBridgeEnclaveStarting ||
                       state == urnet::SidecarBridgeEnclaveStopping;
    row.SetStatus(moves                                            ? Dot::Working
                  : state == urnet::SidecarBridgeEnclaveRunning    ? Dot::Good
                  : state == urnet::SidecarBridgeEnclaveFailed     ? Dot::Failed
                                                                   : Dot::Idle,
                  words, true);
  }
  return true;
}

std::string EnclaveFormWhy(const std::string& whyFormId) {
  if (whyFormId == urnet::SidecarBridgeFormPrice) {
    return T_("bridge_enclave_price",
              "The price went up. Check it before you create the enclave.");
  }
  if (whyFormId == urnet::SidecarBridgeFormDisclosure) {
    return T_("bridge_enclave_disclosure",
              "What the seller says about your data changed. Read it before you create the "
              "enclave.");
  }
  if (whyFormId == urnet::SidecarBridgeFormNoMachine) {
    return T_("bridge_enclave_no_machine",
              "The seller doesn’t have this machine now. Choose another one.");
  }
  if (whyFormId == urnet::SidecarBridgeFormBalance) {
    return T_("bridge_enclave_balance",
              "With another enclave, your balance wouldn’t last a day. Add credit, or choose a "
              "smaller machine.");
  }
  if (whyFormId == urnet::SidecarBridgeFormTier) {
    return T_("bridge_enclave_tier",
              "This seller’s privacy tier is off. Choose another seller, or turn the tier on "
              "again.");
  }
  return {};
}

// ---- the open device ----

void DeviceNetwork::Place(Column& page) {
  enclaveTitle_ = page.AddTitle(T_("bridge_enclave", "Enclave"));
  page.AddCard(enclave_);
  holder_ = page.AddNote(CathedralWords());
  page.AddCard(delete_);
  harnessTitle_ = page.AddTitle(T_("bot_harnesses_title", "Harnesses"));
  page.AddCard(harnesses_);
  Show(nullptr);
}

void DeviceNetwork::Show(const urnet::SidecarBridgeSnapshot* snapshot) {
  ShowEnclave(snapshot && snapshot->enclave ? &*snapshot->enclave : nullptr);
  ShowHarnesses(snapshot && snapshot->harnesses
                    ? std::vector<Harness>(snapshot->harnesses->begin(), snapshot->harnesses->end())
                    : std::vector<Harness>{});
}

void DeviceNetwork::ShowEnclave(const Enclave* enclave) {
  enclaveTitle_->set_visible(enclave != nullptr);
  holder_->set_visible(enclave && enclave->holder_id == kCathedral);
  std::vector<std::string> keys;
  if (enclave) {
    keys.push_back("state");
    if (!enclave->machine.empty()) keys.push_back("machine");
    if (!enclave->seller_name.empty()) keys.push_back("seller");
    if (enclave->hour_nano_usd != 0) keys.push_back("price");
  }
  enclave_.Show(keys, [&](Row& row, size_t index) {
    const std::string& key = keys[index];
    if (key == "machine") {
      row.SetTitle(T_("compute_launch_machine", "Machine"));
      row.SetValue(Outside(enclave->machine));
      return;
    }
    if (key == "seller") {
      row.SetTitle(T_("bridge_enclave_seller", "Seller"));
      bot::SetTier(row, enclave->tier_id);
      row.SetValue(Outside(enclave->seller_name));
      return;
    }
    if (key == "price") {
      row.SetTitle(T_("compute_launch_price", "Price"));
      row.SetValue(HourText(enclave->hour_nano_usd));
      return;
    }
    const std::string state = EnclaveWords(enclave->state_id);
    const std::string off = bot::TierOffWords(enclave->tier_off);
    const std::string failed =
        enclave->stop_step_id == urnet::SidecarBridgeStepFailed ? FailedWords() : std::string();
    row.SetTitle(state.empty() ? std::string(T_("bridge_enclave", "Enclave")) : state);
    row.SetNoteLines(-1);
    const bool held = enclave->stop_cause == urnet::SidecarBridgeStopHold;
    const std::string why = held && failed.empty() ? bot::ComputeHoldWords() : failed;
    row.SetNote(off + (off.empty() || why.empty() ? "" : "\n") + why);
    const bool stopping = enclave->stop_step_id == urnet::SidecarBridgeStepWorking;
    if (enclave->can_stop && !stopping) {
      row.SetAction({T_("bridge_enclave_stop", "Stop"),
                     [this, shown = *enclave] {
                       if (onStop) onStop(shown);
                     },
                     true});
    } else if (held) {
      row.SetAction({T_("storage_move_support", "Contact Support"), [this] {
                       if (onSupport) onSupport();
                     }});
    } else {
      row.SetValue({});
    }
    row.SetBusy(stopping);
  });
  ShowDelete(enclave);
}

// By itself under the rest: a failed or stopped one too, until the person approved it and
// it is gone.
void DeviceNetwork::ShowDelete(const Enclave* enclave) {
  const std::string step = enclave ? enclave->delete_step_id : std::string();
  const bool deleting = step == urnet::SidecarBridgeStepWorking;
  const bool failed = step == urnet::SidecarBridgeStepFailed;
  const bool shown = enclave && (enclave->can_delete || deleting || failed);
  delete_.Show(shown ? std::vector<std::string>{"delete"} : std::vector<std::string>{},
               [&](Row& row, size_t) {
                 row.SetTitle(T_("bridge_enclave_delete", "Delete"));
                 row.SetDanger(true);
                 row.SetNoteLines(-1);
                 row.SetNote(deleting ? std::string(T_("bridge_enclave_delete_waits",
                                                       "It’s deleted once you approve the request."))
                             : failed ? FailedWords()
                                      : std::string());
                 row.OnPress(enclave->can_delete && !deleting
                                 ? std::function<void()>([this, asked = *enclave] {
                                     if (onDelete) onDelete(asked);
                                   })
                                 : std::function<void()>());
                 row.SetBusy(deleting);
               });
}

void DeviceNetwork::ShowHarnesses(const std::vector<Harness>& harnesses) {
  harnessTitle_->set_visible(!harnesses.empty());
  std::vector<std::string> keys;
  for (const auto& harness : harnesses) keys.push_back(harness.key);
  harnesses_.Show(keys, [&](Row& row, size_t index) {
    ShowBridgeHarness(row, harnesses[index], false, onHarness);
  });
}

void ShowBridgeHarness(Row& row, const urnet::SidecarBridgeHarness& harness, bool session,
                       const std::function<void(const urnet::SidecarBridgeHarness&)>& open) {
  const bool own = harness.name.empty();
  const std::string name =
      own ? std::string(T_("bridge_harness", "Harness")) : Outside(harness.name);
  const std::string text = Outside(harness.text);
  row.SetTitle(session && !text.empty() ? text : name);
  bot::SetTier(row, harness.tier_id);
  // a connected one with a single session says which: a count would say no more
  row.SetNote(session ? std::string()
                      : JoinFacts({text, own || harness.agent_count > 1
                                             ? bot::SessionsText(harness.agent_count,
                                                                 harness.status_id)
                                             : std::string()}));
  const bool opens = open && !harness.open_id.empty();
  ShowHarnessState(row, harness.status_id, opens);
  row.OnPress(opens ? std::function<void()>([open, harness] { open(harness); })
                    : std::function<void()>());
}

// ---- New enclave ----

NewEnclave::NewEnclave(std::function<void(int64_t version)> make, std::function<void()> cancel)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), make_(std::move(make)) {
  button_ = MakeButton(ButtonKind::Secondary, {T_("bridge_new_enclave", "New enclave"),
                                               [this] { make_(version_); }});
  append(*button_);
  said_ = Centred({});
  append(*said_);
  cancel_ = MakeButton(ButtonKind::Text, {T_("cancel", "Cancel"), std::move(cancel)});
  cancel_->set_halign(Gtk::Align::CENTER);
  append(*cancel_);
  spends_.set_halign(Gtk::Align::CENTER);
  append(spends_);
  month_ = Centred({});
  append(*month_);
  holder_ = Centred({});
  append(*holder_);
}

void NewEnclave::Show(const urnet::SidecarBridgeNewEnclave& value) {
  version_ = value.version;
  const bool waits = value.state_id == urnet::SidecarBridgeMakeWaiting;
  SetButtonBusy(*button_, value.state_id == urnet::SidecarBridgeMakeConfirming);
  button_->set_sensitive(!waits && value.state_id != urnet::SidecarBridgeMakeConfirming);
  Put(*said_, waits ? std::string(T_("bridge_enclave_waits",
                                     "Waiting for your approval on another of your devices."))
              : value.state_id == urnet::SidecarBridgeMakeFailed ? FailedWords()
                                                                  : std::string());
  cancel_->set_visible(waits);
  // what the tap spends stands there whole, and only where one tap is enough
  spends_.set_visible(value.one_tap);
  Put(*month_, value.one_tap && value.month_nano_usd > 0
                   ? Format(T_("bridge_enclave_month", "{} is set aside for the month"),
                            MoneyText(value.month_nano_usd, Money::Exact))
                   : std::string());
  Put(*holder_,
      value.one_tap && value.holder_id == kCathedral ? CathedralWords() : std::string());
  const std::string what = JoinFacts({Outside(value.machine), Outside(value.seller_name)});
  const std::string price = HourText(value.hour_nano_usd);
  const std::string drawn = value.one_tap ? what + "\n" + value.tier_id + "\n" + price : "";
  if (drawn == drawn_) return;
  drawn_ = drawn;
  spends_.Clear();
  if (!value.one_tap) return;
  spends_.Append(*Centred(what));
  if (const auto pill = bot::TierPill(value.tier_id)) spends_.Append(*MakePill(*pill));
  spends_.Append(*Centred(price));
}

}  // namespace urnw::sidecar::account
