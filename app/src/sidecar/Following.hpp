// One of the sdk's view controllers for as long as the shell is open, whichever screen
// is in sight: for what tells the person something (Areas::AddFollower). A screen's own
// is Screen::Hold's.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <utility>

#include <sigc++/sigc++.h>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"

namespace urnw::sidecar {

template <typename Controller, typename Snapshot>
class Following {
 public:
  // As Screen::Hold's: `open` gets each sidecar attached and the member's Api, and
  // `draw` each snapshot, or null where there is no controller to be had.
  Following(Host& host,
            std::function<Controller(const urnet::Sidecar&, const urnet::Api&)> open,
            std::function<void(const Snapshot*)> draw)
      : host_(host),
        open_(std::move(open)),
        holder_(host.loops(),
                [draw = std::move(draw)](const std::shared_ptr<const Snapshot>& snapshot) {
                  draw(snapshot.get());
                }) {
    holder_.SetShown(true);
    attached_ = host_.signal_sidecar().connect([this] { Attach(); });
    Attach();
  }
  ~Following() { attached_.disconnect(); }

  Following(const Following&) = delete;
  Following& operator=(const Following&) = delete;

  void Act(std::function<void(const Controller&)> action) { holder_.Act(std::move(action)); }

 private:
  void Attach() {
    const Attached attached = host_.attached();
    if (attached.sidecar) {
      holder_.Open([attached, open = open_] { return open(*attached.sidecar, *attached.api); });
    } else {
      holder_.Close();
    }
  }

  Host& host_;
  const std::function<Controller(const urnet::Sidecar&, const urnet::Api&)> open_;
  ControllerHolder<Controller, Snapshot> holder_;
  sigc::connection attached_;
};

}  // namespace urnw::sidecar
