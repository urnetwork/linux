// SPDX-License-Identifier: MPL-2.0
#include "sidecar/ComputeBarFeed.hpp"

#include <functional>
#include <utility>

#include "sidecar/ComputeBar.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {

using Controller = urnet::SidecarComputeBarViewController;
using Snapshot = urnet::SidecarComputeBarSnapshot;

struct ComputeBarFeed::Bar {
  Bar(const Loops& loops, std::function<void()> draw)
      : holder(loops, [this, draw = std::move(draw)](const std::shared_ptr<const Snapshot>& it) {
          none = !it;
          draw();
        }) {}

  // the sdk gave no controller: asked again with the next change
  bool none = false;
  const std::shared_ptr<bool> alive = std::make_shared<bool>(true);
  ControllerHolder<Controller, Snapshot> holder;
};

ComputeBarFeed::ComputeBarFeed(Host& host, ComputeBarSource& source)
    : host_(host),
      source_(source),
      bar_(std::make_unique<Bar>(host.loops(), [this] { Draw(); })) {
  bar_->holder.SetShown(false);
  source_.retry = [this] { Refresh(); };
  // the shell opened or closed
  connections_.push_back(host_.signal_state().connect([this] { Follow(); }));
  // before the one there was closes, so nothing of it is held
  connections_.push_back(host_.signal_sidecar().connect([this] { Follow(); }));
  Follow();
}

ComputeBarFeed::~ComputeBarFeed() {
  for (sigc::connection& connection : connections_) connection.disconnect();
  source_.retry = nullptr;
}

void ComputeBarFeed::Follow() {
  on_ = host_.state().open;
  if (signIn_ != host_.signIn()) {
    signIn_ = host_.signIn();
    bar_->holder.Close();
    if (signIn_) Open();
  } else if (signIn_ && bar_->none) {
    Open();
  } else if (signIn_) {
    Give(/*mayBeAnothers=*/true);
  }
  Draw();
}

// Off it is gone at once, and a snapshot that was on its way brings nothing back.
void ComputeBarFeed::Draw() {
  ComputeBarView view;
  if (on_) view = ComputeBarViewOf(bar_->holder.snapshot().get());
#ifdef UR_DEVELOPER_SHELL
  if (on_ && sample_) view = *sample_;
#endif
  source_.Show(std::move(view));
}

#ifdef UR_DEVELOPER_SHELL
void ComputeBarFeed::ShowSample(ComputeBarView view) {
  sample_ = std::move(view);
  Draw();
}
#endif

void ComputeBarFeed::SetShown(bool shown) {
  bar_->holder.SetShown(shown);
  if (shown) Follow();
}

void ComputeBarFeed::Refresh() {
  bar_->holder.Act([](const Controller& bar) { bar.refresh(); });
}

void ComputeBarFeed::Open() {
  bar_->none = false;
  bar_->holder.Open([api = host_.api()] {
    const urnet::Api now = api();
    return now ? now.openSidecarComputeBarViewController() : Controller();
  });
  Give(/*mayBeAnothers=*/false);
}

// Whether it is on, and the sidecar, whose charges it hears of; and whether it still reads
// the Api in use, which is another one with another server. One that was just opened is not
// asked: it would be opened again without end while there is no Api.
void ComputeBarFeed::Give(bool mayBeAnothers) {
  bar_->holder.Act([this, mayBeAnothers, on = on_, api = host_.api(),
                    sidecar = host_.attached().sidecar, main = host_.loops().main,
                    alive = std::weak_ptr<bool>(bar_->alive)](const Controller& bar) {
    const urnet::Api now = mayBeAnothers ? api() : urnet::Api();
    if (mayBeAnothers && (!now || !bar.readsApi(now))) {
      main([this, alive] {
        if (alive.expired() || !signIn_) return;
        Open();
        Draw();
      });
      return;
    }
    const urnet::Sidecar none;
    bar.attachSidecar(sidecar ? *sidecar : none);
    bar.setOn(on);
  });
}

}  // namespace urnw::sidecar
