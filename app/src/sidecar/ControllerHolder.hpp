// Holds one of the sdk's view controllers for a page: turns its listener and its
// versioned snapshot into state on the GTK main loop, and is closed with the
// page. Every sidecar page uses this one holder, so a handle's lifetime, its
// threads and its last callback are settled here and nowhere else.
//
//   ControllerHolder<urnet::SidecarStorageViewController,
//                    urnet::SidecarStorageSnapshot> storage_{
//       host.loops(), [this](const auto& snapshot) { Draw(*snapshot); }};
//   storage_.Open([sidecar] { return sidecar->openStorageViewController(); });
//   storage_.Act([](const auto& controller) { controller.refresh(); });
//
// - The controller is opened, started, read, acted on, stopped and closed on the
//   host's worker, in the order asked; never on the main loop, where a snapshot's
//   decoding or a busy core would hold a frame.
// - A burst of changes is one read: a change heard while a read is due asks for
//   nothing more, and one heard while a snapshot waits to be drawn is read once
//   that is drawn, so nothing is decoded that no frame shows.
// - One read at a time, each from the version the last one gave, so a long list
//   and a streamed text cross as what changed in them. Every snapshot read is
//   delivered, in order, and one whose version did not move is not.
// - SetShown(false) stops the controller while its page is out of sight, which
//   clears what is secret in it, and SetShown(true) starts it again. What it held
//   stays drawn, less the secrets.
// - Where `open` gives no controller the page is told once, with null, so it can
//   say so in place of its skeleton.
// - After Close, or the holder's destruction, nothing is drawn. The listener goes
//   first, so the sdk calls nobody that is being torn down.
//
// Free of GTK and the SDK: a controller is any type with addListener,
// getSnapshotSince, start, stop and close, as the sdk's are. One whose snapshot is
// always whole has getSnapshot in its place.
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

  // `beforeStart` runs on the worker ahead of each start: what a controller is
  // told anew when it is shown again, such as the person's time zone.
  ControllerHolder(Loops loops, std::function<void(const SnapshotPtr&)> onSnapshot,
                   std::function<void(const Controller&)> beforeStart = {})
      : loops_(std::move(loops)),
        onSnapshot_(std::move(onSnapshot)),
        beforeStart_(std::move(beforeStart)) {}
  ~ControllerHolder() { Close(); }

  ControllerHolder(const ControllerHolder&) = delete;
  ControllerHolder& operator=(const ControllerHolder&) = delete;

  // The snapshot drawn last; null before the first, after a Close, and where there
  // is no controller. Its lists and texts are only what changed: a WindowedList
  // holds the rows.
  const SnapshotPtr& snapshot() const { return snapshot_; }

  // Opens the controller `open` returns, in place of any before it. `open` runs
  // on the worker; a false handle, or a throw, is no controller.
  void Open(std::function<Controller()> open) {
    Close();
    auto held = std::make_shared<Held>();
    held->loops = loops_;
    held->beforeStart = beforeStart_;
    // its own copy of the callback: drawing may close the page, and this with it
    held->deliver = [this, draw = onSnapshot_](const SnapshotPtr& snapshot) {
      snapshot_ = snapshot;
      if (draw) draw(snapshot);
    };
    held_ = held;
    loops_.worker([held, open = std::move(open), shown = shown_] {
      if (held->closed()) return;
      try {
        Controller controller = open();
        if (controller) {
          held->controller.emplace(std::move(controller));
          held->subscription = std::make_unique<Subscription>(held->controller->addListener(
              [weak = std::weak_ptr<Held>(held)](auto&&...) { Held::Heard(weak); }));
          if (shown) held->Start();
          Held::ReadNow(held);
          return;
        }
      } catch (...) {
        // the sdk's refusal: what it says of the state is the shell's to show
      }
      Held::Draw(held, nullptr);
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
        held->Start();
      } else {
        held->controller->stop();
      }
      Held::ReadNow(held);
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
  template <typename C>
  static auto Read(const C& controller, int64_t version, int)
      -> decltype(controller.getSnapshotSince(version)) {
    return controller.getSnapshotSince(version);
  }
  template <typename C>
  static auto Read(const C& controller, int64_t, long) -> decltype(controller.getSnapshot()) {
    return controller.getSnapshot();
  }

  using Subscription = decltype(std::declval<const Controller&>().addListener(
      std::function<void()>{}));

  // One open controller. The worker alone touches `controller` and
  // `subscription`; `deliver` runs on the main loop alone.
  struct Held {
    Loops loops;
    std::function<void(const SnapshotPtr&)> deliver;
    std::function<void(const Controller&)> beforeStart;
    std::optional<Controller> controller;
    std::unique_ptr<Subscription> subscription;

    std::mutex stateLock;
    bool isClosed = false;
    bool readDue = false;  // a read is queued on the worker
    bool drawDue = false;  // a snapshot is on its way to the main loop
    bool readAfterDraw = false;

    int64_t version = 0;  // of the last snapshot read; the worker's

    bool closed() {
      std::scoped_lock lock(stateLock);
      return isClosed;
    }
    void Shut() {
      std::scoped_lock lock(stateLock);
      isClosed = true;
    }

    void Start() {
      if (beforeStart) beforeStart(*controller);
      controller->start();
    }

    // The controller changed: on whatever thread the sdk calls from.
    static void Heard(const std::weak_ptr<Held>& weak) {
      const std::shared_ptr<Held> held = weak.lock();
      if (!held) return;
      {
        std::scoped_lock lock(held->stateLock);
        if (held->isClosed || held->readDue) return;
        if (held->drawDue) {
          held->readAfterDraw = true;
          return;
        }
        held->readDue = true;
      }
      held->loops.worker([held] { ReadNow(held); });
    }

    // on the worker
    static void ReadNow(const std::shared_ptr<Held>& held) {
      {
        std::scoped_lock lock(held->stateLock);
        // cleared before the read: a change from here on reads again
        held->readDue = false;
        if (held->isClosed) return;
      }
      if (!held->controller) return;
      std::optional<Snapshot> read = Read(*held->controller, held->version, 0);
      if (!read || read->version <= held->version) return;
      held->version = read->version;
      Draw(held, std::make_shared<const Snapshot>(*std::move(read)));
    }

    static void Draw(const std::shared_ptr<Held>& held, SnapshotPtr snapshot) {
      {
        std::scoped_lock lock(held->stateLock);
        if (held->isClosed) return;
        held->drawDue = true;
      }
      held->loops.main([held, snapshot = std::move(snapshot)] {
        // Close runs on this loop, so what is not closed here still has its page
        if (!held->closed()) held->deliver(snapshot);
        {
          std::scoped_lock lock(held->stateLock);
          held->drawDue = false;
          if (!held->readAfterDraw || held->isClosed) return;
          held->readAfterDraw = false;
          held->readDue = true;
        }
        held->loops.worker([held] { ReadNow(held); });
      });
    }
  };

  const Loops loops_;
  const std::function<void(const SnapshotPtr&)> onSnapshot_;
  const std::function<void(const Controller&)> beforeStart_;
  std::shared_ptr<Held> held_;
  SnapshotPtr snapshot_;
  bool shown_ = true;
};

}  // namespace urnw::sidecar
