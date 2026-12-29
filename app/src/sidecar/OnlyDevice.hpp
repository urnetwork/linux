// What is lost with this device alone, on top of Storage, and of Burner where a recovery code
// would keep it (DESIGN-UI ST1, S2; the sdk's SidecarShellWarning*).
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include <sigc++/sigc++.h>

#include "sidecar/Page.hpp"

namespace urnw::sidecar {

// Follows the shell for as long as the page stands, and is hidden without a warning.
class OnlyDeviceCard : public MessageCard {
 public:
  // `ofStorage`: also what no recovery code helps with, which is the storage's alone.
  OnlyDeviceCard(const ScreenContext& context, bool ofStorage);
  ~OnlyDeviceCard() override;

 private:
  void Draw();

  const ScreenContext context_;
  const bool ofStorage_;
  sigc::connection changed_;
};

}  // namespace urnw::sidecar
