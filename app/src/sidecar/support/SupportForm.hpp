// The field of Support while this computer's Sidecar can't start (S20), which is when
// somebody needs help most. It needs none: what is written goes to the URnetwork team over
// the app's own call, with the one line that stands over it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <gtkmm.h>

#include "sidecar/support/SupportComposer.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::support {

class SupportForm : public Gtk::Box {
 public:
  SupportForm();
  void Show(const urnet::SidecarSupportFormSnapshot& form);
  // Another controller's form comes, which counts its drafts from none.
  void Clear();

  std::function<void(const std::string& draft)> onDraft;
  std::function<void()> onSend;

 private:
  Gtk::Label line_;
  Gtk::Label* goesTo_ = nullptr;
  Gtk::Label attached_;
  SupportComposer composer_{false};
  int64_t draftVersion_ = 0;
};

}  // namespace urnw::sidecar::support
