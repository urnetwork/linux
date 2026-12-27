// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/BridgeNetwork.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/account/InternetRules.hpp"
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

// ---- how an enclave reaches the internet ----

namespace {

using Internet = urnet::SidecarBridgeInternet;

// "" where nobody knows.
std::string WayText(const std::string& modeId, const std::string& name) {
  switch (InternetWayOf(modeId)) {
    case InternetWay::Exits: return T_("approval_word_internet_exits", "Through URnetwork");
    case InternetWay::Exit:
      return Format(T_("models_exits_exit", "{}, an exit of your network"), InSentence(name));
    case InternetWay::None: return T_("approval_word_internet_none", "None");
    case InternetWay::Direct:
      return T_("approval_word_internet_straight", "Directly from its provider");
    case InternetWay::Unknown: break;
  }
  return {};
}

std::string UnavailableWords() { return T_("sidecar_state_unavailable", "Not available right now"); }

std::string StandsText(const Internet& internet) {
  const std::string chosen = InSentence(WayText(internet.chosen_id, internet.chosen_name));
  switch (InternetNoteOf(internet.state_id, internet.reason_id, internet.chosen_id)) {
    case InternetNote::Unavailable: return UnavailableWords();
    case InternetNote::Unasked:
      return Format(
          T_("bridge_internet_unasked", "This enclave isn’t answering. Your choice: {}."), chosen);
    case InternetNote::Changing:
      return Format(
          T_("bridge_internet_changing", "Changing to: {}. This takes up to a minute."), chosen);
    case InternetNote::Unread:
      return T_("bridge_internet_unread",
                "No internet for now: this enclave can’t read your choice.");
    case InternetNote::NotApplied:
      return T_("bridge_internet_not_applied",
                "No internet for now: this enclave couldn’t switch to your choice.");
    case InternetNote::None: break;
  }
  return {};
}

std::string WhyNotText(const urnet::SidecarBridgeInternetChoice& choice) {
  switch (InternetWhyNotOf(choice.is_available, choice.why_not_id)) {
    case InternetWhyNot::Policy:
      return T_("models_exits_refused_policy", "Your Team’s policy doesn’t allow this");
    case InternetWhyNot::AfterInput:
      return T_("bridge_internet_after_input",
                "Choose another way first: it read content from outside while it had no internet.");
    case InternetWhyNot::Unasked:
      return T_("bridge_internet_ask_later", "Once this enclave answers");
    case InternetWhyNot::Unavailable: return UnavailableWords();
    case InternetWhyNot::None: break;
  }
  return {};
}

}  // namespace

void DeviceNetwork::ShowInternet(Row& row, const Enclave& enclave) {
  const Internet& internet = *enclave.internet;
  row.SetTitle(T_("approval_field_internet", "Internet access"));
  row.SetNoteLines(-1);
  const std::string stands = StandsText(internet);
  // a change waits for the approval, or didn't go through
  const std::string step =
      internet.step_id == urnet::SidecarBridgeStepWorking
          ? std::string(T_("bridge_internet_waits", "It changes once you approve the request."))
      : internet.step_id == urnet::SidecarBridgeStepFailed ? FailedWords()
                                                           : std::string();
  row.SetNote(stands + (stands.empty() || step.empty() ? "" : "\n") + step);
  // what it has now, as it says itself
  const std::string way = WayText(internet.mode_id, internet.mode_name);
  const bool checking = internet.step_id == urnet::SidecarBridgeInternetChecking;
  if (internet.can_change) {
    row.SetGo(way);
  } else {
    row.SetValue(way);
  }
  row.OnPress(internet.can_change && !checking ? std::function<void()>([this, shown = enclave] {
    if (onInternet) onInternet(shown);
  })
                                               : std::function<void()>());
  row.SetBusy(checking);
}

void ShowInternetWays(KeyedGroup& ways, const urnet::SidecarBridgeInternet& internet,
                      const std::function<void(const std::string& key)>& choose) {
  const auto& choices = ValuesOf(internet.choices);
  std::vector<std::string> keys;
  for (const auto& choice : choices) keys.push_back(choice.key);
  ways.Show(keys, [&](Row& row, size_t index) {
    const auto& choice = choices[index];
    row.SetTitle(WayText(choice.mode_id, choice.name));
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetNote(WhyNotText(choice));
    row.SetChoice(choice.is_chosen);
    row.OnPress(choice.is_available ? std::function<void()>([choose, key = choice.key] {
      choose(key);
    })
                                    : std::function<void()>());
    row.set_sensitive(choice.is_available);
  });
}

std::vector<std::string> InternetQuestion(const urnet::SidecarBridgeInternet& internet) {
  std::vector<std::string> says{WayText(internet.asked_id, internet.asked_name)};
  switch (InternetWarningOf(internet.warning_id)) {
    case InternetWarning::TookInput:
      says.push_back(T_("approval_note_does_internet_after",
                        "It had read content from outside while it couldn’t reach the internet."));
      break;
    case InternetWarning::ProviderSees:
      says.push_back(T_("approval_note_does_straight",
                        "Its traffic goes to the internet straight from its provider, who can see "
                        "which addresses it reaches."));
      break;
    case InternetWarning::None: break;
  }
  return says;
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
    if (enclave->internet) keys.push_back("internet");
    if (enclave->provider_keys) keys.push_back("provider keys");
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
    if (key == "internet") {
      ShowInternet(row, *enclave);
      return;
    }
    if (key == "provider keys") {
      const auto& provider = *enclave->provider_keys;
      const bool waits = provider.step_id == urnet::SidecarBridgeStepWorking;
      row.SetTitle(T_("provider_keys_title", "Your provider keys"));
      row.SetNoteLines(-1);
      row.SetNote(std::string(T_("bridge_enclave_keys_note",
                                 "Its agents can use them, up to each key’s limit.")) +
                  (provider.step_id == urnet::SidecarBridgeStepFailed ? "\n" + FailedWords()
                                                                      : std::string()));
      row.SetSwitch(provider.is_on, [this, shown = *enclave](bool on) {
        if (onProviderKeys) onProviderKeys(shown, on);
      });
      row.set_sensitive(provider.can_change && !waits);
      row.SetBusy(waits);
      return;
    }
    row.set_sensitive(true);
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
