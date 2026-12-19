// What a device listener last told of one value, for the handler of the event
// the listener raises.
//
// A DeviceRemote getter answers what it knows and starts a read in the
// background; when the read's answer differs, the value's listeners are told
// (sdk device_remote_getter_read.go). So a handler that answers a listener by
// asking the getter again starts another read, and a value that moves between
// any two reads (the data shared this month while the device shares, the lookups
// blocked, the role's connections) tells the listener again: the two went round
// as fast as the daemon answered, for as long as the value kept moving. The
// listener brings the value with it, so the handler draws that and asks nothing.
//
// The getters stay for what no listener raised: the first reading of a
// presentation (the listeners tell nothing on registration) and the page's own
// clock. Last() is empty until the listener has told something.
//
// The listeners run on sdk threads and must not take SdkHost's mutex_: this has
// a leaf lock of its own. Bind numbers each listener's life, so a call still
// running as its listener is dropped leaves nothing behind for the next.
// Free of GTK and the SDK (tests/ToldValueTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>

namespace urnw {

// T is what the listener is called with, an optional where it may tell "none".
template <class T>
class ToldValue {
 public:
  // A listener is about to be added: nothing told before it stands. Its calls
  // pass the number returned.
  uint64_t Bind() {
    std::scoped_lock lock(mutex_);
    last_.reset();
    return ++bind_;
  }

  // The listener numbered `bind` told `value`; nothing once it was dropped.
  void Tell(uint64_t bind, T value) {
    std::scoped_lock lock(mutex_);
    if (bind != bind_) return;
    last_ = std::move(value);
  }

  // The listener was dropped, and what it told with it.
  void Drop() { Bind(); }

  // What the listener last told; nullopt while it has told nothing.
  std::optional<T> Last() const {
    std::scoped_lock lock(mutex_);
    return last_;
  }

  // What the listener last told, else what `read` answers.
  template <class Read>
  T LastOr(Read&& read) const {
    if (std::optional<T> last = Last()) return std::move(*last);
    return std::forward<Read>(read)();
  }

 private:
  mutable std::mutex mutex_;
  uint64_t bind_ = 0;
  std::optional<T> last_;
};

}  // namespace urnw
