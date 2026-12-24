// Where a notification leads, as the target of the one action its click has. Anyone on
// the session's bus can send that action, so it only ever opens a page.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include <glib.h>

#include "sidecar/Navigation.hpp"

namespace urnw::sidecar {

inline constexpr const char* kOpenAction = "open-sidecar";
inline constexpr const char* kOpenTargetType = "(sss)";  // section, screen, argument

struct NoticePlace {
  Section section = Section::Connect;
  Route route;
};

// Floating: the notification it is given to takes it.
inline GVariant* TargetOf(Section section, const Route& route) {
  return g_variant_new(kOpenTargetType, InfoOf(section).id, route.screen.c_str(),
                       route.argument.c_str());
}

inline std::optional<NoticePlace> PlaceOf(GVariant* target) {
  if (!target || !g_variant_is_of_type(target, G_VARIANT_TYPE(kOpenTargetType))) {
    return std::nullopt;
  }
  const char* id = nullptr;
  const char* screen = nullptr;
  const char* argument = nullptr;
  g_variant_get(target, "(&s&s&s)", &id, &screen, &argument);
  const std::optional<Section> section = SectionById(id);
  if (!section) return std::nullopt;
  return NoticePlace{*section, {screen, argument}};
}

}  // namespace urnw::sidecar
