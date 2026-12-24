// The app's own Go compiler in Storage, under this device's part: what it takes of the
// disk, and Remove. The app makes it ready once after an update and keeps that, for every
// network of the app; the next build puts back what was removed, so Remove asks nothing.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

class GoCompiler {
 public:
  // At the end of `into`.
  GoCompiler(Column& into, std::function<void()> remove);

  // Hidden for null, and while nothing is kept.
  void Show(const urnet::SidecarGoCompilerSnapshot* snapshot);
  bool isShown() const { return isShown_; }

 private:
  const std::function<void()> remove_;
  KeyedGroup card_;
  Gtk::Label* note_ = nullptr;
  bool isShown_ = false;
};

}  // namespace urnw::sidecar::storage
