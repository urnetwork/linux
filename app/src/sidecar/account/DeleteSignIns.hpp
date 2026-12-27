// The sign-ins at other companies that go with the account, in the question before it is
// deleted: which ones, and what became of ending them. Their credentials are on the person's
// own devices alone, so nothing can end one once the account is gone. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>

#include <gtkmm.h>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

class DeleteSignIns : public Gtk::Box {
 public:
  using Snapshot = urnet::SidecarAccountSignInsSnapshot;

  explicit DeleteSignIns(std::function<void()> changed);
  ~DeleteSignIns() override;

  // The question opens. A device without a running sidecar holds no sign-in, and nothing is
  // said there.
  void Open(const Host* host);
  void Close();

  // Whether Delete may be pressed, and whether to offer it in spite of what still stands.
  bool can_delete() const;
  bool can_delete_anyway() const;

  // Ends them, as the person pressed Delete. `result` hears once whether the account may be
  // deleted now, and never after Close: nothing is deleted without it.
  void End(bool anyway, std::function<void(bool mayDelete)> result);

  void Draw(const Snapshot* now);

 private:
  using Controller = urnet::SidecarAccountSignInsViewController;
  using Holder = ControllerHolder<Controller, Snapshot>;

  const std::function<void()> changed_;
  bool open_ = false;  // there is a sidecar, so there is something to wait for
  std::optional<Snapshot> now_;
  std::function<void(std::function<void()>)> main_;
  // made anew with each opening: an answer to the one before is dropped
  std::shared_ptr<bool> alive_;
  std::unique_ptr<Holder> holder_;
};

}  // namespace urnw::sidecar::account
