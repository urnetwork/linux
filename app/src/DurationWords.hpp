// A duration in full words in a language: "1 hour, 12 minutes", "2 Tage, 3
// Stunden und 5 Minuten", "1 час 12 минут". The device clock message names how
// far the computer's clock is off this way (DeviceClock.hpp).
//
// Through ICU (CLDR's unit names, plural forms and list patterns: each unit
// with unumf's full-name width, joined with ulistfmt's wide unit list), since
// neither GLib nor GTK formats a duration, and the localization store holds no
// unit words of its own. ICU is what GTK's own text stack already loads
// (harfbuzz-icu, and libxml2 under libadwaita's appstream), and the GNOME
// runtime carries it. Built in with UR_HAVE_ICU; without it, and on any ICU
// failure, the words are "" and the caller says it with the catalog's compact
// duration instead.
//
// No GTK or GLib dependency, so tests/DurationWordsTest.cpp runs it against
// ICU alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "DeviceClock.hpp"

namespace urnw {
namespace duration_words {

// `duration`'s nonzero units, largest first, in full words in `language` (an
// ICU locale id, "de", "pt_BR", "es_419"). "" for an empty duration, without
// ICU, or when ICU fails.
std::string Format(const device_clock::Duration& duration, const std::string& language);

}  // namespace duration_words
}  // namespace urnw
