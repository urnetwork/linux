// What stands by each score of a report (T53). They come in one order: without the rule or
// skill, with it as it is written, and with up to two rewordings. No GTK, for the tests.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar::bot {

// None where the rule's own words say it, which are a sentence or two. A skill's text is a
// whole file, so its place alone names it.
inline Words ScoreWords(bool skill, size_t index) {
  if (index == 0)
    return skill ? Words{"templates_without_skill", "Without the skill"}
                 : Words{"templates_without_rule", "Without the rule"};
  if (!skill) return {nullptr, nullptr};
  if (index == 1) return {"templates_with_skill", "With the skill"};
  return {"templates_skill_reworded", "With the skill, reworded"};
}

}  // namespace urnw::sidecar::bot
