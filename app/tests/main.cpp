// Unit-test runner for the app's pure-logic modules. Builds and runs with a
// bare C++17 compiler -- no GTK, no libadwaita, no SDK -- so the projection
// math, the TopoJSON decoder and the location-override state machine stay
// verifiable on any developer machine.
//
//   meson test -C build            (registered in meson.build)
//   or compile tests/*.cpp + src/{GlobeGeometry,WorldTopology,
//   LocationOverrideState}.cpp directly.
//
// With a word it runs the cases whose name has it, and exits 77 (meson: "skipped")
// where this machine could look at none of them.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace urnw {
namespace testing {

std::vector<TestCase>& Registry() {
  static std::vector<TestCase> registry;
  return registry;
}

std::vector<std::string>& CurrentFailures() {
  static std::vector<std::string> failures;
  return failures;
}

std::string& CurrentSkip() {
  static std::string skip;
  return skip;
}

}  // namespace testing
}  // namespace urnw

int main(int argc, char** argv) {
  const std::string word = argc > 1 ? argv[1] : "";
  int passed = 0;
  int failed = 0;
  int skipped = 0;
  for (const auto& test : urnw::testing::Registry()) {
    if (std::string(test.name).find(word) == std::string::npos) continue;
    urnw::testing::CurrentFailures().clear();
    urnw::testing::CurrentSkip().clear();
    test.fn();
    if (!urnw::testing::CurrentSkip().empty()) {
      ++skipped;
      std::printf("SKIP  %s: %s\n", test.name, urnw::testing::CurrentSkip().c_str());
    } else if (urnw::testing::CurrentFailures().empty()) {
      ++passed;
      std::printf("ok    %s\n", test.name);
    } else {
      ++failed;
      std::printf("FAIL  %s\n", test.name);
      for (const auto& failure : urnw::testing::CurrentFailures()) {
        std::printf("        %s\n", failure.c_str());
      }
    }
  }
  std::printf("\n%d passed, %d failed, %d skipped, %d total\n", passed, failed, skipped,
              passed + failed + skipped);
  if (failed > 0) return 1;
  if (passed > 0) return 0;
  return skipped > 0 ? 77 : 1;  // no case has the word: a renamed one would pass unseen
}
