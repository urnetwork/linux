// What a crash of the app's own C++ code leaves for the next start, and how its
// frames are found. The sdk reads the record (crash_files.go) and asks the
// person whether to send it (CrashReportPrompt):
//
//   urnetwork-native-crash 1
//   time_millis: 1766000000000
//   signal: 6
//
//   pc 0x7f0000001234
//   ...
//   7f0000000000-7f0000100000 r-xp 00000000 08:02 4242  /usr/lib/libexample.so
//
// The innermost frame first, then /proc/self/maps as it is, in which the sdk
// finds each address's binary and the offset into it. Only those two reach a
// report.
//
// Everything here runs in the signal handler (NativeCrashHandler.cpp), where
// most of the C library must not be called: nothing allocates, locks, reads the
// locale or calls anything but what it is handed. Pure, so
// tests/NativeCrashRecordTest.cpp runs it with a stack of its own.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace urnw::native_crash {

// in the app's log directory
inline constexpr const char* kPendingFileName = "native-crash-pending.txt";
inline constexpr const char* kRecordHeader = "urnetwork-native-crash 1\n";

// Text in a buffer of the caller's; what does not fit is left out.
class Text {
 public:
  Text(char* buffer, size_t capacity) : buffer_(buffer), capacity_(capacity) {}

  void Add(const char* text) {
    for (; *text != '\0'; ++text) AddByte(*text);
  }
  void AddDecimal(uint64_t value) { AddNumber(value, 10); }
  void AddHex(uint64_t value) {
    Add("0x");
    AddNumber(value, 16);
  }
  const char* data() const { return buffer_; }
  size_t size() const { return size_; }

 private:
  void AddByte(char byte) {
    if (size_ < capacity_) buffer_[size_++] = byte;
  }
  void AddNumber(uint64_t value, unsigned base) {
    char digits[20];
    size_t count = 0;
    do {
      digits[count++] = "0123456789abcdef"[value % base];
      value /= base;
    } while (value != 0);
    while (0 < count) AddByte(digits[--count]);
  }

  char* buffer_;
  size_t capacity_;
  size_t size_ = 0;
};

// The record up to its maps.
inline void AddRecord(Text& text, uint64_t timeMillis, int signum, const uint64_t* frames,
                      size_t frameCount) {
  text.Add(kRecordHeader);
  text.Add("time_millis: ");
  text.AddDecimal(timeMillis);
  text.Add("\nsignal: ");
  text.AddDecimal(static_cast<uint64_t>(signum));
  text.Add("\n\n");
  for (size_t i = 0; i < frameCount; ++i) {
    text.Add("pc ");
    text.AddHex(frames[i]);
    text.Add("\n");
  }
}

struct Range {
  uint64_t start = 0;
  uint64_t end = 0;
  bool Contains(uint64_t address) const { return start <= address && address < end; }
};

// The code of the process's binaries: the executable mappings of files in
// /proc/self/maps, which is fed in pieces of any size.
class CodeRanges {
 public:
  CodeRanges(Range* ranges, size_t capacity) : ranges_(ranges), capacity_(capacity) {}

  void Feed(const char* data, size_t size) {
    for (size_t i = 0; i < size; ++i) FeedByte(data[i]);
  }
  bool Contains(uint64_t address) const { return RangeOf(address).Contains(address); }
  // the mapping an address is in, empty when it is in none
  Range RangeOf(uint64_t address) const {
    for (size_t i = 0; i < count_; ++i) {
      if (ranges_[i].start <= address && address < ranges_[i].end) return ranges_[i];
    }
    return Range{};
  }
  size_t size() const { return count_; }

 private:
  // start-end permissions offset device inode path
  enum class Field { Start, End, Permissions, Rest };

  void FeedByte(char byte) {
    if (byte == '\n') {
      if (executable_ && file_ && count_ < capacity_) ranges_[count_++] = line_;
      line_ = Range{};
      field_ = Field::Start;
      executable_ = file_ = false;
      return;
    }
    switch (field_) {
      case Field::Start:
        if (byte == '-') {
          field_ = Field::End;
        } else {
          AddDigit(line_.start, byte);
        }
        break;
      case Field::End:
        if (byte == ' ') {
          field_ = Field::Permissions;
        } else {
          AddDigit(line_.end, byte);
        }
        break;
      case Field::Permissions:
        if (byte == ' ') {
          field_ = Field::Rest;
        } else if (byte == 'x') {
          executable_ = true;
        }
        break;
      case Field::Rest:
        // no field before the path has a slash
        if (byte == '/') file_ = true;
        break;
    }
  }
  static void AddDigit(uint64_t& value, char byte) {
    if ('0' <= byte && byte <= '9') {
      value = value * 16 + static_cast<uint64_t>(byte - '0');
    } else if ('a' <= byte && byte <= 'f') {
      value = value * 16 + static_cast<uint64_t>(byte - 'a' + 10);
    }
  }

  Range* ranges_;
  size_t capacity_;
  size_t count_ = 0;
  Range line_;
  Field field_ = Field::Start;
  bool executable_ = false;
  bool file_ = false;
};

// Whether the bytes before an address are a call, which is what tells a return
// address from any other pointer into code that lies on a stack.
inline constexpr size_t kCallByteCount = 7;  // the longest one looked for

// x86_64: `before` is the kCallByteCount bytes up to the address. A call with an
// offset, or through a register or memory of each length.
inline bool EndsInX64Call(const uint8_t before[kCallByteCount]) {
  if (before[kCallByteCount - 5] == 0xE8) return true;
  for (const size_t length : {size_t{2}, size_t{3}, size_t{4}, size_t{6}, size_t{7}}) {
    const uint8_t* call = before + kCallByteCount - length;
    if (call[0] == 0xFF && ((call[1] >> 3) & 7) == 2) return true;
  }
  return false;
}

// aarch64: the instruction before the address: bl, blr, or a blr that checks a
// signed pointer.
inline bool IsArm64Call(uint32_t instruction) {
  return (instruction & 0xFC000000u) == 0x94000000u ||
         (instruction & 0xFFFFFC1Fu) == 0xD63F0000u ||
         (instruction & 0xFEFFF800u) == 0xD63F0800u;
}

// The address in a pointer to code. An aarch64 that signs return addresses
// keeps the signature in the bits an address does not use.
inline uint64_t CodeAddress(uint64_t pointer) {
#if defined(__aarch64__)
  return pointer & 0x0000FFFFFFFFFFFFu;
#else
  return pointer;
#endif
}

// Where the thread was as it crashed.
struct Registers {
  uint64_t programCounter = 0;
  uint64_t stackPointer = 0;
  uint64_t framePointer = 0;
  uint64_t linkRegister = 0;  // 0 where the architecture has none
};

// How far the stack is read, from the crash up.
inline constexpr uint64_t kStackByteCount = 64 * 1024;

// The frames of the crashed thread, the innermost first, at most `capacity`;
// returns how many. The program counter, then the frame pointers as far as they
// lead. Code built without them ends that, and the return addresses further up
// the stack follow: what points right after a call into a binary's code. Among
// those can be one that an earlier call left behind.
//
// `read(address, out, size)` copies memory, false where there is none to read;
// `isReturn(address)` says whether an address follows a call in code.
template <typename Read, typename IsReturn>
size_t FindFrames(const Registers& registers, Read read, IsReturn isReturn, uint64_t* frames,
                  size_t capacity) {
  size_t count = 0;
  const auto add = [&](uint64_t address) {
    if (count < capacity) frames[count++] = address;
  };
  add(registers.programCounter);
  const uint64_t link = CodeAddress(registers.linkRegister);
  const bool linked = link != 0 && isReturn(link);
  if (linked) add(link);

  constexpr uint64_t kWord = sizeof(uint64_t);
  const uint64_t end = registers.stackPointer + kStackByteCount;
  uint64_t position = (registers.stackPointer + kWord - 1) & ~(kWord - 1);
  uint64_t frame = registers.framePointer;
  while (count < capacity && frame % kWord == 0 && position <= frame && frame < end) {
    uint64_t words[2];  // the caller's frame pointer, and the return address
    if (!read(frame, words, sizeof(words))) break;
    const uint64_t caller = CodeAddress(words[1]);
    if (!isReturn(caller)) break;
    // the link register can name the first of them again
    if (!(linked && count == 2 && caller == link)) add(caller);
    position = frame + sizeof(words);
    frame = words[0];
  }
  for (; count < capacity && position < end; position += kWord) {
    uint64_t word;
    if (!read(position, &word, sizeof(word))) break;
    if (isReturn(CodeAddress(word))) add(CodeAddress(word));
  }
  return count;
}

}  // namespace urnw::native_crash
