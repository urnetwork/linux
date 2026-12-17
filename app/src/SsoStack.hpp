// The single sign-on stack of the sign-in screen and of Account's "Add a
// sign-in method" sheet (sdk sso_sign_in_methods.go): Google, Apple, Microsoft
// and X, in that order, each as the one shared button (SsoButtons.hpp), each
// shown as the sdk's default stack has it and this build runs its flow. The
// sdk decides the stack (urnet::signInStack with no api list over
// BuildSignInMethods, in SdkHost::DefaultSignInStack): the app never reads
// the api's list (GET /auth/sign-in-methods), so opening a sign-in screen
// pings no api (owner 2026-12-07). This header names the providers, their
// buttons' words and marks, and reads the sdk's answer as the buttons to show.
//
// Header-only and free of GTK and the SDK (tests/SsoBridgeTest.cpp,
// tests/GlyphPathTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "SsoBridge.hpp"

namespace urnw::sso {

// A provider of the stack, one button each.
enum class Provider { Google, Apple, Microsoft, X };

// The stack's order (sdk signInMethodOrder).
inline constexpr Provider kStackOrder[] = {Provider::Google, Provider::Apple, Provider::Microsoft,
                                           Provider::X};

// The api's name of a provider (sdk SignInMethod*), also the id its sign-in
// goes by here (kProvider*).
constexpr const char* ProviderId(Provider provider) noexcept {
  switch (provider) {
    case Provider::Google: return kProviderGoogle;
    case Provider::Apple: return kProviderApple;
    case Provider::Microsoft: return kProviderMicrosoft;
    case Provider::X: return kProviderX;
  }
  return kProviderGoogle;
}

// The provider an id names; none for an id this build does not know.
inline std::optional<Provider> ProviderFromId(const std::string& id) {
  for (const Provider provider : kStackOrder) {
    if (id == ProviderId(provider)) return provider;
  }
  return std::nullopt;
}

// A button's words: a store key and its English (the gettext msgid).
struct ButtonText {
  const char* key;
  const char* english;
};

// "Sign in with <provider>", the same words on the sign-in screen and in the
// add sheet.
constexpr ButtonText ButtonLabel(Provider provider) noexcept {
  switch (provider) {
    case Provider::Google: return {"sign_in_with_google", "Sign in with Google"};
    case Provider::Apple: return {"sign_in_with_apple", "Sign in with Apple"};
    case Provider::Microsoft: return {"sign_in_with_microsoft", "Sign in with Microsoft"};
    case Provider::X: return {"sign_in_with_x", "Sign in with X"};
  }
  return {"", ""};
}

// The providers this build runs, the sdk's build list: all four, through the
// browser. Google's and Apple's own authorize pages need only the web client
// ids this app carries (SsoBridge.hpp); Microsoft and X go through the api's
// start url.
inline std::vector<std::string> BuildSignInMethods() {
  return {kProviderGoogle, kProviderApple, kProviderMicrosoft, kProviderX};
}

// The providers of the sdk's stack, in its order, each once; an id this build
// does not know is left out.
inline std::vector<Provider> StackProviders(const std::vector<std::string>& stack) {
  std::vector<Provider> out;
  for (const std::string& id : stack) {
    const std::optional<Provider> provider = ProviderFromId(id);
    if (!provider) continue;
    bool shown = false;
    for (const Provider earlier : out) shown = shown || earlier == *provider;
    if (!shown) out.push_back(*provider);
  }
  return out;
}

// Whether the stack shows the provider.
inline bool StackShows(const std::vector<std::string>& stack, Provider provider) {
  for (const Provider shown : StackProviders(stack)) {
    if (shown == provider) return true;
  }
  return false;
}

// ---- the marks the buttons draw (BrandIcons.cpp) ---------------------------
// Google's four-colour G and Apple's black mark are the app's own.

// X: the black X mark (simple-icons "x", CC0) in a 24x24 box, filled nonzero.
// Its second subpath winds the other way: the hollow of the long stroke.
inline constexpr const char* kXMarkPath =
    "M18.901 1.153h3.68l-8.04 9.19L24 22.846h-7.406l-5.8-7.584-6.638 7.584H.474l8.6-9.83L0 "
    "1.154h7.594l5.243 6.932ZM17.61 20.644h2.039L6.486 3.24H4.298Z";
inline constexpr double kXMarkBox = 24;

// Microsoft: four 10x10 squares 1 apart in a 21x21 box, in its brand colours.
struct MarkSquare {
  double x;
  double y;
  double side;
  uint32_t rgb;  // 0xRRGGBB
};
inline constexpr double kMicrosoftMarkBox = 21;
inline constexpr MarkSquare kMicrosoftMarkSquares[4] = {
    {0, 0, 10, 0xF25022},    // top left
    {11, 0, 10, 0x7FBA00},   // top right
    {0, 11, 10, 0x00A4EF},   // bottom left
    {11, 11, 10, 0xFFB900},  // bottom right
};

}  // namespace urnw::sso
