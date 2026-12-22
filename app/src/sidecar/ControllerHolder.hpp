// Holds one of the sdk's view controllers for a page: turns its listener and its
// versioned snapshot into state on the GTK main loop, and is closed with the
// page. Every sidecar page uses this one holder, so a handle's lifetime, its
// threads and its last callback are settled here and nowhere else.
//
//   ControllerHolder<urnet::SidecarStorageViewController,
//                    urnet::SidecarStorageSnapshot> storage_{
//       host.loops(), [this](const auto& snapshot) { Draw(*snapshot); }};
//   storage_.Open([](const urnet::Sidecar& s) { return s.openSidecarStorageViewController(); });
//   storage_.Act([](const auto& controller) { controller.refresh(); });
//
// - The controller is opened, started, read, acted on, stopped and closed on the
//   host's worker, in the order asked; never on the main loop, where a snapshot's
//   decoding or a busy core would hold a frame.
// - A burst of changes is one read: a change heard while a read is due asks for
//   nothing more, and the main loop draws the newest snapshot, once a turn.
// - A snapshot is delivered only if its Version moved past the last one drawn.
// - SetShown(false) stops the controller while its page is out of sight, and
//   SetShown(true) starts it and reads it again. The last snapshot stays.
// - After Close, or the holder's destruction, nothing is drawn. The listener goes
//   first, so the sdk calls nobody that is being torn down.
//
// Free of GTK and the SDK: a controller is any type with addListener, getSnapshot,
// start, stop and close, as the sdk's are.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

namespace urnw::sidecar {

// Where a holder's work runs.
struct Loops {
  std::function<void(std::function<void()>)> worker;  // in order, off the main loop
  std::function<void(std::function<void()>)> main;    // on the GTK main loop
};

template <typename Controller, typename Snapshot>
class ControllerHolder {
 public:
  using SnapshotPtr = std::shared_ptr<const Snapshot>;

  ControllerHolder(Loops loops, std::function<void(const SnapshotPtr&)> onSnapshot)
      : loops_(std::move(loops)), onSnapshot_(std::move(onSnapshot)) {}
  ~ControllerHolder() { Close(); }

  ControllerHolder(const ControllerHolder&) = delete;
  ControllerHolder& operator=(const ControllerHolder&) = delete;

  // The snapshot drawn last; null before the first and after a Close.
  const SnapshotPtr& snapshot() const { return snapshot_; }

  // Opens the controller `open` returns, in place of any before it. `open` runs
  // on the worker; one that returns a false handle leaves the holder empty.
  void Open(std::function<Controller()> open) {
    Close();
    auto held = std::make_shared<Held>();
    held->loops = loops_;
    // its own copy of the callback: drawing may close the page, and this with it
    held->deliver = [this, draw = onSnapshot_](const SnapshotPtr& snapshot) {
      snapshot_ = snapshot;
      if (draw) draw(snapshot);
    };
    held_ = held;
    loops_.worker([held, open = std::move(open), shown = shown_] {
      if (held->closed()) return;
      Controller controller = open();
      if (!controller) return;
      held->controller.emplace(std::move(controller));
      held->subscription = std::make_unique<Subscription>(held->controller->addListener(
          [weak = std::weak_ptr<Held>(held)](auto&&...) { Held::Heard(weak); }));
      if (shown) held->controller->start();
      Held::ReadNow(held);
    });
  }

  // Runs `action` on the controller, after what was asked of it before. The sdk's
  // actions return at once; what they did shows in the next snapshot.
  void Act(std::function<void(const Controller&)> action) {
    if (!held_) return;
    loops_.worker([held = held_, action = std::move(action)] {
      if (held->controller && !held->closed()) action(*held->controller);
    });
  }

  // The page came into sight or left it.
  void SetShown(bool shown) {
    if (shown_ == shown) return;
    shown_ = shown;
    if (!held_) return;
    loops_.worker([held = held_, shown] {
      if (!held->controller || held->closed()) return;
      if (shown) {
        held->controller->start();
        Held::ReadNow(held);
      } else {
        held->controller->stop();
      }
    });
  }

  void Close() {
    snapshot_.reset();
    if (!held_) return;
    auto held = std::move(held_);
    held_.reset();
    held->Shut();
    loops_.worker([held = std::move(held)] {
      held->subscription.reset();
      if (!held->controller) return;
      held->controller->stop();
      held->controller->close();
      held->controller.reset();
    });
  }

 private:
  using Subscription = decltype(std::declval<const Controller&>().addListener(
      std::function<void()>{}));

  // One open controller. The worker alone touches `controller` and
  // `subscription`; `deliver` runs on the main loop alone.
  struct Held {
    Loops loops;
    std::function<void(const SnapshotPtr&)> deliver;
    std::optional<Controller> controller;
    std::unique_ptr<Subscription> subscription;

    std::mutex stateLock;
    bool isClosed = false;
    bool readDue = false;  // a read is queued on the worker
    bool drawDue = false;  // a delivery is queued on the main loop
    SnapshotPtr newest;    // the snapshot that delivery draws

    std::optional<int64_t> version;  // of `newest`; the worker's

    bool closed() {
      std::scoped_lock lock(stateLock);
      return isClosed;
    }
    void Shut() {
      std::scoped_lock lock(stateLock);
      isClosed = true;
      newest.reset();
    }

    // The controller changed: on whatever thread the sdk calls from.
    static void Heard(const std::weak_ptr<Held>& weak) {
      const std::shared_ptr<Held> held = weak.lock();
      if (!held) return;
      {
        std::scoped_lock lock(held->stateLock);
        if (held->isClosed || held->readDue) return;
        held->readDue = true;
      }
      held->loops.worker([held] { ReadNow(held); });
    }

    static void ReadNow(const std::shared_ptr<Held>& held) {
      {
        std::scoped_lock lock(held->stateLock);
        // cleared before the read: a change from here on reads again
        held->readDue = false;
        if (held->isClosed) return;
      }
      if (!held->controller) return;
      std::optional<Snapshot> read = held->controller->getSnapshot();
      if (!read || (held->version && read->Version <= *held->version)) return;
      held->version = read->Version;
      auto snapshot = std::make_shared<const Snapshot>(*std::move(read));
      {
        std::scoped_lock lock(held->stateLock);
        if (held->isClosed) return;
        held->newest = std::move(snapshot);
        if (held->drawDue) return;
        held->drawDue = true;
      }
      held->loops.main([held] {
        SnapshotPtr draw;
        {
          std::scoped_lock lock(held->stateLock);
          held->drawDue = false;
          draw = std::move(held->newest);
          held->newest.reset();
        }
        // Close ran on this loop, so what is not closed here still has its page
        if (draw && !held->closed()) held->deliver(draw);
      });
    }
  };

  const Loops loops_;
  const std::function<void(const SnapshotPtr&)> onSnapshot_;
  std::shared_ptr<Held> held_;
  SnapshotPtr snapshot_;
  bool shown_ = true;
};

}  // namespace urnw::sidecar
