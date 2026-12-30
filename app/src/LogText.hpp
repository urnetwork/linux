// What a log line may say about a text or a link this app did not write. An
// error's text can name a wallet: the sdk's claim errors say which address needs
// gas, a failed request names its whole url, and a wallet page's link carries
// the address and the message to sign. A line keeps the reason and drops those.
//
// Pure C++17 (no GTK, no SDK), so tests/LogTextTest.cpp runs it; the same test
// reads the sources whose log lines have to come through here.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace urnw::logtext {

// What stands in a line for a value left out.
inline constexpr std::string_view kLeftOut = "<left out>";

// The shortest wallet address in use has 26 characters. No word of a message is
// that long, an id's groups are divided by '-' and a code's words by '_'.
inline constexpr size_t kShortestAddress = 26;

// `text` with every wallet address, public key, signature and transaction hash
// left out: each unbroken run of kShortestAddress or more ASCII letters and
// digits. No list of formats, so a new coin's address is left out too.
inline std::string WithoutAddresses(std::string_view text) {
  const auto part = [](char c) {
    return ('0' <= c && c <= '9') || ('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z');
  };
  std::string out;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = at;
    while (end < text.size() && part(text[end])) ++end;
    if (end == at) {
      out += text[at++];
      continue;
    }
    if (end - at >= kShortestAddress) {
      out += kLeftOut;
    } else {
      out += text.substr(at, end - at);
    }
    at = end;
  }
  return out;
}

// A link's name: its scheme and host. What follows the host, the path included, can
// be a code, a signature or an address, and so can the login before it. A link with
// no host (a coin's payment link, mailto) is its scheme alone, because the rest is
// the address.
inline std::string LinkName(std::string_view uri) {
  const size_t colon = uri.find(':');
  if (colon == std::string_view::npos) return std::string(kLeftOut);
  if (uri.substr(colon, 3) != "://") return std::string(uri.substr(0, colon + 1));
  const size_t start = colon + 3;
  std::string_view host = uri.substr(start);
  host = host.substr(0, host.find_first_of("/?#\\"));
  if (const size_t at = host.rfind('@'); at != std::string_view::npos) host.remove_prefix(at + 1);
  return std::string(uri.substr(0, start)) + WithoutAddresses(host);
}

// `log`, a whole log, through `mask`, which takes and gives a text that ends at its
// first NUL: the parts between NULs go through it one by one, and the NULs stay.
template <class Mask>
std::string MaskedLog(std::string_view log, const Mask& mask) {
  std::string out;
  for (;;) {
    const size_t end = log.find('\0');
    if (end != 0 && !log.empty()) out += mask(std::string(log.substr(0, end)));
    if (end == std::string_view::npos) return out;
    out += '\0';
    log.remove_prefix(end + 1);
  }
}

}  // namespace urnw::logtext
