// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/StorageEnclave.hpp"

#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/SignInPage.hpp"
#include "sidecar/bot/compute/CloudWords.hpp"
#include "sidecar/storage/StorageEnclaveRules.hpp"

namespace urnw::sidecar::storage {
namespace {

std::string Sentence(const std::string& state, const EnclaveSnapshot& now) {
  const EnclaveLine* line = EnclaveLineOf(state);
  if (!line) return {};
  const char* words = T_(line->words.key, line->words.english);
  if (line->names == EnclaveNames::Nothing) return words;
  if (now.cloud_id.empty()) return {};
  const std::string cloud = InSentence(bot::CloudName(now.cloud_id));
  if (line->names == EnclaveNames::Cloud) return Format(words, cloud);
  return now.ends_at_millis == 0 ? std::string()
                                 : Format(words, cloud, InSentence(DayText(now.ends_at_millis)));
}

std::string ErrorText(const EnclaveSnapshot& now) {
  const Words words = EnclaveErrorWords(now.error_id);
  return words.key ? std::string(T_(words.key, words.english))
                   : bot::CloudErrorWords(now.error_id, now.cloud_id);
}

// What stands under the state's sentence.
std::string Details(const EnclaveSnapshot& now) {
  std::string details;
  const auto add = [&details](const std::string& words) {
    if (!words.empty()) details += (details.empty() ? "" : "\n") + words;
  };
  if (now.also_move_out) add(Sentence(urnet::SidecarStorageEnclaveMoveOut, now));
  if (!now.error_id.empty()) add(ErrorText(now));
  if (!now.sign_in_page_id.empty()) add(SignInPageText());
  return details;
}

}  // namespace

EnclaveController OpenEnclave(const urnet::Sidecar& sidecar, const urnet::Api& api) {
  return sidecar.openStorageEnclaveViewController(api);
}

EnclaveCard::EnclaveCard(Acts acts) : acts_(std::move(acts)) { set_visible(false); }

void EnclaveCard::Show(const EnclaveSnapshot* now, bool offersUnlock) {
  const std::string title = now ? Sentence(now->state_id, *now) : std::string();
  set_visible(!title.empty());
  if (title.empty()) return;
  const auto act = [this](std::function<void(const EnclaveController&)> call) {
    return [this, call = std::move(call)] {
      if (acts_.act) acts_.act(call);
    };
  };
  const auto unlock = [this] {
    if (!acts_.act || (acts_.canAskPassword && !acts_.canAskPassword())) return;
    acts_.act([](const EnclaveController& c) { c.unlock(); });
  };
  std::vector<Action> actions;
  switch (EnclaveActOf({now->state_id, now->can_unlock, now->is_unlocking, now->needs_sign_in,
                        !now->sign_in_page_id.empty(), now->also_move_out})) {
    case EnclaveAct::None:
      break;
    case EnclaveAct::Unlock:
      if (offersUnlock)
        actions.push_back(
            {T_("enclave_reopen_unlock", "Unlock"), unlock, false, now->can_unlock});
      break;
    case EnclaveAct::Update:
      actions.push_back({T_("enclave_reopen_update", "Update"), unlock, false, now->can_unlock});
      break;
    case EnclaveAct::SignIn:
      actions.push_back({Format(T_("enclave_reopen_sign_in", "Sign in to {}"),
                                InSentence(bot::CloudName(now->cloud_id))),
                         act([](const EnclaveController& c) { c.signIn(); })});
      break;
    case EnclaveAct::CancelSignIn:
      actions.push_back({T_("cancel", "Cancel"),
                         act([](const EnclaveController& c) { c.cancelSignIn(); })});
      break;
    case EnclaveAct::Move:
      if (acts_.move) actions.push_back({T_("storage_move_title", "Move storage"), acts_.move});
      break;
  }
  if (!now->machine_key.empty() && acts_.machines)
    actions.push_back({T_("cloud_machines_title", "Cloud machines"),
                       [this, machine = now->machine_key] { acts_.machines(machine); }});
  AttentionCard::Show(title, Details(*now), {}, std::move(actions));
}

}  // namespace urnw::sidecar::storage
