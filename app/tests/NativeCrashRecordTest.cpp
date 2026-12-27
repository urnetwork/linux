// The record of a crash of the app's own code (NativeCrashRecord.hpp), as the
// sdk's reader takes it (sdk crash_files.go), and how the frames are found on a
// stack.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "NativeCrashRecord.hpp"
#include "TestHarness.hpp"

namespace {

namespace crash = urnw::native_crash;

const char kMaps[] =
    "55d0c0000000-55d0c0100000 r--p 00000000 08:02 131 /usr/bin/example gui\n"
    "55d0c0100000-55d0c0200000 r-xp 00100000 08:02 131 /usr/bin/example gui\n"
    "7f0000000000-7f0000100000 r-xp 00000000 08:02 4242  /usr/lib/libexample.so.1\n"
    "7f0000100000-7f0000200000 rw-p 00100000 08:02 4242  /usr/lib/libexample.so.1\n"
    "7f0000300000-7f0000301000 r-xp 00000000 00:00 0  [vdso]\n"
    "7f0000400000-7f0000401000 rwxp 00000000 00:00 0 \n";

// A stack of words from `base` up, and the addresses that follow a call.
struct Stack {
  uint64_t base = 0x7ffe00000000;
  std::vector<uint64_t> words;
  std::vector<uint64_t> returns;

  std::vector<uint64_t> Frames(const crash::Registers& registers, size_t capacity = 64) const {
    std::vector<uint64_t> frames(capacity);
    frames.resize(crash::FindFrames(
        registers,
        [this](uint64_t address, void* out, size_t size) {
          const uint64_t end = base + words.size() * sizeof(uint64_t);
          if (address < base || end < address + size) return false;
          std::memcpy(out, reinterpret_cast<const char*>(words.data()) + (address - base), size);
          return true;
        },
        [this](uint64_t address) {
          for (const uint64_t known : returns) {
            if (known == address) return true;
          }
          return false;
        },
        frames.data(), capacity));
    return frames;
  }
  uint64_t At(size_t word) const { return base + word * sizeof(uint64_t); }
};

}  // namespace

UR_TEST(NativeCrashRecord_ReadsAsTheSdkTakesIt) {
  char buffer[256];
  crash::Text text(buffer, sizeof(buffer));
  const uint64_t frames[] = {0x7f0000001234, 0xabc};
  crash::AddRecord(text, 1766000000000, 6, frames, 2);
  UR_EXPECT_TRUE(std::string(text.data(), text.size()) ==
                 "urnetwork-native-crash 1\ntime_millis: 1766000000000\nsignal: 6\n\n"
                 "pc 0x7f0000001234\npc 0xabc\n");
  UR_EXPECT_TRUE(std::string(crash::kPendingFileName) == "native-crash-pending.txt");

  // full: what fits, and nothing past it
  char small[8] = "xxxxxxx";
  crash::Text cut(small, 4);
  cut.Add("abcdef");
  cut.AddDecimal(0);
  UR_EXPECT_EQ(4u, cut.size());
  UR_EXPECT_TRUE(std::string(small) == "abcdxxx");
}

// Only the code of files counts, however the pieces of the maps fall.
UR_TEST(NativeCrashRecord_TheCodeRangesOfTheMaps) {
  for (const size_t piece : {size_t{1}, size_t{7}, sizeof(kMaps)}) {
    crash::Range ranges[8];
    crash::CodeRanges code(ranges, 8);
    for (size_t at = 0; at + 1 < sizeof(kMaps); at += piece) {
      const size_t left = sizeof(kMaps) - 1 - at;
      code.Feed(kMaps + at, left < piece ? left : piece);
    }
    UR_EXPECT_EQ(2u, code.size());
    UR_EXPECT_TRUE(code.Contains(0x55d0c0100000));
    UR_EXPECT_TRUE(code.Contains(0x7f00000fffff));
    UR_EXPECT_FALSE(code.Contains(0x55d0c0000000));  // its data
    UR_EXPECT_FALSE(code.Contains(0x55d0c0200000));  // past its end
    UR_EXPECT_FALSE(code.Contains(0x7f0000300000));  // no file
    UR_EXPECT_FALSE(code.Contains(0x7f0000400000));  // no file
  }
  // more of them than there is room for
  crash::Range one[1];
  crash::CodeRanges code(one, 1);
  code.Feed(kMaps, sizeof(kMaps) - 1);
  UR_EXPECT_EQ(1u, code.size());
}

UR_TEST(NativeCrashRecord_WhatACallLooksLike) {
  const auto x64 = [](std::vector<uint8_t> call) {
    std::vector<uint8_t> before(crash::kCallByteCount - call.size(), 0x90);
    before.insert(before.end(), call.begin(), call.end());
    return crash::EndsInX64Call(before.data());
  };
  UR_EXPECT_TRUE(x64({0xE8, 0x10, 0x20, 0x30, 0x40}));              // call offset
  UR_EXPECT_TRUE(x64({0xFF, 0xD0}));                                // call *%rax
  UR_EXPECT_TRUE(x64({0x41, 0xFF, 0xD4}));                          // call *%r12
  UR_EXPECT_TRUE(x64({0xFF, 0x50, 0x18}));                          // call *0x18(%rax)
  UR_EXPECT_TRUE(x64({0xFF, 0x15, 0x10, 0x20, 0x30, 0x40}));        // call *offset(%rip)
  UR_EXPECT_FALSE(x64({0xFF, 0xE0}));                               // jmp *%rax
  UR_EXPECT_FALSE(x64({0x48, 0x89, 0xE5}));                         // mov %rsp,%rbp

  UR_EXPECT_TRUE(crash::IsArm64Call(0x94000010));   // bl
  UR_EXPECT_TRUE(crash::IsArm64Call(0xD63F0100));   // blr x8
  UR_EXPECT_TRUE(crash::IsArm64Call(0xD63F091F));   // blraaz x8
  UR_EXPECT_FALSE(crash::IsArm64Call(0x14000010));  // b
  UR_EXPECT_FALSE(crash::IsArm64Call(0xD61F0100));  // br x8
  UR_EXPECT_FALSE(crash::IsArm64Call(0xD65F03C0));  // ret
}

// The frame pointers lead to every caller, and what else lies between them is
// not one.
UR_TEST(NativeCrashRecord_FramePointersLeadTheWay) {
  Stack stack;
  stack.returns = {0x100, 0x200, 0x300};
  stack.words = {0x300, stack.At(4), 0x100, 7, 0, 0x200};
  crash::Registers registers;
  registers.programCounter = 0x42;
  registers.stackPointer = stack.At(0);
  registers.framePointer = stack.At(1);
  UR_EXPECT_TRUE(stack.Frames(registers) == (std::vector<uint64_t>{0x42, 0x100, 0x200}));
  UR_EXPECT_TRUE(stack.Frames(registers, 2) == (std::vector<uint64_t>{0x42, 0x100}));
  // the link register names the first caller again, or a call that returned
  registers.linkRegister = 0x100;
  UR_EXPECT_TRUE(stack.Frames(registers) == (std::vector<uint64_t>{0x42, 0x100, 0x200}));
  registers.linkRegister = 0x300;
  UR_EXPECT_TRUE(stack.Frames(registers) == (std::vector<uint64_t>{0x42, 0x300, 0x100, 0x200}));
}

// Code without frame pointers leaves anything in the register: the return
// addresses are read off the stack, and nothing outside it is.
UR_TEST(NativeCrashRecord_WithoutFramePointersTheStackIsRead) {
  Stack stack;
  stack.returns = {0x100, 0x200};
  stack.words = {5, 0x100, 0x999, 0x200, 6};
  crash::Registers registers;
  registers.programCounter = 0x42;
  registers.stackPointer = stack.At(0);
  for (const uint64_t frame : {uint64_t{0}, uint64_t{1}, stack.At(0) - 8, stack.At(4),
                               stack.At(0) + crash::kStackByteCount, ~uint64_t{0}}) {
    registers.framePointer = frame;
    UR_EXPECT_TRUE(stack.Frames(registers) == (std::vector<uint64_t>{0x42, 0x100, 0x200}));
  }
  // one that points at itself ends too
  stack.words = {stack.At(0), 0x100, 0x200};
  registers.framePointer = stack.At(0);
  UR_EXPECT_TRUE(stack.Frames(registers) == (std::vector<uint64_t>{0x42, 0x100, 0x200}));
  // no stack at all
  registers.stackPointer = 0;
  registers.framePointer = 0;
  UR_EXPECT_TRUE(stack.Frames(registers) == (std::vector<uint64_t>{0x42}));
}
