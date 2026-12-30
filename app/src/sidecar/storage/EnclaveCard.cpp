// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/EnclaveCard.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/SignInPage.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/compute/CloudWords.hpp"
#include "sidecar/storage/EnclaveRules.hpp"
#include "sidecar/storage/StorageWords.hpp"

namespace urnw::sidecar::storage {
namespace {

using Snapshot = EnclaveCard::Snapshot;

// "" also where the sentence needs a cloud or a day that this device doesn't know.
std::string TextOf(const EnclaveSentence& sentence, const Snapshot& enclave) {
  if (!sentence.words.key) return {};
  if (sentence.places != EnclavePlaces::None && enclave.cloud_id.empty()) return {};
  if (sentence.places == EnclavePlaces::CloudAndDay && enclave.ends_at_millis == 0) return {};
  const char* text = T_(sentence.words.key, sentence.words.english);
  const std::string cloud = InSentence(bot::CloudName(enclave.cloud_id));
  if (sentence.places == EnclavePlaces::Cloud) return Format(text, cloud);
  if (sentence.places == EnclavePlaces::CloudAndDay)
    return Format(text, cloud, InSentence(DayText(enclave.ends_at_millis)));
  return text;
}

std::string ErrorText(const Snapshot& enclave) {
  if (enclave.error_id.empty()) return {};
  if (enclave.error_id == urnet::SidecarStorageEnclaveErrorOtherHolder)
    return enclave.other_holder ? std::string() : OtherHolderKeptText();
  const Words words = EnclaveErrorWords(enclave.error_id);
  return words.key ? std::string(T_(words.key, words.english))
                   : bot::CloudErrorWords(enclave.error_id, enclave.cloud_id);
}

// The line that stands under the state's own, "" where that one says it itself.
std::string UnderText(const Snapshot& enclave) {
  return enclave.state_id != urnet::SidecarStorageEnclaveMoveOut &&
                 EnclaveMovesOut(enclave.state_id, enclave.also_move_out)
             ? TextOf(kEnclaveMoveOut, enclave)
             : std::string();
}

}  // namespace

std::string EnclaveText(const Snapshot& enclave) {
  const std::string text = TextOf(EnclaveSentenceOf(enclave.state_id), enclave);
  if (text.empty()) return {};
  const std::string under = UnderText(enclave);
  return text + (under.empty() ? "" : "\n") + under;
}

EnclaveCard::EnclaveCard(Acts acts) : acts_(std::move(acts)) {
  content_.append(lines_);
  content_.append(buttons_);
  AddBlock(content_);
  set_visible(false);
}

void EnclaveCard::AddButton(const Action& action, bool busy) {
  auto* made = MakeButton(ButtonKind::Text, action);
  SetButtonBusy(*made, busy);
  WrapButton(*made);
  buttons_.Append(*made);
}

void EnclaveCard::Show(const Snapshot* snapshot, const std::optional<Route>& move,
                       bool offersUnlock) {
  otherHolder_.Show(
      *this,
      snapshot ? snapshot->other_holder : std::optional<urnet::SidecarStorageOtherHolder>(),
      [this] { acts_.act([](const Controller& c) { c.cancelHolderLost(); }); },
      [this](const std::string& key) {
        acts_.act([key](const Controller& c) { c.confirmHolderLost(key); });
      });
  const std::string text = snapshot ? EnclaveText(*snapshot) : std::string();
  set_visible(!text.empty());
  if (text.empty()) {
    shown_.clear();
    said_.clear();
    return;
  }
  const Snapshot& now = *snapshot;
  const bool paged = now.sign_in_page_id != urnet::SidecarSignInPageNone;
  const std::string error = paged ? std::string() : ErrorText(now);
  EnclaveButton button =
      EnclaveButtonOf(now.state_id, now.can_unlock, now.is_unlocking, now.needs_sign_in);
  if (!offersUnlock && button == EnclaveButton::Unlock) button = EnclaveButton::None;
  const bool moves = move && EnclaveMovesOut(now.state_id, now.also_move_out);
  const std::string shows = text + "\n" + error + "\n" + now.state_id + "\n" + now.machine_key +
                            "\n" + (moves ? move->argument : "") + "\n" +
                            std::to_string(static_cast<int>(button)) +
                            (now.is_unlocking ? "u" : "") + (paged ? "p" : "") +
                            (moves ? "m" : "");
  if (shows == shown_) return;
  shown_ = shows;

  while (auto* child = lines_.get_first_child()) lines_.remove(*child);
  const bool opens = now.state_id == urnet::SidecarStorageEnclaveOpening;
  lines_.append(*MakeStatus(opens ? Dot::Working : Dot::Caution,
                            TextOf(EnclaveSentenceOf(now.state_id), now)));
  if (const std::string under = UnderText(now); !under.empty())
    lines_.append(*MakeStatus(Dot::Caution, under));
  if (paged) lines_.append(*MakeParagraph(SignInPageText()));
  if (!error.empty()) lines_.append(*MakeParagraph(error));

  buttons_.Clear();
  if (paged) {
    AddButton({T_("cancel", "Cancel"),
               [this] { acts_.act([](const Controller& c) { c.cancelSignIn(); }); }});
  } else if (button == EnclaveButton::SignIn) {
    AddButton({Format(T_("enclave_reopen_sign_in", "Sign in to {}"),
                      InSentence(bot::CloudName(now.cloud_id))),
               [this] { acts_.act([](const Controller& c) { c.signIn(); }); }});
  } else if (button != EnclaveButton::None) {
    AddButton({button == EnclaveButton::Update ? T_("enclave_reopen_update", "Update")
                                               : T_("enclave_reopen_unlock", "Unlock"),
               [this] {
                 if (acts_.canAsk()) acts_.act([](const Controller& c) { c.unlock(); });
               }},
              now.is_unlocking);
  }
  if (moves) AddButton({T_("migration_bar_move", "Move"), [this, to = *move] { acts_.open(to); }});
  if (!now.machine_key.empty())
    AddButton({T_("cloud_machines_title", "Cloud machines"),
               [this, to = bot::CloudMachinesRoute(now.machine_key)] { acts_.open(to); }});
  buttons_.set_visible(buttons_.get_first_child() != nullptr);

  const std::string says = text + "\n" + error;
  if (std::exchange(said_, says) != says) Announce(*this, says);
}

#ifdef UR_DEVELOPER_SHELL
Snapshot SampleEnclave(const std::string& state) {
  Snapshot sample;
  sample.state_id = state;
  sample.cloud_id = urnet::SidecarCloudGoogle;
  sample.machine_key = "m1";
  sample.can_unlock = state == urnet::SidecarStorageEnclaveLocked ||
                      state == urnet::SidecarStorageEnclaveReady ||
                      state == urnet::SidecarStorageEnclaveSilent ||
                      state == urnet::SidecarStorageEnclaveEnding;
  sample.ends_at_millis = 1'798'300'000'000;
  return sample;
}
#endif

}  // namespace urnw::sidecar::storage
