// A private SSH key that the person brings, or its passphrase, from the moment it is read
// until it was handed over or its form closes. Nothing draws it, no text of the app's holds
// it, and it is overwritten as it goes. Free of GTK, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

namespace urnw::sidecar::bot {

class KeyBytes {
 public:
  // Room for a file, and one byte more, which says that a file is longer.
  static std::shared_ptr<KeyBytes> Room(size_t most) {
    return std::shared_ptr<KeyBytes>(new KeyBytes(most + 1));
  }
  // A copy of a text; null past `most`.
  static std::shared_ptr<KeyBytes> Of(const char* text, size_t most) {
    const size_t length = text ? strnlen(text, most + 1) : 0;
    if (length > most) return nullptr;
    auto made = std::shared_ptr<KeyBytes>(new KeyBytes(length));
    if (length > 0) memcpy(made->data(), text, length);
    made->count_ = length;
    return made;
  }

  ~KeyBytes() {
    if (!bytes_.empty()) explicit_bzero(bytes_.data(), bytes_.size());
  }
  KeyBytes(const KeyBytes&) = delete;
  KeyBytes& operator=(const KeyBytes&) = delete;

  // For one call, which clears what it is given: a wrong passphrase needs the key again.
  std::shared_ptr<KeyBytes> Copy() const {
    auto made = std::shared_ptr<KeyBytes>(new KeyBytes(count_));
    std::copy_n(bytes_.begin(), count_, made->bytes_.begin());
    made->count_ = count_;
    return made;
  }

  // So many bytes were read into the room. False where that is no key by its size.
  bool Took(size_t count) {
    count_ = count < bytes_.size() ? count : 0;
    return count_ > 0;
  }

  uint8_t* data() { return bytes_.data(); }
  size_t room() const { return bytes_.size(); }
  int32_t size() const { return static_cast<int32_t>(count_); }

 private:
  // never grows: a vector that did would leave a copy behind
  explicit KeyBytes(size_t room) : bytes_(room) {}

  std::vector<uint8_t> bytes_;
  size_t count_ = 0;
};

}  // namespace urnw::sidecar::bot
