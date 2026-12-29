// SPDX-License-Identifier: MPL-2.0
#include "sidecar/OnlyDevice.hpp"

#include <optional>

#include "I18n.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/StateWords.hpp"
#include "sidecar/account/Account.hpp"

namespace urnw::sidecar {

OnlyDeviceCard::OnlyDeviceCard(const ScreenContext& context, bool ofStorage)
    : context_(context), ofStorage_(ofStorage) {
  changed_ = context_.host.signal_state().connect([this] { Draw(); });
  Draw();
}

OnlyDeviceCard::~OnlyDeviceCard() { changed_.disconnect(); }

void OnlyDeviceCard::Draw() {
  const std::string& warning = context_.host.state().warning;
  const std::optional<Words> words = WordsForWarning(warning);
  if (!words || (!ofStorage_ && warning != "only_device")) return Show({});
  std::optional<Action> help;
  if (warning == "only_device") {
    help = Action{T_("recovery_code_create", "Create a recovery code"),
                  [this] { context_.open(Route{account::kRecoveryCode}); }};
  } else if (warning == "only_enclave") {
    // where a second one is added
    help = Action{T_("other_device_title", "Other devices"),
                  [this] { context_.open(Route{"other_devices"}); }};
  }
  Show(T_(words->key, words->english), help);
}

}  // namespace urnw::sidecar
